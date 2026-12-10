/*********************************************************************
 *        _       _         _
 *  _ __ | |_  _ | |  __ _ | |__   ___
 * | '__|| __|(_)| | / _` || '_ \ / __|
 * | |   | |_  _ | || (_| || |_) |\__ \
 * |_|    \__|(_)|_| \__,_||_.__/ |___/
 *
 * www.rt-labs.com
 * Copyright 2017 rt-labs AB, Sweden.
 *
 * This software is licensed under the terms of the BSD 3-clause
 * license. See the file LICENSE distributed with this software for
 * full license information.
 ********************************************************************/

#define _GNU_SOURCE /* For pthread_setname_np() */

#include "pnet_osal.h"
#include "sys/osal_sys.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

/* Priority of timer callback thread (if USE_SCHED_FIFO is set) */
#define TIMER_PRIO 30U

#define USECS_PER_SEC 1000000ULL
#define NSECS_PER_SEC 1000000000ULL

struct os_thread_start
{
   void (*entry) (void * arg);
   void * arg;
};

static size_t os_min_stack_size (void)
{
   long min_stack = PTHREAD_STACK_MIN;
   return (min_stack > 0) ? (size_t)min_stack : 16384U;
}

static void * os_thread_trampoline (void * raw)
{
   struct os_thread_start * start = (struct os_thread_start *)raw;
   void (*entry) (void * arg)     = start->entry;
   void * arg                     = start->arg;

   free (start);
   entry (arg);
   return NULL;
}

static int os_init_pi_mutex (pthread_mutex_t * mutex, int mutex_type)
{
   pthread_mutexattr_t mattr;
   int rc;

   CC_STATIC_ASSERT (_POSIX_THREAD_PRIO_INHERIT > 0);
   rc = pthread_mutexattr_init (&mattr);
   if (rc != 0)
   {
      return rc;
   }

   rc = pthread_mutexattr_setprotocol (&mattr, PTHREAD_PRIO_INHERIT);
   if (rc == 0)
   {
      rc = pthread_mutexattr_settype (&mattr, mutex_type);
   }
   if (rc == 0)
   {
      rc = pthread_mutex_init (mutex, &mattr);
   }

   (void)pthread_mutexattr_destroy (&mattr);
   return rc;
}

static int os_init_mono_cond (pthread_cond_t * cond)
{
   pthread_condattr_t cattr;
   int rc;

   rc = pthread_condattr_init (&cattr);
   if (rc != 0)
   {
      return rc;
   }

   rc = pthread_condattr_setclock (&cattr, CLOCK_MONOTONIC);
   if (rc == 0)
   {
      rc = pthread_cond_init (cond, &cattr);
   }

   (void)pthread_condattr_destroy (&cattr);
   return rc;
}

static int os_make_abs_deadline (uint32_t timeout_ms, struct timespec * ts)
{
   uint64_t nsec;

   if (clock_gettime (CLOCK_MONOTONIC, ts) != 0)
   {
      return -1;
   }

   nsec        = (uint64_t)ts->tv_nsec + (uint64_t)timeout_ms * 1000000ULL;
   ts->tv_sec += (time_t)(nsec / NSECS_PER_SEC);
   ts->tv_nsec = (long)(nsec % NSECS_PER_SEC);
   return 0;
}

void * os_malloc (size_t size)
{
   return malloc (size);
}

void os_free (void * ptr)
{
   free (ptr);
}

