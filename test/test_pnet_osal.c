#define _POSIX_C_SOURCE 200809L

#define LOG_LEVEL LOG_LEVEL_DEBUG

#include "pnet_osal.h"
#include "pnet_osal_log.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                            \
   do                                                                          \
   {                                                                           \
      if (!(cond))                                                             \
      {                                                                        \
         fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
         return 1;                                                             \
      }                                                                        \
   } while (0)

static int test_malloc_free (void)
{
   void * p = os_malloc (64U);
   CHECK (p != NULL);
   memset (p, 0xA5, 64U);
   os_free (p);
   os_free (NULL);
   return 0;
}

static int test_mutex (void)
{
   os_mutex_t * mtx = os_mutex_create();
   CHECK (mtx != NULL);
   os_mutex_lock (mtx);
   os_mutex_lock (mtx);
   os_mutex_unlock (mtx);
   os_mutex_unlock (mtx);
   os_mutex_destroy (mtx);
   os_mutex_destroy (NULL);
   return 0;
}

struct sem_ctx
{
   os_sem_t * sem;
   uint32_t fired;
};

static void sem_worker (void * arg)
{
   struct sem_ctx * ctx = (struct sem_ctx *)arg;
   os_usleep (10000U);
   CC_ATOMIC_SET32 (&ctx->fired, 1U);
   os_sem_signal (ctx->sem);
}

static int test_sem (void)
{
   os_sem_t * sem;
   os_thread_t * th;
   struct sem_ctx ctx;

   CHECK (os_sem_wait (NULL, 1U) == true);

   sem = os_sem_create (0U);
   CHECK (sem != NULL);

   CHECK (os_sem_wait (sem, 10U) == true);

   os_sem_signal (sem);
   CHECK (os_sem_wait (sem, 100U) == false);

   ctx.sem   = sem;
   ctx.fired = 0U;
   th        = os_thread_create ("sem_w", 10U, 16384U, sem_worker, &ctx);
   CHECK (th != NULL);

   CHECK (os_sem_wait (sem, 1000U) == false);
   CHECK (CC_ATOMIC_GET32 (&ctx.fired) == 1U);

   os_free (th);
   os_sem_destroy (sem);
   os_sem_destroy (NULL);
   return 0;
}

struct event_ctx
{
   os_event_t * ev;
   os_sem_t * done;
   uint32_t ran;
};

static void event_worker (void * arg)
{
   struct event_ctx * ctx = (struct event_ctx *)arg;
   os_usleep (10000U);
   CC_ATOMIC_SET32 (&ctx->ran, 1U);
   os_event_set (ctx->ev, 0x05U);
   os_sem_signal (ctx->done);
}

static int test_event_and_thread (void)
{
   os_event_t * ev;
   os_sem_t * done;
   os_thread_t * th;
   struct event_ctx ctx;
   uint32_t val = 0U;

   CHECK (os_thread_create ("bad", 10U, 16384U, NULL, NULL) == NULL);
   CHECK (os_event_wait (NULL, 0x01U, &val, 1U) == true);

   ev   = os_event_create();
   done = os_sem_create (0U);
   CHECK (ev != NULL);
   CHECK (done != NULL);

   CHECK (os_event_wait (ev, 0x04U, &val, 10U) == true);
   CHECK (val == 0U);

   ctx.ev   = ev;
   ctx.done = done;
   ctx.ran  = 0U;
   th = os_thread_create ("very_long_pnet_worker_name", 10U, 16384U, event_worker, &ctx);
   CHECK (th != NULL);

   CHECK (os_event_wait (ev, 0x04U, &val, 500U) == false);
   CHECK (val == 0x04U);
   CHECK (CC_ATOMIC_GET32 (&ctx.ran) == 1U);

   os_event_clr (ev, 0x04U);
   CHECK (os_event_wait (ev, 0x04U, &val, 10U) == true);
   CHECK (os_event_wait (ev, 0x01U, NULL, 10U) == false);

   CHECK (os_sem_wait (done, 1000U) == false);
   os_free (th);
   os_sem_destroy (done);
   os_event_destroy (ev);
   os_event_destroy (NULL);
   return 0;
}

static int test_mbox (void)
{
   os_mbox_t * mbox;
   int a = 1;
   int b = 2;
   int c = 3;
   void * out = NULL;

   CHECK (os_mbox_create (0U) == NULL);
   CHECK (os_mbox_fetch (NULL, &out, 1U) == true);
   CHECK (os_mbox_post (NULL, &a, 1U) == true);

   mbox = os_mbox_create (2U);
   CHECK (mbox != NULL);
   CHECK (os_mbox_fetch (mbox, &out, 10U) == true);

   CHECK (os_mbox_post (mbox, &a, 10U) == false);
   CHECK (os_mbox_post (mbox, &b, 10U) == false);
   CHECK (os_mbox_post (mbox, &c, 10U) == true);

   CHECK (os_mbox_fetch (mbox, &out, 10U) == false);
   CHECK (out == &a);
   CHECK (os_mbox_fetch (mbox, &out, 10U) == false);
   CHECK (out == &b);
   CHECK (os_mbox_fetch (mbox, &out, 10U) == true);

   os_mbox_destroy (mbox);
   os_mbox_destroy (NULL);
   return 0;
}

