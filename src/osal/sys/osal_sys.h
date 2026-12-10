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

#ifndef PNET_OSAL_SYS_H
#define PNET_OSAL_SYS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct os_thread
{
   pthread_t thread;
} os_thread_t;

typedef struct os_mutex
{
   pthread_mutex_t mutex;
} os_mutex_t;

typedef struct os_sem
{
   pthread_cond_t cond;
   pthread_mutex_t mutex;
   size_t count;
} os_sem_t;

typedef struct os_event
{
   pthread_cond_t cond;
   pthread_mutex_t mutex;
   uint32_t flags;
} os_event_t;

typedef struct os_mbox
{
   pthread_cond_t not_empty;
   pthread_cond_t not_full;
   pthread_mutex_t mutex;
   size_t r;
   size_t w;
   size_t count;
   size_t size;
   void * msg[];
} os_mbox_t;

typedef struct os_timer
{
   int timer_fd;
   int wake_fd;
   os_thread_t * thread;
   pthread_mutex_t lock;
   bool exit;
   void (*fn) (struct os_timer *, void * arg);
   void * arg;
   uint32_t us;
   bool oneshot;
} os_timer_t;

#ifdef __cplusplus
}
#endif

#endif /* PNET_OSAL_SYS_H */
