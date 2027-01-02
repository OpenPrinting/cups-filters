//
// Sandbox for the CUPS filters of cups-filters.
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
#  include <dirent.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <limits.h>
#  include <stdint.h>
#  include <stdio.h>
#  include <stdlib.h>
#  include <string.h>
#  include <strings.h>
#  include <unistd.h>
#  include <linux/landlock.h>
#  include <signal.h>
#  include <sys/prctl.h>
#  include <sys/stat.h>
#  include <sys/syscall.h>
#  include <sys/wait.h>


//
// Constants which older kernel headers do not have...
//

#  ifndef LANDLOCK_ACCESS_FS_REFER
#    define LANDLOCK_ACCESS_FS_REFER		(1ULL << 13)
#  endif // !LANDLOCK_ACCESS_FS_REFER
#  ifndef LANDLOCK_ACCESS_FS_TRUNCATE
#    define LANDLOCK_ACCESS_FS_TRUNCATE		(1ULL << 14)
#  endif // !LANDLOCK_ACCESS_FS_TRUNCATE
#  ifndef LANDLOCK_ACCESS_NET_BIND_TCP
#    define LANDLOCK_ACCESS_NET_BIND_TCP	(1ULL << 0)
#    define LANDLOCK_ACCESS_NET_CONNECT_TCP	(1ULL << 1)
#  endif // !LANDLOCK_ACCESS_NET_BIND_TCP
#  ifndef LANDLOCK_ACCESS_NET_BIND_UDP
#    define LANDLOCK_ACCESS_NET_BIND_UDP	(1ULL << 2)
#    define LANDLOCK_ACCESS_NET_CONNECT_SEND_UDP (1ULL << 3)
#  endif // !LANDLOCK_ACCESS_NET_BIND_UDP
#  ifndef LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET
#    define LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET (1ULL << 0)
#    define LANDLOCK_SCOPE_SIGNAL		(1ULL << 1)
#  endif // !LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET


//
// Access rights...
//

// Read files and run programs
#  define SANDBOX_READ		(LANDLOCK_ACCESS_FS_EXECUTE | \
				 LANDLOCK_ACCESS_FS_READ_FILE | \
				 LANDLOCK_ACCESS_FS_READ_DIR)

// Use temporary files, but do not run programs from there
#  define SANDBOX_TEMP		(LANDLOCK_ACCESS_FS_READ_FILE | \
				 LANDLOCK_ACCESS_FS_READ_DIR | \
				 LANDLOCK_ACCESS_FS_WRITE_FILE | \
				 LANDLOCK_ACCESS_FS_TRUNCATE | \
				 LANDLOCK_ACCESS_FS_REMOVE_DIR | \
				 LANDLOCK_ACCESS_FS_REMOVE_FILE | \
				 LANDLOCK_ACCESS_FS_MAKE_DIR | \
				 LANDLOCK_ACCESS_FS_MAKE_REG | \
				 LANDLOCK_ACCESS_FS_MAKE_SOCK | \
				 LANDLOCK_ACCESS_FS_MAKE_FIFO | \
				 LANDLOCK_ACCESS_FS_MAKE_SYM | \
				 LANDLOCK_ACCESS_FS_REFER)

// Everything that gets restricted
#  define SANDBOX_ALL		(SANDBOX_READ | SANDBOX_TEMP | \
				 LANDLOCK_ACCESS_FS_MAKE_CHAR | \
				 LANDLOCK_ACCESS_FS_MAKE_BLOCK)

// The part of it that applies to files
#  define SANDBOX_FILE		(LANDLOCK_ACCESS_FS_EXECUTE | \
				 LANDLOCK_ACCESS_FS_READ_FILE | \
				 LANDLOCK_ACCESS_FS_WRITE_FILE | \
				 LANDLOCK_ACCESS_FS_TRUNCATE)


//
// Types...
//

typedef struct sandbox_attr_s		// struct landlock_ruleset_attr, which
					// is smaller in older kernel headers
{
  uint64_t	handled_access_fs,	// Restricted file system accesses
		handled_access_net,	// Restricted network accesses
		scoped;			// Restricted IPC
} sandbox_attr_t;

typedef struct sandbox_path_s		// Path with its own access rights
{
  char		*path;			// Absolute path without symlinks
  uint64_t	access;			// Allowed accesses, 0 for none
} sandbox_path_t;

