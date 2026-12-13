/*
 *   PPD generator string escaping test for CUPS.
 *
 *   Copyright 2026 by the OpenPrinting project.
 *
 * Contents:
 *
 *   main() - Test that ppdCreateFromIPP() escapes IPP string attributes.
 */

/*
 * Include necessary headers.
 */

#include "ppdgenerator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>


/*
 * Local functions...
 */

static int	check_make_model(const char *name, const char *make_model,
		                 const char *must_contain,
		                 const char *must_not_contain);
static int	check_wrong_tag_output_bin(void);
static int	check_strings_uri_dev_zero(void);
static char	*slurp_file(const char *path);


/*
 * 'main()' - Test that ppdCreateFromIPP() escapes IPP string attributes.
 */

int					/* O - Exit status */
main(void)
{
  int	failures = 0;			/* Number of failed tests */


  /*
   * Newlines, quotes, and backslashes in printer-make-and-model must not
   * break out of PPD quoted strings or inject new directives...
   */

  failures += check_make_model(
      "newline directive injection",
      "HP LaserJet\"\n*cupsFilter2: \"application/pdf application/pdf 0 foomatic-rip\"",
      "*ModelName: \"HP LaserJet\\\"",
      "\n*cupsFilter2: \"application/pdf application/pdf 0 foomatic-rip\"");

  failures += check_make_model(
      "double-quote escaping",
      "Acme \"Super\" Printer",
      "*ModelName: \"Acme \\\"Super\\\" Printer\"",
      NULL);

  failures += check_make_model(
      "backslash escaping",
      "Acme \\Backslash\\ Printer",
      "*ModelName: \"Acme \\\\Backslash\\\\ Printer\"",
      NULL);

  /*
   * Normal make-and-model values must still format as expected...
   */

  failures += check_make_model(
      "normal HP make and model",
      "HP LaserJet Pro",
      "*ModelName: \"HP LaserJet Pro\"",
      NULL);

  failures += check_wrong_tag_output_bin();
  failures += check_strings_uri_dev_zero();

  return (failures ? 1 : 0);
}


/*
 * 'check_make_model()' - Generate a PPD and check its contents.
 */

static int				/* O - 0 on success, 1 on failure */
check_make_model(const char *name,	/* I - Test name */
                 const char *make_model,/* I - printer-make-and-model value */
                 const char *must_contain,
					/* I - Required substring or NULL */
                 const char *must_not_contain)
					/* I - Forbidden substring or NULL */
{
  ipp_t	*resp;				/* IPP response */
  char	ppdpath[1024];			/* Generated PPD path */
  char	*ppdtext;			/* Generated PPD contents */
  int	ok = 1;				/* Test result */


  resp = ippNew();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL, make_model);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_MIMETYPE,
               "document-format-supported", NULL, "application/pdf");

  if (!ppdCreateFromIPP(ppdpath, sizeof(ppdpath), resp, NULL, NULL, 0, 0))
  {
    fprintf(stderr, "FAIL: %s: ppdCreateFromIPP() returned NULL\n", name);
    ippDelete(resp);
    return (1);
  }

  ppdtext = slurp_file(ppdpath);
  unlink(ppdpath);
  ippDelete(resp);

  if (!ppdtext)
  {
    fprintf(stderr, "FAIL: %s: unable to read generated PPD\n", name);
    return (1);
  }

  if (must_contain && !strstr(ppdtext, must_contain))
  {
    fprintf(stderr, "FAIL: %s: missing expected text: %s\n",
            name, must_contain);
    ok = 0;
  }

  if (must_not_contain && strstr(ppdtext, must_not_contain))
  {
    fprintf(stderr, "FAIL: %s: found forbidden text: %s\n",
            name, must_not_contain);
    ok = 0;
  }

  free(ppdtext);

  if (!ok)
    return (1);

  printf("PASS: %s\n", name);
  return (0);
}


/*
 * 'check_wrong_tag_output_bin()' - Ensure non-string output-bin-default
 *                                  does not crash ppdCreateFromIPP().
 */

static int				/* O - 0 on success, 1 on failure */
check_wrong_tag_output_bin(void)
{
  ipp_t	*resp;				/* IPP response */
  char	ppdpath[1024];			/* Generated PPD path */


  resp = ippNew();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL, "HP LaserJet Pro");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_MIMETYPE,
               "document-format-supported", NULL, "application/pdf");
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "output-bin-default", 42);

  if (!ppdCreateFromIPP(ppdpath, sizeof(ppdpath), resp, NULL, NULL, 0, 0))
  {
    fprintf(stderr, "FAIL: wrong-tag output-bin-default: ppdCreateFromIPP() returned NULL\n");
    ippDelete(resp);
    return (1);
  }

  unlink(ppdpath);
  ippDelete(resp);
  printf("PASS: wrong-tag output-bin-default handled without crash\n");
  return (0);
}


/*
 * 'check_strings_uri_dev_zero()' - Ensure printer-strings-uri=/dev/zero
 *                                  is rejected without hanging.
 */

static int				/* O - 0 on success, 1 on failure */
check_strings_uri_dev_zero(void)
{
  ipp_t	*resp;				/* IPP response */
  char	ppdpath[1024];			/* Generated PPD path */


  resp = ippNew();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL, "HP LaserJet Pro");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_MIMETYPE,
               "document-format-supported", NULL, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI,
               "printer-strings-uri", NULL, "/dev/zero");

  if (!ppdCreateFromIPP(ppdpath, sizeof(ppdpath), resp, NULL, NULL, 0, 0))
  {
    fprintf(stderr, "FAIL: printer-strings-uri=/dev/zero: ppdCreateFromIPP() returned NULL\n");
    ippDelete(resp);
    return (1);
  }

  unlink(ppdpath);
  ippDelete(resp);
  printf("PASS: printer-strings-uri=/dev/zero rejected without hanging\n");
  return (0);
}


/*
 * 'slurp_file()' - Read a whole file into a newly allocated string.
 */

static char *				/* O - File contents or NULL */
slurp_file(const char *path)		/* I - Path to file */
{
  FILE	*fp;				/* File pointer */
  long	len;				/* File length */
  char	*buf;				/* Output buffer */
  size_t nread;				/* Bytes read */


  if ((fp = fopen(path, "rb")) == NULL)
    return (NULL);

  if (fseek(fp, 0, SEEK_END) != 0 || (len = ftell(fp)) < 0 ||
      fseek(fp, 0, SEEK_SET) != 0)
  {
    fclose(fp);
    return (NULL);
  }

  if ((buf = malloc((size_t)len + 1)) == NULL)
  {
    fclose(fp);
    return (NULL);
  }

  nread = fread(buf, 1, (size_t)len, fp);
  buf[nread] = '\0';
  fclose(fp);

  return (buf);
}