os_thread_t * os_thread_create (
   const char * name,
   uint32_t priority,
   size_t stacksize,
   void (*entry) (void * arg),
   void * arg)
{
   int result;
   os_thread_t * thread;
   struct os_thread_start * start;
   pthread_attr_t attr;
   size_t base_stack;
   size_t total_stack;

   if (entry == NULL)
   {
      return NULL;
   }

   thread = (os_thread_t *)calloc (1, sizeof (*thread));
   start  = (struct os_thread_start *)malloc (sizeof (*start));
   if ((thread == NULL) || (start == NULL))
   {
      free (start);
      free (thread);
      return NULL;
   }

   start->entry = entry;
   start->arg   = arg;

   if (pthread_attr_init (&attr) != 0)
   {
      free (start);
      free (thread);
      return NULL;
   }

   base_stack  = os_min_stack_size();
   total_stack = (stacksize > (SIZE_MAX - base_stack)) ? SIZE_MAX : (base_stack + stacksize);
   result      = pthread_attr_setstacksize (&attr, total_stack);

#if defined(USE_SCHED_FIFO)
   CC_STATIC_ASSERT (_POSIX_THREAD_PRIORITY_SCHEDULING > 0);
   if (result == 0)
   {
      struct sched_param param;
      memset (&param, 0, sizeof (param));
      param.sched_priority = (int)priority;
      result               = pthread_attr_setinheritsched (&attr, PTHREAD_EXPLICIT_SCHED);
      if (result == 0)
      {
         result = pthread_attr_setschedpolicy (&attr, SCHED_FIFO);
      }
      if (result == 0)
      {
         result = pthread_attr_setschedparam (&attr, &param);
      }
   }
#else
   (void)priority;
#endif

   if (result == 0)
   {
      result = pthread_create (&thread->thread, &attr, os_thread_trampoline, start);
   }
   (void)pthread_attr_destroy (&attr);

   if (result != 0)
   {
      free (start);
      free (thread);
      return NULL;
   }

   if (name != NULL)
   {
      char tname[16];
      strncpy (tname, name, sizeof (tname) - 1U);
      tname[sizeof (tname) - 1U] = '\0';
      (void)pthread_setname_np (thread->thread, tname);
   }

   return thread;
}

os_mutex_t * os_mutex_create (void)
{
   os_mutex_t * mutex = (os_mutex_t *)calloc (1, sizeof (*mutex));
   if (mutex == NULL)
   {
      return NULL;
   }

   if (os_init_pi_mutex (&mutex->mutex, PTHREAD_MUTEX_RECURSIVE) != 0)
   {
      free (mutex);
      return NULL;
   }

   return mutex;
}

void os_mutex_lock (os_mutex_t * mutex)
{
   if (mutex != NULL)
   {
      (void)pthread_mutex_lock (&mutex->mutex);
   }
}

void os_mutex_unlock (os_mutex_t * mutex)
{
   if (mutex != NULL)
   {
      (void)pthread_mutex_unlock (&mutex->mutex);
   }
}

void os_mutex_destroy (os_mutex_t * mutex)
{
   if (mutex == NULL)
   {
      return;
   }

   (void)pthread_mutex_destroy (&mutex->mutex);
   free (mutex);
}

os_sem_t * os_sem_create (size_t count)
{
   os_sem_t * sem = (os_sem_t *)calloc (1, sizeof (*sem));
   if (sem == NULL)
   {
      return NULL;
   }

   if (os_init_mono_cond (&sem->cond) != 0)
   {
      free (sem);
      return NULL;
   }

   if (os_init_pi_mutex (&sem->mutex, PTHREAD_MUTEX_NORMAL) != 0)
   {
      (void)pthread_cond_destroy (&sem->cond);
      free (sem);
      return NULL;
   }

   sem->count = count;
   return sem;
}

bool os_sem_wait (os_sem_t * sem, uint32_t time)
{
   struct timespec ts;
   int error = 0;

   if (sem == NULL)
   {
      return true;
   }

   if (time != OS_WAIT_FOREVER)
   {
      if (os_make_abs_deadline (time, &ts) != 0)
      {
         return true;
      }
   }

   (void)pthread_mutex_lock (&sem->mutex);
   while (sem->count == 0U)
   {
      if (time != OS_WAIT_FOREVER)
      {
         error = pthread_cond_timedwait (&sem->cond, &sem->mutex, &ts);
      }
      else
      {
         error = pthread_cond_wait (&sem->cond, &sem->mutex);
      }

      if (error != 0)
      {
         (void)pthread_mutex_unlock (&sem->mutex);
         return true;
      }
   }

   sem->count--;
   (void)pthread_mutex_unlock (&sem->mutex);
   return false;
}

void os_sem_signal (os_sem_t * sem)
{
   if (sem == NULL)
   {
      return;
   }

   (void)pthread_mutex_lock (&sem->mutex);
   sem->count++;
   (void)pthread_cond_signal (&sem->cond);
   (void)pthread_mutex_unlock (&sem->mutex);
}

void os_sem_destroy (os_sem_t * sem)
{
   if (sem == NULL)
   {
      return;
   }

   (void)pthread_cond_destroy (&sem->cond);
   (void)pthread_mutex_destroy (&sem->mutex);
   free (sem);
}

void os_usleep (uint32_t usec)
{
   struct timespec ts;
   struct timespec remain;

   ts.tv_sec  = (time_t)((uint64_t)usec / USECS_PER_SEC);
   ts.tv_nsec = (long)(((uint64_t)usec % USECS_PER_SEC) * 1000ULL);
   while (clock_nanosleep (CLOCK_MONOTONIC, 0, &ts, &remain) == EINTR)
   {
      ts = remain;
   }
}

