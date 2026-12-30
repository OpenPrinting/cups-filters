//
// Regression test for dstrremovenewline().
//
// Licensed under Apache License v2.0. See the file "LICENSE" for more
// information.
//

#include "util.h"
#include <stdio.h>
#include <string.h>

struct newline_case
{
  const char *input;
  const char *expected;
};

int
main(void)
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
  int failures = 0;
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

  if (failures)
    return (1);

  printf("PASS: dstrremovenewline handles LF, CR, and CRLF endings\n");
  return (0);
}
