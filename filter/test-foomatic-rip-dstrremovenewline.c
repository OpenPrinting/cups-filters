//
// Regression tests for the dynamic strings: dstrremovenewline(), growth and
// range checks.
//
// Licensed under Apache License v2.0. See the file "LICENSE" for more
// information.
//

#include "util.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wchar.h>

struct newline_case
{
  const char *input;
  const char *expected;
};

// Long enough to need several doublings of the initial 32 bytes at once
#define LONG_LEN 1000

static int failures = 0;


static void
check(const char *name,
      dstr_t *ds,
      const char *expected)
{
  size_t len = strlen(expected);

  if (ds->len != len || ds->alloc <= len || strcmp(ds->data, expected) != 0)
  {
    fprintf(stderr, "FAIL: %s: got len=%zu alloc=%zu (expected len=%zu)\n",
	    name, ds->len, ds->alloc, len);
    failures++;
  }
}


static void
test_remove_newline(void)
{
  static const struct newline_case cases[] =
  {
    { "", "" },
    { "\n", "" },
    { "\r", "" },
    { "\r\n", "" },
    { "abc\r\n", "abc" },
    { "abc\n", "abc" },
    { "abc\r", "abc" },
    { "a\rb", "a\rb" },
    { "a\rb\n", "a\rb" },
    { "a\r\r", "a\r" },
    { "a\r\r\n", "a\r" },
    { "abc\r\n\r\n", "abc\r\n" },
    { "abc", "abc" }
  };
  dstr_t *ds = create_dstr();

  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
  {
    size_t expected_len = strlen(cases[i].expected);

    dstrcpy(ds, cases[i].input);
    dstrremovenewline(ds);

    if (ds->len != expected_len || strcmp(ds->data, cases[i].expected) != 0)
    {
      fprintf(stderr, "FAIL: case %zu: got len=%zu (expected %zu)\n",
              i, ds->len, expected_len);
      failures++;
    }
  }

  free_dstr(ds);
}


static void
test_growth(void)
{
  char text[LONG_LEN + 1];
  char twice[2 * LONG_LEN + 1];
  dstr_t *ds;
  FILE *fp;
  int i;

  for (i = 0; i < LONG_LEN; i++)
    text[i] = 'a' + i % 26;
  text[LONG_LEN] = '\0';
  snprintf(twice, sizeof(twice), "%s%s", text, text);

  ds = create_dstr();
  dstrcpy(ds, text);
  check("dstrcpy", ds, text);
  dstrcat(ds, text);
  check("dstrcat", ds, twice);
  free_dstr(ds);

  ds = create_dstr();
  dstrncpy(ds, text, LONG_LEN);
  check("dstrncpy", ds, text);
  dstrncat(ds, text, LONG_LEN);
  check("dstrncat", ds, twice);
  free_dstr(ds);

  ds = create_dstr();
  dstrcpyf(ds, "%s", text);
  check("dstrcpyf", ds, text);
  dstrcatf(ds, "%s", text);
  check("dstrcatf", ds, twice);
  dstrcpyf(ds, "%d", 42);
  check("dstrcpyf short", ds, "42");
  free_dstr(ds);

  ds = create_dstr();
  for (i = 0; i < LONG_LEN; i++)
    dstrputc(ds, text[i]);
  check("dstrputc", ds, text);
  free_dstr(ds);

  ds = create_dstr();
  dstrcpy(ds, text);
  dstrinsert(ds, LONG_LEN, text);
  check("dstrinsert", ds, twice);
  free_dstr(ds);

  // Exactly filling the initial buffer must still leave room for the NUL
  ds = create_dstr();
  dstrncpy(ds, text, 31);
  dstrncat(ds, text + 31, 1);
  dstrncat(ds, text + 32, LONG_LEN - 32);
  check("dstrncat at the boundary", ds, text);
  free_dstr(ds);

  if ((fp = tmpfile()) == NULL)
  {
    perror("tmpfile");
    failures++;
    return;
  }
  fputs(text, fp);
  rewind(fp);
  ds = create_dstr();
  if (fgetdstr(ds, fp) != LONG_LEN)
  {
    fprintf(stderr, "FAIL: fgetdstr: wrong number of characters read\n");
    failures++;
  }
  check("fgetdstr", ds, text);
  free_dstr(ds);
  fclose(fp);
}