uint32_t os_get_current_time_us (void)
{
   struct timespec ts;

   if (clock_gettime (CLOCK_MONOTONIC, &ts) != 0)
   {
      return 0U;
   }

   return (uint32_t)((uint64_t)ts.tv_sec * USECS_PER_SEC + (uint64_t)(ts.tv_nsec / 1000L));
}

os_tick_t os_tick_current (void)
{
   struct timespec ts;

   if (clock_gettime (CLOCK_MONOTONIC, &ts) != 0)
   {
      return 0U;
   }

   return (os_tick_t)((uint64_t)ts.tv_sec * NSECS_PER_SEC + (uint64_t)ts.tv_nsec);
}

os_tick_t os_tick_from_us (uint32_t us)
{
   return (os_tick_t)us * 1000ULL;
}

void os_tick_sleep (os_tick_t tick)
{
   struct timespec ts;
   struct timespec remain;

   ts.tv_sec  = (time_t)(tick / NSECS_PER_SEC);
   ts.tv_nsec = (long)(tick % NSECS_PER_SEC);
   while (clock_nanosleep (CLOCK_MONOTONIC, 0, &ts, &remain) == EINTR)
   {
      ts = remain;
   }
}

os_event_t * os_event_create (void)
{
   os_event_t * event = (os_event_t *)calloc (1, sizeof (*event));
   if (event == NULL)
   {
      return NULL;
   }

   if (os_init_mono_cond (&event->cond) != 0)
   {
      free (event);
      return NULL;
   }

   if (os_init_pi_mutex (&event->mutex, PTHREAD_MUTEX_NORMAL) != 0)
   {
      (void)pthread_cond_destroy (&event->cond);
      free (event);
      return NULL;
   }

   event->flags = 0U;
   return event;
}

bool os_event_wait (os_event_t * event, uint32_t mask, uint32_t * value, uint32_t time)
{
   struct timespec ts;
   int error = 0;

   if (event == NULL)
   {
      return true;
   }

   if (time != OS_WAIT_FOREVER)
   {
      if (os_make_abs_deadline (time, &ts) != 0)
      {
         return true;
      }
   }

   (void)pthread_mutex_lock (&event->mutex);
   while ((event->flags & mask) == 0U)
   {
      if (time != OS_WAIT_FOREVER)
      {
         error = pthread_cond_timedwait (&event->cond, &event->mutex, &ts);
      }
      else
      {
         error = pthread_cond_wait (&event->cond, &event->mutex);
      }

      if (error != 0)
      {
         break;
      }
   }

   if (value != NULL)
   {
      *value = event->flags & mask;
   }
   (void)pthread_mutex_unlock (&event->mutex);
   return (error != 0);
}

void os_event_set (os_event_t * event, uint32_t value)
{
   if (event == NULL)
   {
      return;
   }

   (void)pthread_mutex_lock (&event->mutex);
   event->flags |= value;
   (void)pthread_cond_broadcast (&event->cond);
   (void)pthread_mutex_unlock (&event->mutex);
}

void os_event_clr (os_event_t * event, uint32_t value)
{
   if (event == NULL)
   {
      return;
   }

   (void)pthread_mutex_lock (&event->mutex);
   event->flags &= ~value;
   (void)pthread_mutex_unlock (&event->mutex);
}

void os_event_destroy (os_event_t * event)
{
   if (event == NULL)
   {
      return;
   }

   (void)pthread_cond_destroy (&event->cond);
   (void)pthread_mutex_destroy (&event->mutex);
   free (event);
}

os_mbox_t * os_mbox_create (size_t size)
{
   os_mbox_t * mbox;

   if ((size == 0U) || (size > ((SIZE_MAX - sizeof (*mbox)) / sizeof (void *))))
   {
      return NULL;
   }

   mbox = (os_mbox_t *)calloc (1, sizeof (*mbox) + size * sizeof (void *));
   if (mbox == NULL)
   {
      return NULL;
   }

   if (os_init_mono_cond (&mbox->not_empty) != 0)
   {
      free (mbox);
      return NULL;
   }

   if (os_init_mono_cond (&mbox->not_full) != 0)
   {
      (void)pthread_cond_destroy (&mbox->not_empty);
      free (mbox);
      return NULL;
   }

   if (os_init_pi_mutex (&mbox->mutex, PTHREAD_MUTEX_NORMAL) != 0)
   {
      (void)pthread_cond_destroy (&mbox->not_full);
      (void)pthread_cond_destroy (&mbox->not_empty);
      free (mbox);
      return NULL;
   }

   mbox->size = size;
   return mbox;
}