typedef struct sandbox_s		// Sandbox being set up
{
  int		fd;			// Landlock rule set
  uint64_t	handled;		// Supported file system access rights
  int		num_paths;		// Number of paths
  sandbox_path_t paths[16];		// Paths with their own access rights
} sandbox_t;


//
// 'sandbox_contains()' - Check whether a path is a directory, or below it.
//

static int				// O - 1 if it is, 0 if not
sandbox_contains(const char *dir,	// I - Path of the directory
		 const char *path)	// I - Path to check
{
  size_t	len = strlen(dir);	// Length of the directory's path


  return (!strncmp(dir, path, len) && (!path[len] || path[len] == '/'));
}


//
// 'sandbox_add_path()' - Remember a directory which has its own access rights.
//

static void
sandbox_add_path(sandbox_t  *sb,	// I - Sandbox
		 const char *path,	// I - Path of the directory
		 uint64_t   access)	// I - Allowed accesses, 0 for none
{
  char		*real;			// Path without symbolic links


  // A directory which does not exist does not need a rule
  if (sb->num_paths < (int)(sizeof(sb->paths) / sizeof(sb->paths[0])) &&
      (real = realpath(path, NULL)) != NULL)
  {
    sb->paths[sb->num_paths].path   = real;
    sb->paths[sb->num_paths].access = access;
    sb->num_paths ++;
  }
}


//
// 'sandbox_allow_path()' - Allow access to a file, or to a directory and
//                          everything below it.
//

static void
sandbox_allow_path(sandbox_t  *sb,	// I - Sandbox
		   const char *path,	// I - Path
		   uint64_t   access)	// I - Allowed accesses
{
  struct landlock_path_beneath_attr rule;
					// Rule for the path


  // What cannot be opened is not accessible for the filter anyway
  if ((rule.parent_fd = open(path, O_PATH | O_CLOEXEC)) < 0)
    return;

  rule.allowed_access = access & sb->handled;

  if (syscall(__NR_landlock_add_rule, sb->fd, LANDLOCK_RULE_PATH_BENEATH,
	      &rule, 0) && errno == EINVAL)
  {
    // Not a directory, so the rights for directories are not valid
    rule.allowed_access &= SANDBOX_FILE;
    syscall(__NR_landlock_add_rule, sb->fd, LANDLOCK_RULE_PATH_BENEATH,
	    &rule, 0);
  }

  close(rule.parent_fd);
}


//
// 'sandbox_allow_tree()' - Allow to read everything in a directory, except the
//                          paths which have their own access rights.
//

static int				// O - 1 on success, 0 on error
sandbox_allow_tree(sandbox_t  *sb,	// I - Sandbox
		   const char *dir)	// I - Path of the directory
{
  int		i,			// Looping var
		ret = 1;		// Return value
  DIR		*dp;			// Directory
  struct dirent	*entry;			// Directory entry
  struct stat	info;			// File information
  char		path[PATH_MAX];		// Path of the entry


  if ((dp = opendir(dir)) == NULL)
    return (0);

  while (ret && (entry = readdir(dp)) != NULL)
  {
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") ||
	snprintf(path, sizeof(path), "%s/%s", dir[1] ? dir : "",
		 entry->d_name) >= (int)sizeof(path))
      continue;

    // The target of a symbolic link gets its own rule, if at all
    if (entry->d_type == DT_LNK ||
	(entry->d_type == DT_UNKNOWN &&
	 (lstat(path, &info) || S_ISLNK(info.st_mode))))
      continue;

    // Is this one of the paths, or does it contain one?
    for (i = 0; i < sb->num_paths; i ++)
      if (!strcmp(path, sb->paths[i].path))
	break;

    if (i < sb->num_paths)
      continue;

    for (i = 0; i < sb->num_paths; i ++)
      if (sandbox_contains(path, sb->paths[i].path))
	break;

    if (i < sb->num_paths)
      ret = sandbox_allow_tree(sb, path);
    else
      sandbox_allow_path(sb, path, SANDBOX_READ);
  }

  closedir(dp);

  return (ret);
}


//
// 'sandbox_remove_tree()' - Remove everything in a directory.
//
// The filter controls what is in there, so never follow a symbolic link.
//