static void
test_insert(void)
{
  static const struct
  {
    int idx;
    const char *expected;
  } cases[] =
  {
    { 0, "XYabcdef" },
    { 3, "abcXYdef" },
    { 6, "abcdefXY" },
    { 7, "abcdefXY" },
    { 1000, "abcdefXY" },
    { -1, "XYabcdef" }
  };
  dstr_t *ds = create_dstr();

  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
  {
    char name[64];

    snprintf(name, sizeof(name), "dstrinsert at %d", cases[i].idx);
    dstrcpy(ds, "abcdef");
    dstrinsert(ds, cases[i].idx, "XY");
    check(name, ds, cases[i].expected);

    snprintf(name, sizeof(name), "dstrinsertf at %d", cases[i].idx);
    dstrcpy(ds, "abcdef");
    dstrinsertf(ds, cases[i].idx, "%c%s", 'X', "Y");
    check(name, ds, cases[i].expected);
  }

  free_dstr(ds);
}


static void
test_remove(void)
{
  static const struct
  {
    int idx;
    size_t count;
    const char *expected;
  } cases[] =
  {
    { 0, 2, "cdef" },
    { 2, 2, "abef" },
    { 4, 2, "abcd" },
    { 0, 6, "" },
    { 6, 0, "abcdef" },
    // Out of range, the string has to stay as it is
    { 5, 2, "abcdef" },
    { 7, 0, "abcdef" },
    { 2, SIZE_MAX, "abcdef" },
    { -1, 1, "abcdef" },
    { -1, 3, "abcdef" }
  };
  dstr_t *ds = create_dstr();

  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
  {
    char name[64];

    snprintf(name, sizeof(name), "dstrremove %zu at %d", cases[i].count,
	     cases[i].idx);
    dstrcpy(ds, "abcdef");
    dstrremove(ds, cases[i].idx, cases[i].count);
    check(name, ds, cases[i].expected);
  }

  free_dstr(ds);
}


//
// The following have to end in rip_die(), so each one runs in a child process.
// The alarm catches a growth loop which never ends.
//

static void
too_long(dstr_t *ds)
{
  dstrncat(ds, "x", SIZE_MAX - 1);
}


static void
bad_cpyf(dstr_t *ds)
{
  dstrcpyf(ds, "%ls", L"\u20ac");
}


static void
bad_catf(dstr_t *ds)
{
  dstrcatf(ds, "%ls", L"\u20ac");
}


static void
bad_insertf(dstr_t *ds)
{
  dstrinsertf(ds, 0, "%ls", L"\u20ac");
}


static void
check_dies(const char *name,
	   void (*func)(dstr_t *))
{
  int status;
  pid_t pid = fork();

  if (pid == 0)
  {
    dstr_t *ds = create_dstr();

    alarm(5);
    dstrcpy(ds, "abc");
    func(ds);
    _exit(0);
  }

  if (pid < 0 || waitpid(pid, &status, 0) != pid ||
      !WIFEXITED(status) || WEXITSTATUS(status) != 1)
  {
    fprintf(stderr, "FAIL: %s: did not end in rip_die()\n", name);
    failures++;
  }
}


int
main(void)
{
  // No setlocale() call, in the "C" locale "%ls" cannot convert U+20AC and
  // makes vsnprintf() return -1

  test_remove_newline();
  test_growth();
  test_insert();
  test_remove();
  check_dies("dstrncat with a too long length", too_long);
  check_dies("dstrcpyf with a failing conversion", bad_cpyf);
  check_dies("dstrcatf with a failing conversion", bad_catf);
  check_dies("dstrinsertf with a failing conversion", bad_insertf);

  if (failures)
    return (1);

  printf("PASS: dynamic strings handle line endings, growth and ranges\n");
  return (0);
}