bool os_mbox_fetch (os_mbox_t * mbox, void ** msg, uint32_t time)
{
   struct timespec ts;
   int error = 0;

   if ((mbox == NULL) || (msg == NULL))
   {
      return true;
   }

   if (time != OS_WAIT_FOREVER)
   {
      if (os_make_abs_deadline (time, &ts) != 0)
      {
         return true;
      }
   }

   (void)pthread_mutex_lock (&mbox->mutex);
   while (mbox->count == 0U)
   {
      if (time != OS_WAIT_FOREVER)
      {
         error = pthread_cond_timedwait (&mbox->not_empty, &mbox->mutex, &ts);
      }
      else
      {
         error = pthread_cond_wait (&mbox->not_empty, &mbox->mutex);
      }

      if (error != 0)
      {
         (void)pthread_mutex_unlock (&mbox->mutex);
         return true;
      }
   }

   *msg = mbox->msg[mbox->r++];
   if (mbox->r == mbox->size)
   {
      mbox->r = 0U;
   }
   mbox->count--;
   (void)pthread_cond_signal (&mbox->not_full);
   (void)pthread_mutex_unlock (&mbox->mutex);
   return false;
}

bool os_mbox_post (os_mbox_t * mbox, void * msg, uint32_t time)
{
   struct timespec ts;
   int error = 0;

   if (mbox == NULL)
   {
      return true;
   }

   if (time != OS_WAIT_FOREVER)
   {
      if (os_make_abs_deadline (time, &ts) != 0)
      {
         return true;
      }
   }

   (void)pthread_mutex_lock (&mbox->mutex);
   while (mbox->count == mbox->size)
   {
      if (time != OS_WAIT_FOREVER)
      {
         error = pthread_cond_timedwait (&mbox->not_full, &mbox->mutex, &ts);
      }
      else
      {
         error = pthread_cond_wait (&mbox->not_full, &mbox->mutex);
      }

      if (error != 0)
      {
         (void)pthread_mutex_unlock (&mbox->mutex);
         return true;
      }
   }

   mbox->msg[mbox->w++] = msg;
   if (mbox->w == mbox->size)
   {
      mbox->w = 0U;
   }
   mbox->count++;
   (void)pthread_cond_signal (&mbox->not_empty);
   (void)pthread_mutex_unlock (&mbox->mutex);
   return false;
}

void os_mbox_destroy (os_mbox_t * mbox)
{
   if (mbox == NULL)
   {
      return;
   }

   (void)pthread_cond_destroy (&mbox->not_empty);
   (void)pthread_cond_destroy (&mbox->not_full);
   (void)pthread_mutex_destroy (&mbox->mutex);
   free (mbox);
}

static void os_timer_drain_fd (int fd)
{
   uint64_t val;

   while (read (fd, &val, sizeof (val)) > 0)
   {
   }
}

static void os_timer_thread (void * arg)
{
   os_timer_t * timer = (os_timer_t *)arg;
   struct pollfd pfds[2];

   pfds[0].fd     = timer->wake_fd;
   pfds[0].events = POLLIN;
   pfds[1].fd     = timer->timer_fd;
   pfds[1].events = POLLIN;

   for (;;)
   {
      int rc = poll (pfds, 2U, -1);
      if (rc < 0)
      {
         if (errno == EINTR)
         {
            continue;
         }
         break;
      }

      if ((pfds[0].revents & POLLIN) != 0)
      {
         bool should_exit;

         os_timer_drain_fd (timer->wake_fd);
         (void)pthread_mutex_lock (&timer->lock);
         should_exit = timer->exit;
         (void)pthread_mutex_unlock (&timer->lock);
         if (should_exit)
         {
            break;
         }
      }

      if ((pfds[1].revents & POLLIN) != 0)
      {
         uint64_t expirations = 0;
         ssize_t n            = read (timer->timer_fd, &expirations, sizeof (expirations));

         if ((n == (ssize_t)sizeof (expirations)) && (expirations > 0U))
         {
            bool should_exit;
            void (*fn) (os_timer_t *, void *);
            void * fn_arg;

            (void)pthread_mutex_lock (&timer->lock);
            should_exit = timer->exit;
            fn          = timer->fn;
            fn_arg      = timer->arg;
            (void)pthread_mutex_unlock (&timer->lock);

            if (should_exit)
            {
               break;
            }
            if (fn != NULL)
            {
               fn (timer, fn_arg);
            }
         }
      }
   }
}

