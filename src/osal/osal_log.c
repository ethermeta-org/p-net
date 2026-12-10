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

#define _POSIX_C_SOURCE 200809L

#include "pnet_osal_log.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static void os_log_impl (uint8_t type, const char * fmt, ...)
{
   va_list list;
   struct timespec ts = {0, 0};
   const char * level = "LOG  ";

   if (clock_gettime (CLOCK_MONOTONIC, &ts) != 0)
   {
      ts.tv_sec  = 0;
      ts.tv_nsec = 0;
   }

   switch (LOG_LEVEL_GET (type))
   {
   case LOG_LEVEL_DEBUG:
      level = "DEBUG";
      break;
   case LOG_LEVEL_INFO:
      level = "INFO ";
      break;
   case LOG_LEVEL_WARNING:
      level = "WARN ";
      break;
   case LOG_LEVEL_ERROR:
      level = "ERROR";
      break;
   case LOG_LEVEL_FATAL:
      level = "FATAL";
      break;
   default:
      break;
   }

   fprintf (
      stderr,
      "[%llu.%06llu %s] ",
      (unsigned long long)ts.tv_sec,
      (unsigned long long)(ts.tv_nsec / 1000L),
      level);

   va_start (list, fmt);
   vfprintf (stderr, fmt, list);
   va_end (list);
   fflush (stderr);
}

os_log_t os_log = os_log_impl;