static void
sandbox_remove_tree(int dirfd,		// I - Directory, gets closed
		    int depth)		// I - Maximum depth of sub-directories
{
  int		fd;			// Sub-directory
  DIR		*dp;			// Directory
  struct dirent	*entry;			// Directory entry


  if ((dp = fdopendir(dirfd)) == NULL)
  {
    close(dirfd);
    return;
  }

  while ((entry = readdir(dp)) != NULL)
  {
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") ||
	!unlinkat(dirfd, entry->d_name, 0) || depth <= 0)
      continue;

    if ((fd = openat(dirfd, entry->d_name, O_RDONLY | O_DIRECTORY |
		     O_NOFOLLOW | O_CLOEXEC)) >= 0)
    {
      sandbox_remove_tree(fd, depth - 1);
      unlinkat(dirfd, entry->d_name, AT_REMOVEDIR);
    }
  }

  closedir(dp);
}


//
// 'sandbox_cleanup()' - Remove the private directory for temporary files as
//                       soon as the filter is gone.
//
// This runs in a process of its own, outside of the sandbox.  So it also works
// if the filter crashes or gets killed.
//

static void
sandbox_cleanup(int        alive,	// I - Pipe, closed by the filter's exit
		int        parent,	// I - Directory which contains it
		const char *name)	// I - Name of the private directory
{
  int		fd;			// Private directory
  char		c;			// Byte from the pipe
  ssize_t	bytes;			// Result of read()


  // A canceled job must not stop the clean-up.  cupsd signals the process
  // group of the filter, which setsid() has left, systemd the whole service
  signal(SIGTERM, SIG_IGN);
  signal(SIGHUP, SIG_IGN);
  signal(SIGINT, SIG_IGN);

  // cupsd waits until nobody has the pipes of the job open any more, so close
  // everything except the two descriptors needed here
  if (dup2(alive, 0) < 0 || dup2(parent, 1) < 0)
    return;
#  ifdef __NR_close_range
  if (syscall(__NR_close_range, 2, ~0U, 0))
#  endif // __NR_close_range
    for (fd = (int)sysconf(_SC_OPEN_MAX) - 1; fd > 1; fd --)
      close(fd);

  if (chdir("/"))
    return;

  while ((bytes = read(0, &c, 1)) > 0 || (bytes < 0 && errno == EINTR));

  if ((fd = openat(1, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW |
		   O_CLOEXEC)) >= 0)
    sandbox_remove_tree(fd, 32);

  unlinkat(1, name, AT_REMOVEDIR);
}


//
// 'sandbox_private_temp()' - Create a directory for the temporary files of
//                            this filter only.
//
// A directory which cannot be cleaned up is not used, as it could contain
// copies of the job's document.
//