struct timer_ctx
{
   uint32_t count;
};

static void timer_cb (os_timer_t * timer, void * arg)
{
   struct timer_ctx * ctx = (struct timer_ctx *)arg;
   (void)timer;
   (void)__atomic_add_fetch (&ctx->count, 1U, __ATOMIC_SEQ_CST);
}

static int test_timer (void)
{
   struct timer_ctx ctx;
   os_timer_t * idle_timer;
   os_timer_t * one_timer;
   os_timer_t * rep_timer;
   os_tick_t t0;
   os_tick_t elapsed_ns;
   uint32_t stopped_count;

   CHECK (os_timer_create (10000U, NULL, NULL, true) == NULL);

   /* Destroy unstarted timer immediately (must not deadlock) */
   t0         = os_tick_current();
   idle_timer = os_timer_create (10000U, timer_cb, &ctx, true);
   CHECK (idle_timer != NULL);
   os_timer_destroy (idle_timer);
   elapsed_ns = os_tick_current() - t0;
   CHECK (elapsed_ns < os_tick_from_us (500000U));

   /* Oneshot timer fires exactly once */
   CC_ATOMIC_SET32 (&ctx.count, 0U);
   one_timer = os_timer_create (10000U, timer_cb, &ctx, true);
   CHECK (one_timer != NULL);
   os_timer_start (one_timer);
   os_usleep (50000U);
   CHECK (CC_ATOMIC_GET32 (&ctx.count) == 1U);
   os_timer_destroy (one_timer);

   /* Periodic timer fires multiple times, stops cleanly, destroys promptly */
   CC_ATOMIC_SET32 (&ctx.count, 0U);
   rep_timer = os_timer_create (10000U, timer_cb, &ctx, false);
   CHECK (rep_timer != NULL);
   os_timer_set (rep_timer, 10000U);
   os_timer_start (rep_timer);
   os_usleep (60000U);
   CHECK (CC_ATOMIC_GET32 (&ctx.count) >= 3U);

   os_timer_stop (rep_timer);
   os_usleep (5000U);
   stopped_count = CC_ATOMIC_GET32 (&ctx.count);
   os_usleep (40000U);
   CHECK (CC_ATOMIC_GET32 (&ctx.count) == stopped_count);

   t0 = os_tick_current();
   os_timer_destroy (rep_timer);
   elapsed_ns = os_tick_current() - t0;
   CHECK (elapsed_ns < os_tick_from_us (500000U));

   os_timer_destroy (NULL);
   return 0;
}

static int test_time_helpers (void)
{
   uint32_t us0 = os_get_current_time_us();
   os_tick_t t0 = os_tick_current();

   CHECK (os_tick_from_us (250U) == 250000ULL);
   os_tick_sleep (os_tick_from_us (10000U));

   CHECK (os_tick_current() > t0);
   CHECK ((uint32_t)(os_get_current_time_us() - us0) >= 5000U);
   return 0;
}

static uint8_t g_log_type = 0U;
static char g_log_buf[128];

static void test_log_hook (uint8_t type, const char * fmt, ...)
{
   va_list ap;
   g_log_type = type;
   va_start (ap, fmt);
   vsnprintf (g_log_buf, sizeof (g_log_buf), fmt, ap);
   va_end (ap);
}

static int test_log (void)
{
   os_log_t saved = os_log;

   os_log = test_log_hook;
   LOG_INFO (LOG_STATE_ON, "pnet_osal_%d", 42);
   CHECK (g_log_type == (LOG_LEVEL_INFO | LOG_STATE_ON));
   CHECK (strcmp (g_log_buf, "pnet_osal_42") == 0);

   os_log = NULL;
   LOG_ERROR (LOG_STATE_ON, "silenced");
   CHECK (strcmp (g_log_buf, "pnet_osal_42") == 0);

   os_log = saved;
   return 0;
}

int main (void)
{
   CHECK (test_malloc_free() == 0);
   CHECK (test_mutex() == 0);
   CHECK (test_sem() == 0);
   CHECK (test_event_and_thread() == 0);
   CHECK (test_mbox() == 0);
   CHECK (test_timer() == 0);
   CHECK (test_time_helpers() == 0);
   CHECK (test_log() == 0);

   printf ("test_pnet_osal: ALL PASSED\n");
   return 0;
}
