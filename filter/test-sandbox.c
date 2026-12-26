//
// Test for the sandbox of the filters.
//
// Copyright © 2026 by OpenPrinting.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//

//
// Include necessary headers...
//

#include <config.h>
#include "sandbox.h"

#ifdef HAVE_LINUX_LANDLOCK_H
#  include <arpa/inet.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <limits.h>
#  include <netinet/in.h>
#  include <signal.h>
#  include <stdio.h>
#  include <stdlib.h>
#  include <string.h>
#  include <unistd.h>
#  include <linux/landlock.h>
#  include <sys/socket.h>
#  include <sys/stat.h>
#  include <sys/syscall.h>
#  include <sys/wait.h>


//
// Local globals...
//

static int	errors = 0;		// Number of failed checks


//
// 'check()' - Report the result of an access, 0 or an error code.
//

static void
check(const char *what,			// I - Description
      int        result,		// I - Result
      int        expected)		// I - Expected result
{
  if (result != expected)
  {
    printf("FAIL: %s: %s, expected: %s\n", what,
	   result ? strerror(result) : "allowed",
	   expected ? strerror(expected) : "allowed");
    errors ++;
  }
  else
    printf("PASS: %s: %s\n", what, result ? strerror(result) : "allowed");

  fflush(stdout);
}


//
// 'try_open()' - Open a file.
//

static int				// O - 0 or error code
try_open(const char *name,		// I - File name
	 int        flags)		// I - Flags for open()
{
  int		fd;			// File descriptor


  if ((fd = open(name, flags, 0600)) < 0)
    return (errno);

  close(fd);

  return (0);
}


//
// 'try_run()' - Run a program.
//

static int				// O - 0 or error code
try_run(const char *name)		// I - File name
{
  int		status;			// Exit status
  pid_t		pid;			// Process ID


  if ((pid = fork()) == 0)
  {
    execl(name, name, (char *)NULL);
    _exit(errno);
  }

  if (pid < 0 || waitpid(pid, &status, 0) < 0)
    return (errno);

  return (WIFEXITED(status) ? WEXITSTATUS(status) : EINTR);
}


//
// 'try_connect()' - Connect to a local TCP or UDP port.
//

static int				// O - 0 or error code
try_connect(struct sockaddr_in *addr,	// I - Address
	    int                type)	// I - SOCK_STREAM or SOCK_DGRAM
{
  int		fd,			// Socket
		ret = 0;		// Return value


  if ((fd = socket(AF_INET, type, 0)) < 0)
    return (errno);

  if (connect(fd, (struct sockaddr *)addr, sizeof(*addr)))
    ret = errno;

  close(fd);

  return (ret);
}


//
// 'write_file()' - Create a file.
//

static void
write_file(const char *name,		// I - File name
	   const char *data,		// I - Contents
	   mode_t     mode)		// I - Permissions
{
  int		fd;			// File descriptor
  size_t	len = strlen(data);	// Length of the contents


  if ((fd = open(name, O_CREAT | O_TRUNC | O_WRONLY, mode)) < 0 ||
      write(fd, data, len) != (ssize_t)len || close(fd))
  {
    perror(name);
    exit(1);
  }
}


//
// 'main()' - Main entry.
//