os_timer_t * os_timer_create (
   uint32_t us,
   void (*fn) (os_timer_t *, void * arg),
   void * arg,
   bool oneshot)
{
   os_timer_t * timer;

   if (fn == NULL)
   {
      return NULL;
   }

   timer = (os_timer_t *)calloc (1, sizeof (*timer));
   if (timer == NULL)
   {
      return NULL;
   }

   timer->timer_fd = timerfd_create (CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
   timer->wake_fd  = eventfd (0, EFD_CLOEXEC | EFD_NONBLOCK);
   if ((timer->timer_fd < 0) || (timer->wake_fd < 0))
   {
      if (timer->timer_fd >= 0)
      {
         (void)close (timer->timer_fd);
      }
      if (timer->wake_fd >= 0)
      {
         (void)close (timer->wake_fd);
      }
      free (timer);
      return NULL;
   }

   if (os_init_pi_mutex (&timer->lock, PTHREAD_MUTEX_NORMAL) != 0)
   {
      (void)close (timer->timer_fd);
      (void)close (timer->wake_fd);
      free (timer);
      return NULL;
   }

   timer->fn      = fn;
   timer->arg     = arg;
   timer->us      = us;
   timer->oneshot = oneshot;
   timer->exit    = false;

   timer->thread = os_thread_create ("os_timer", TIMER_PRIO, 16384U, os_timer_thread, timer);
   if (timer->thread == NULL)
   {
      (void)pthread_mutex_destroy (&timer->lock);
      (void)close (timer->timer_fd);
      (void)close (timer->wake_fd);
      free (timer);
      return NULL;
   }

   return timer;
}

void os_timer_set (os_timer_t * timer, uint32_t us)
{
   if (timer == NULL)
   {
      return;
   }

   (void)pthread_mutex_lock (&timer->lock);
   timer->us = us;
   (void)pthread_mutex_unlock (&timer->lock);
}

void os_timer_start (os_timer_t * timer)
{
   struct itimerspec its;
   uint32_t us;
   bool oneshot;

   if (timer == NULL)
   {
      return;
   }

   memset (&its, 0, sizeof (its));
   (void)pthread_mutex_lock (&timer->lock);
   us      = timer->us;
   oneshot = timer->oneshot;

   if (us > 0U)
   {
      uint64_t sec           = (uint64_t)us / USECS_PER_SEC;
      uint64_t rem_us        = (uint64_t)us % USECS_PER_SEC;
      its.it_value.tv_sec    = (time_t)sec;
      its.it_value.tv_nsec   = (long)(rem_us * 1000ULL);
      its.it_interval.tv_sec = oneshot ? 0 : its.it_value.tv_sec;
      its.it_interval.tv_nsec = oneshot ? 0 : its.it_value.tv_nsec;
   }

   (void)timerfd_settime (timer->timer_fd, 0, &its, NULL);
   (void)pthread_mutex_unlock (&timer->lock);
}

void os_timer_stop (os_timer_t * timer)
{
   struct itimerspec its;

   if (timer == NULL)
   {
      return;
   }

   memset (&its, 0, sizeof (its));
   (void)pthread_mutex_lock (&timer->lock);
   (void)timerfd_settime (timer->timer_fd, 0, &its, NULL);
   os_timer_drain_fd (timer->timer_fd);
   (void)pthread_mutex_unlock (&timer->lock);
}

void os_timer_destroy (os_timer_t * timer)
{
   struct itimerspec its;
   uint64_t one = 1U;

   if (timer == NULL)
   {
      return;
   }

   memset (&its, 0, sizeof (its));
   (void)pthread_mutex_lock (&timer->lock);
   timer->exit = true;
   (void)timerfd_settime (timer->timer_fd, 0, &its, NULL);
   os_timer_drain_fd (timer->timer_fd);
   (void)pthread_mutex_unlock (&timer->lock);

   while (write (timer->wake_fd, &one, sizeof (one)) < 0)
   {
      if (errno != EINTR)
      {
         break;
      }
   }

   if (timer->thread != NULL)
   {
      (void)pthread_join (timer->thread->thread, NULL);
      free (timer->thread);
   }
   (void)close (timer->timer_fd);
   (void)close (timer->wake_fd);
   (void)pthread_mutex_destroy (&timer->lock);
   free (timer);
}
