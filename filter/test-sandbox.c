//
// Regression test for the private temporary directory of the filter sandbox.
//
// Licensed under Apache License v2.0. See the file "LICENSE" for more
// information.
//

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "sandbox.h"

#define SKIP 77

static char	spool[PATH_MAX],	// Spool directory
		temp[PATH_MAX + 8],	// TMPDIR of all jobs
		other[PATH_MAX + 32],	// Temporary file of another job
		outside[PATH_MAX + 32];	// File outside of TMPDIR

static int
create(const char *path)
{
  int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);

  if (fd < 0)
    return (0);
  close(fd);
  return (1);
}

static int
check(int ok, const char *what)
{
  if (!ok)
    fprintf(stderr, "FAIL: %s (%s)\n", what, strerror(errno));
  return (ok);
}

//
// Wait up to 10 seconds until a path is gone
//

static int
wait_gone(const char *path)
{
  int i;

  for (i = 0; i < 1000; i ++)
  {
    if (access(path, F_OK) && errno == ENOENT)
      return (1);
    usleep(10000);
  }

  return (0);
}

//
// What the filter does: Enter the sandbox, check it, and report the private
// directory
//

static int
filter(int report)
{
  char		*argv[] = { "filter", "1", "user", "title", "1", "", NULL };
  char		path[PATH_MAX + 32];
  const char	*dir;
  int		ok = 1;

  if (!sandbox_filter(6, argv, 0))
    return (SKIP);

  dir = getenv("TMPDIR");

  ok &= check(open(other, O_RDONLY) < 0 && errno == EACCES,
	      "reading the temporary file of another job is refused");
  ok &= check(open(other, O_WRONLY) < 0 && errno == EACCES,
	      "writing the temporary file of another job is refused");
  ok &= check(unlink(other) < 0 && errno == EACCES,
	      "removing the temporary file of another job is refused");
  ok &= check(strcmp(dir, temp) && !strncmp(dir, temp, strlen(temp)),
	      "TMPDIR is a directory in the old TMPDIR");
  ok &= check(!strcmp(getenv("HOME"), dir), "HOME follows TMPDIR");
  ok &= check(waitpid(-1, NULL, WNOHANG) < 0 && errno == ECHILD,
	      "the filter has no child process it does not know");

  snprintf(path, sizeof(path), "%s/file", dir);
  ok &= check(create(path), "creating a temporary file");
  ok &= check(open(path, O_RDONLY) >= 0, "reading it again");
  snprintf(path, sizeof(path), "%s/sub", dir);
  ok &= check(!mkdir(path, 0700), "creating a directory");
  snprintf(path, sizeof(path), "%s/sub/file", dir);
  ok &= check(create(path), "creating a file in it");
  snprintf(path, sizeof(path), "%s/link", dir);
  ok &= check(!symlink(spool, path), "creating a symbolic link");

  if (write(report, dir, strlen(dir)) < 0)
    ok = 0;
  close(report);

  return (!ok);
}

//
// Run the filter in one of three ways.  Returns 0 on success, 1 on failure, or
// SKIP
//

static int
run(const char *name, int kill_it, int with_child)
{
  int		report[2], hold[2], status, ok = 1;
  char		dir[PATH_MAX], c;
  ssize_t	bytes, len = 0;
  pid_t		pid;

  if (pipe(report) || pipe(hold) || (pid = fork()) < 0)
    return (1);

  if (!pid)
  {
    setpgid(0, 0);
    close(report[0]);
    close(hold[1]);
    status = filter(report[1]);

    if (!status && with_child && fork())
      _exit(0);

    // Stay until the test closes its end
    while (!status && read(hold[0], &c, 1) > 0);
    _exit(status);
  }

  close(report[1]);
  close(hold[0]);

  // This ends only when nobody else has the pipe open, so it also checks that
  // the clean-up process does not keep it open, which would block cupsd
  alarm(30);
  while ((bytes = read(report[0], dir + len, sizeof(dir) - len - 1)) > 0)
    len += bytes;
  alarm(0);
  dir[len] = '\0';
  close(report[0]);

  if (!len)
  {
    waitpid(pid, &status, 0);
    close(hold[1]);
    return (WIFEXITED(status) && WEXITSTATUS(status) == SKIP ? SKIP : 1);
  }

  if (kill_it)
    kill(-pid, SIGKILL);

  if (with_child)
  {
    waitpid(pid, &status, 0);
    usleep(200000);
    ok &= check(!access(dir, F_OK), "the directory stays for a child process");
  }

  close(hold[1]);

  if (!with_child)
    waitpid(pid, &status, 0);

  ok &= check(kill_it ? WIFSIGNALED(status) :
		        WIFEXITED(status) && !WEXITSTATUS(status), "filter");
  ok &= check(wait_gone(dir), "the private directory is removed");
  ok &= check(!access(other, F_OK), "the file of the other job is still there");
  ok &= check(!access(outside, F_OK), "the target of the link is still there");

  printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
  return (!ok);
}

int
main(void)
{
  char	cwd[PATH_MAX - 64];
  int	ret;

  // The sandbox allows all of /tmp and /var/tmp, so do not test there
  if (!getcwd(cwd, sizeof(cwd)) || !strncmp(cwd, "/tmp/", 5) ||
      !strncmp(cwd, "/var/tmp/", 9) || !strncmp(cwd, "/dev/shm/", 9))
  {
    puts("SKIP: Cannot test in this directory");
    return (SKIP);
  }

  snprintf(spool, sizeof(spool), "%s/test-sandbox-XXXXXX", cwd);
  if (!mkdtemp(spool))
  {
    perror(spool);
    return (1);
  }

  snprintf(temp, sizeof(temp), "%s/tmp", spool);
  snprintf(other, sizeof(other), "%s/other", temp);
  snprintf(outside, sizeof(outside), "%s/outside", spool);

  setenv("CUPS_REQUESTROOT", spool, 1);
  setenv("TMPDIR", temp, 1);
  setenv("HOME", temp, 1);
  unsetenv("CUPS_FILTERS_SANDBOX");

  if (mkdir(temp, 0700) || !create(other) || !create(outside))
  {
    perror(temp);
    ret = 1;
  }
  else if ((ret = run("filter exits", 0, 0)) == SKIP)
    puts("SKIP: No sandbox on this system");
  else
  {
    ret |= run("filter gets killed", 1, 0);
    ret |= run("child process outlives the filter", 0, 1);
  }

  unlink(other);
  unlink(outside);
  rmdir(temp);
  rmdir(spool);

  return (ret);
}