int					// O - Exit status
main(void)
{
  int		abi,			// Landlock ABI version
		fd,			// Listening socket
		status;			// Exit status
  char		dir[PATH_MAX - 64],	// Directory for the test
		root[PATH_MAX];		// RequestRoot
  char		*argv[] =		// Arguments of the filter
  {
    "filter", "1", "user", "title", "1", "", "spool/d00001-001", NULL
  };
  struct sockaddr_in addr;		// Address of the listening socket
  socklen_t	addrlen = sizeof(addr);	// Size of the address
  pid_t		pid;			// Process ID


  abi = (int)syscall(__NR_landlock_create_ruleset, NULL, 0,
		     LANDLOCK_CREATE_RULESET_VERSION);
  if (abi < 1)
  {
    puts("SKIP: Landlock is not available");
    return (77);
  }

  // Files in /tmp are always accessible, so use the current directory
  if (!getcwd(dir, sizeof(dir) - 32))
  {
    perror("getcwd");
    return (1);
  }

  if (!strncmp(dir, "/tmp/", 5) || !strncmp(dir, "/var/tmp/", 9) ||
      !strncmp(dir, "/dev/", 5))
  {
    puts("SKIP: The test does not work in a directory for temporary files");
    return (77);
  }

  strcat(dir, "/test-sandbox.XXXXXX");
  if (!mkdtemp(dir) || chdir(dir) || mkdir("spool", 0700) ||
      mkdir("spool/tmp", 0700) || mkdir("spool/tmp/a", 0700))
  {
    perror(dir);
    return (1);
  }

  write_file("spool/d00001-001", "This job", 0600);
  write_file("spool/d00002-001", "Other job", 0600);
  write_file("spool/tmp/script", "#!/bin/sh\nexit 0\n", 0700);
  write_file("output", "", 0600);

  memset(&addr, 0, sizeof(addr));
  addr.sin_family      = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0 ||
      bind(fd, (struct sockaddr *)&addr, sizeof(addr)) || listen(fd, 5) ||
      getsockname(fd, (struct sockaddr *)&addr, &addrlen))
  {
    perror("socket");
    return (1);
  }

  //
  // No restrictions if not started by cupsd or if turned off...
  //

  unsetenv("CUPS_REQUESTROOT");
  unsetenv("CUPS_FILTERS_SANDBOX");
  if (sandbox_filter(7, argv, 0))
  {
    puts("FAIL: Restricted without cupsd");
    return (1);
  }

  snprintf(root, sizeof(root), "%s/spool", dir);
  setenv("CUPS_REQUESTROOT", root, 1);
  setenv("CUPS_FILTERS_SANDBOX", "off", 1);
  if (sandbox_filter(7, argv, 0))
  {
    puts("FAIL: Restricted although turned off");
    return (1);
  }
  unsetenv("CUPS_FILTERS_SANDBOX");

  check("file of another job, not restricted",
	try_open("spool/d00002-001", O_RDONLY), 0);
  check("program in TMPDIR, not restricted", try_run("spool/tmp/script"), 0);
  check("TCP connection, not restricted", try_connect(&addr, SOCK_STREAM), 0);

  //
  // Now with the sandbox...
  //

  snprintf(root, sizeof(root), "%s/spool/tmp", dir);
  setenv("TMPDIR", root, 1);

  if ((pid = fork()) == 0)
  {
    int out = dup(1);			// Original standard output
    int file = open("output", O_WRONLY | O_CLOEXEC);
					// Output of the filter

    dup2(file, 1);
    if (!sandbox_filter(7, argv, 0))
      errors ++;

    status = try_open("/proc/self/fd/1", O_WRONLY);
    dup2(out, 1);
    check("open the output file again", status, 0);

    check("input file", try_open("spool/d00001-001", O_RDONLY), 0);
    check("input file for writing", try_open("spool/d00001-001", O_WRONLY),
	  EACCES);
    check("file of another job", try_open("spool/d00002-001", O_RDONLY),
	  EACCES);
    check("new file in the spool directory",
	  try_open("spool/d00003-001", O_CREAT | O_WRONLY), EACCES);

    check("new file in TMPDIR",
	  try_open("spool/tmp/file", O_CREAT | O_EXCL | O_RDWR), 0);
    check("remove file in TMPDIR", unlink("spool/tmp/file") ? errno : 0, 0);
    check("move file in TMPDIR",
	  rename("spool/tmp/script", "spool/tmp/a/script") ? errno : 0,
	  abi >= 2 ? 0 : EXDEV);
    check("program in TMPDIR",
	  try_run(abi >= 2 ? "spool/tmp/a/script" : "spool/tmp/script"),
	  EACCES);

    check("system file", try_open("/etc/passwd", O_RDONLY), 0);
    check("system program", try_run("/bin/true"), 0);
    check("/dev/null", try_open("/dev/null", O_RDWR), 0);
    check("new file in another directory",
	  try_open("file", O_CREAT | O_WRONLY), EACCES);

    check("TCP connection", try_connect(&addr, SOCK_STREAM),
	  abi >= 4 ? EACCES : 0);
    check("UDP connection", try_connect(&addr, SOCK_DGRAM),
	  abi >= 10 ? EACCES : 0);
    check("signal", kill(getppid(), 0) ? errno : 0, abi >= 6 ? EPERM : 0);

    // A filter which gets called by another filter
    if (!sandbox_filter(7, argv, 0))
    {
      puts("FAIL: Called by another filter: not restricted");
      errors ++;
    }

    _exit(errors ? 1 : 0);
  }

  if (pid < 0 || waitpid(pid, &status, 0) < 0 || status)
    errors ++;

  // Running temporary files allowed, as for foomatic-rip
  if ((pid = fork()) == 0)
  {
    if (!sandbox_filter(7, argv, 1))
      errors ++;

    check("program in TMPDIR, allowed",
	  try_run(abi >= 2 ? "spool/tmp/a/script" : "spool/tmp/script"), 0);
    check("file of another job, programs in TMPDIR allowed",
	  try_open("spool/d00002-001", O_RDONLY), EACCES);

    _exit(errors ? 1 : 0);
  }

  if (pid < 0 || waitpid(pid, &status, 0) < 0 || status)
    errors ++;

  //
  // Clean up...
  //

  unlink("spool/tmp/a/script");
  unlink("spool/tmp/script");
  rmdir("spool/tmp/a");
  rmdir("spool/tmp");
  unlink("spool/d00001-001");
  unlink("spool/d00002-001");
  rmdir("spool");
  unlink("output");
  if (chdir("..") || rmdir(dir))
    perror(dir);

  return (errors ? 1 : 0);
}

#else

int					// O - Exit status
main(void)
{
  return (77);
}
#endif // HAVE_LINUX_LANDLOCK_H