static int				// O - 1 on success, 0 on error
sandbox_private_temp(const char *tmpdir,// I - Directory for temporary files
		     char       *path,	// O - Path of the private directory
		     size_t     pathsize)
					// I - Size of the path buffer
{
  int		parent = -1,		// Directory for temporary files
		fds[2],			// Pipe for noticing the filter's exit
		alive[2] = { -1, -1 },	// The same, with higher numbers
		status;			// Exit status
  pid_t		pid,			// Process ID
		ret;			// Result of waitpid()


  if (snprintf(path, pathsize, "%s/filter-XXXXXX", tmpdir) >= (int)pathsize ||
      !mkdtemp(path))
    return (0);

  // The descriptor numbers 3 and 4 are the back and side channel, so do not use
  // low numbers, even if they are free.  The children of the filter have to
  // inherit the write end, as they can still use the files
  if ((status = open(tmpdir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) >= 0)
  {
    parent = fcntl(status, F_DUPFD_CLOEXEC, 10);
    close(status);
  }

  if (!pipe(fds))
  {
    alive[0] = fcntl(fds[0], F_DUPFD_CLOEXEC, 10);
    alive[1] = fcntl(fds[1], F_DUPFD, 10);
    close(fds[0]);
    close(fds[1]);
  }

  status = -1;

  if (parent >= 0 && alive[0] >= 0 && alive[1] >= 0 && (pid = fork()) >= 0)
  {
    if (!pid)
    {
      // Fork twice, so that the filter does not get a child it does not expect
      setsid();

      if ((pid = fork()) == 0)
	sandbox_cleanup(alive[0], parent, strrchr(path, '/') + 1);

      _exit(pid < 0);
    }

    while ((ret = waitpid(pid, &status, 0)) < 0 && errno == EINTR);

    if (ret != pid)
      status = -1;
  }

  if (parent >= 0)
    close(parent);
  if (alive[0] >= 0)
    close(alive[0]);

  if (status)
  {
    if (alive[1] >= 0)
      close(alive[1]);
    rmdir(path);
  }

  return (!status);
}
#endif // HAVE_LINUX_LANDLOCK_H


//
// 'sandbox_filter()' - Give up access which a filter does not need.
//
// The filters process data which can come from anybody who is allowed to
// print, partly with external programs like Ghostscript.  All of them, and
// also the drivers called by foomatic-rip, run with the same user and group
// ID as the filters of all other jobs.  This function limits what a bug in
// one of them can be used for.  Afterwards the calling process and all of its
// children can
//
// - not access the spool directory of CUPS, which contains the files of all
//   jobs, except the input files given on the command line,
// - not access the home directories,
// - not access the temporary files of other filters in TMPDIR, as it gets a
//   directory of its own there, which is removed when the filter exits,
// - only change files in the directories for temporary files, and not run
//   programs from there if "run_temp" is 0,
// - only access the devices without hardware, like /dev/null,
// - not use TCP (Landlock ABI version 4) and UDP (version 10), and
// - not trace, or send signals to (version 6), processes which are not in the
//   sandbox.
//
// Files which are already open are not affected.  What the system does not
// support is left out, as printing has to work in any case.
//
// This is for filters started by cupsd.  Without the CUPS_REQUESTROOT
// environment variable nothing is restricted.  To turn off the sandbox, put
//
//   SetEnv CUPS_FILTERS_SANDBOX off
//
// into cups-files.conf.
//

int					// O - 1 if restricted, 0 if not
sandbox_filter(int  argc,		// I - Number of command-line args
	       char *argv[],		// I - Command-line arguments
	       int  run_temp)		// I - 1 to allow running temporary files
{
#ifdef HAVE_LINUX_LANDLOCK_H
  int		i,			// Looping var
		abi,			// Landlock ABI version
		ret = 0;		// Return value
  const char	*env,			// Environment variable
		*spooldir,		// Spool directory
		*tmpdir;		// Directory for temporary files
  char		privdir[PATH_MAX];	// Directory for only this filter
  uint64_t	temp = SANDBOX_TEMP;	// Access rights for temporary files
  sandbox_t	sb;			// Sandbox
  sandbox_attr_t attr;			// What to restrict
  static const char * const devices[] =	// Devices without hardware
  {
    "/dev/null", "/dev/zero", "/dev/full", "/dev/random", "/dev/urandom"
  };
  static const char * const cupsdirs[] =// Directories of CUPS
  {
    "CUPS_DATADIR", "CUPS_SERVERBIN", "CUPS_SERVERROOT"
  };


  //
  // Is there anything to do?
  //

  if ((spooldir = getenv("CUPS_REQUESTROOT")) == NULL || !spooldir[0])
    return (0);

  if ((env = getenv("CUPS_FILTERS_SANDBOX")) != NULL &&
      (!strcasecmp(env, "off") || !strcasecmp(env, "no") ||
       !strcasecmp(env, "false")))
  {
    fputs("DEBUG: Sandbox: Turned off by CUPS_FILTERS_SANDBOX.\n", stderr);
    return (0);
  }

  if ((abi = (int)syscall(__NR_landlock_create_ruleset, NULL, 0,
			  LANDLOCK_CREATE_RULESET_VERSION)) < 1)
  {
    fputs("DEBUG: Sandbox: Landlock is not available.\n", stderr);
    return (0);
  }

  // The root directory cannot be listed in the sandbox, so then this filter was
  // called by another filter which has already set it up
  if ((i = open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC)) >= 0)
    close(i);
  else if (errno == EACCES)
    return (1);

  //
  // Restrict everything that this version of Landlock supports.  Older kernels
  // accept the full size of the structure if the unknown fields are zero...
  //

  memset(&attr, 0, sizeof(attr));

  attr.handled_access_fs = SANDBOX_ALL;
  if (abi < 2)
    attr.handled_access_fs &= ~LANDLOCK_ACCESS_FS_REFER;
  if (abi < 3)
    attr.handled_access_fs &= ~LANDLOCK_ACCESS_FS_TRUNCATE;

  if (abi >= 4)
    attr.handled_access_net = LANDLOCK_ACCESS_NET_BIND_TCP |
			      LANDLOCK_ACCESS_NET_CONNECT_TCP;
  if (abi >= 10)
    attr.handled_access_net |= LANDLOCK_ACCESS_NET_BIND_UDP |
			       LANDLOCK_ACCESS_NET_CONNECT_SEND_UDP;

  if (abi >= 6)
    attr.scoped = LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET | LANDLOCK_SCOPE_SIGNAL;

  memset(&sb, 0, sizeof(sb));
  sb.handled = attr.handled_access_fs;

  if ((sb.fd = (int)syscall(__NR_landlock_create_ruleset, &attr, sizeof(attr),
			    0)) < 0)
  {
    fprintf(stderr, "DEBUG: Sandbox: Unable to create the rule set: %s\n",
	    strerror(errno));
    return (0);
  }

  //
  // Directories with their own access rights...
  //

  if ((tmpdir = getenv("TMPDIR")) == NULL || !tmpdir[0])
    tmpdir = "/tmp";

  if (run_temp)
    temp |= LANDLOCK_ACCESS_FS_EXECUTE;

  sandbox_add_path(&sb, spooldir, 0);
  sandbox_add_path(&sb, "/home", 0);
  sandbox_add_path(&sb, "/root", 0);
  sandbox_add_path(&sb, "/dev", 0);
  sandbox_add_path(&sb, "/dev/shm", temp);
  sandbox_add_path(&sb, "/tmp", temp);
  sandbox_add_path(&sb, "/var/tmp", temp);

  // All jobs share TMPDIR, and their filters run as the same user.  So only use
  // a new directory in there, and close the rest like the spool directory.  If
  // this does not work, print with the shared directory...
  if (sandbox_private_temp(tmpdir, privdir, sizeof(privdir)))
  {
    sandbox_add_path(&sb, tmpdir, 0);
    sandbox_add_path(&sb, privdir, temp);

    // cupsd sets HOME to the same directory
    if ((env = getenv("HOME")) != NULL && !strcmp(env, tmpdir))
      setenv("HOME", privdir, 1);
    setenv("TMPDIR", privdir, 1);
  }
  else
  {
    fprintf(stderr, "DEBUG: Sandbox: Unable to set up a private directory in "
	    "%s, using it directly.\n", tmpdir);
    sandbox_add_path(&sb, tmpdir, temp);
  }

  //
  // Everything else can be read, as there is no standard for where programs,
  // libraries, fonts, ... are.  As Landlock can only allow accesses, this
  // means to allow all directories next to the ones from above...
  //

  if (!sandbox_allow_tree(&sb, "/"))
  {
    fprintf(stderr, "DEBUG: Sandbox: Unable to read the directories: %s\n",
	    strerror(errno));
    goto done;
  }

  for (i = 0; i < sb.num_paths; i ++)
    if (sb.paths[i].access)
      sandbox_allow_path(&sb, sb.paths[i].path, sb.paths[i].access);

  for (i = 0; i < (int)(sizeof(devices) / sizeof(devices[0])); i ++)
    sandbox_allow_path(&sb, devices[i], LANDLOCK_ACCESS_FS_READ_FILE |
					LANDLOCK_ACCESS_FS_WRITE_FILE);

  for (i = 0; i < (int)(sizeof(cupsdirs) / sizeof(cupsdirs[0])); i ++)
    if ((env = getenv(cupsdirs[i])) != NULL && env[0] == '/')
      sandbox_allow_path(&sb, env, SANDBOX_READ);

  //
  // Files of this job.  If the input and output are files, programs can open
  // them again with names like /dev/stdin...
  //

  if ((env = getenv("PPD")) != NULL)
    sandbox_allow_path(&sb, env, LANDLOCK_ACCESS_FS_READ_FILE);

  for (i = 6; i < argc; i ++)
    sandbox_allow_path(&sb, argv[i], LANDLOCK_ACCESS_FS_READ_FILE);

  sandbox_allow_path(&sb, "/proc/self/fd/0", LANDLOCK_ACCESS_FS_READ_FILE);
  sandbox_allow_path(&sb, "/proc/self/fd/1", LANDLOCK_ACCESS_FS_WRITE_FILE |
					     LANDLOCK_ACCESS_FS_TRUNCATE);

  //
  // Apply the restrictions...
  //

  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
      syscall(__NR_landlock_restrict_self, sb.fd, 0))
    fprintf(stderr, "DEBUG: Sandbox: Unable to restrict the filter: %s\n",
	    strerror(errno));
  else
  {
    fprintf(stderr, "DEBUG: Sandbox: Restricted with Landlock (ABI version "
	    "%d).\n", abi);
    ret = 1;
  }

 done:

  for (i = 0; i < sb.num_paths; i ++)
    free(sb.paths[i].path);

  close(sb.fd);

  return (ret);

#else
  (void)argc;
  (void)argv;
  (void)run_temp;

  return (0);
#endif // HAVE_LINUX_LANDLOCK_H
}
