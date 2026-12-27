//
// Legacy CUPS filter wrapper for cfFilterBannerToPDF() for cups-filters.
//
// Copyright © 2020-2022 by OpenPrinting.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//

//
// Include necessary headers...
//

#include <cupsfilters/filter.h>
#include <ppd/ppd-filter.h>
#include <config.h>
#include <signal.h>
#include "sandbox.h"

//
// Local globals...
//

static int		JobCanceled = 0; // Set to 1 on SIGTERM


//
// Local functions...
//

static void		cancel_job(int sig);


//
// 'main()' - Main entry and processing of driver.
//

int		   // O - Exit status
main(int  argc,	   // I - Number of command-line arguments
     char *argv[]) // I - Command-line arguments
{
  int           ret;
#if defined(HAVE_SIGACTION) && !defined(HAVE_SIGSET)
  struct sigaction action;		// Actions for POSIX signals
#endif // HAVE_SIGACTION && !HAVE_SIGSET

  //
  // Give up access which is not needed to process the job...
  //

  sandbox_filter(argc, argv, 0);

  //
  // Register a signal handler to cleanly cancel a job.
  //

#ifdef HAVE_SIGSET // Use System V signals over POSIX to avoid bugs
  sigset(SIGTERM, cancel_job);
#elif defined(HAVE_SIGACTION)
  memset(&action, 0, sizeof(action));

  sigemptyset(&action.sa_mask);
  action.sa_handler = cancel_job;
  sigaction(SIGTERM, &action, NULL);
#else
  signal(SIGTERM, cancel_job);
#endif // HAVE_SIGSET

  //
  // Fire up the cfFilterBannerToPDF() filter function
  //

  char buf[1024];
  const char *datadir = getenv("CUPS_DATADIR");
  if (!datadir)
    datadir = CUPS_DATADIR;
  snprintf(buf, sizeof(buf), "%s/data", datadir);

  ret = ppdFilterCUPSWrapper(argc, argv, cfFilterBannerToPDF, buf,
			     &JobCanceled);

  if (ret)
    fprintf(stderr, "ERROR: bannertopdf filter function failed.\n");

  return (ret);
}


//
// 'cancel_job()' - Flag the job as canceled.
//

static void
cancel_job(int sig)			// I - Signal number (unused)
{
  (void)sig;

  JobCanceled = 1;
}
