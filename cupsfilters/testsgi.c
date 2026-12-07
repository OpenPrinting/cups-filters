/*
 *   SGI image header validation test for CUPS.
 *
 *   Copyright 2026 by the OpenPrinting project.
 *
 * Contents:
 *
 *   main() - Test that sgiOpenFile() rejects malformed headers.
 */

/*
 * Include necessary headers.
 */

#include "image-sgi.h"

#include <stdio.h>


/*
 * Local functions...
 */

static int	check_accepted(const char *name, int comp, int bpp, int xsize,
		               int ysize, int zsize);
static int	check_rejected(const char *name, int comp, int bpp, int xsize,
		               int ysize, int zsize);
static FILE	*make_sgi(int comp, int bpp, int xsize, int ysize, int zsize);
static void	put_long(FILE *fp, unsigned long v);
static void	put_short(FILE *fp, unsigned short v);


/*
 * 'main()' - Test that sgiOpenFile() rejects malformed headers.
 */

int					/* O - Exit status */
main(void)
{
  int	failures = 0;			/* Number of failed tests */


 /*
  * Headers which used to crash or overflow the heap in sgiOpenFile()...
  */

  failures += check_rejected("zero zsize", 1, 1, 1, 1, 0);
  failures += check_rejected("ysize * zsize overflow", 1, 1, 1, 65535, 65535);
  failures += check_rejected("invalid bpp", 1, 0, 1, 1, 1);
  failures += check_rejected("too many channels", 1, 1, 1, 1, 5);
  failures += check_rejected("unknown compression", 9, 1, 1, 1, 1);

 /*
  * A valid header must still be accepted...
  */

  failures += check_accepted("valid 2x2x3 image", 0, 1, 2, 2, 3);

  return (failures ? 1 : 0);
}


/*
 * 'check_accepted()' - Verify that a header is accepted.
 */

static int				/* O - 0 on success, 1 on failure */
check_accepted(const char *name,	/* I - Test name */
               int        comp,		/* I - Compression */
               int        bpp,		/* I - Bytes per pixel */
               int        xsize,	/* I - Width */
               int        ysize,	/* I - Height */
               int        zsize)	/* I - Number of channels */
{
  FILE	*fp;				/* Test file */
  sgi_t	*sgip;				/* SGI image */


  if ((fp = make_sgi(comp, bpp, xsize, ysize, zsize)) == NULL)
  {
    fprintf(stderr, "FAIL: %s: unable to create test file\n", name);
    return (1);
  }

  if ((sgip = sgiOpenFile(fp, SGI_READ, 0, 0, 0, 0, 0)) == NULL)
  {
    fprintf(stderr, "FAIL: %s: valid header was rejected\n", name);
    fclose(fp);
    return (1);
  }

  sgiClose(sgip);
  printf("PASS: %s\n", name);

  return (0);
}


/*
 * 'check_rejected()' - Verify that a header is rejected.
 */

static int				/* O - 0 on success, 1 on failure */
check_rejected(const char *name,	/* I - Test name */
               int        comp,		/* I - Compression */
               int        bpp,		/* I - Bytes per pixel */
               int        xsize,	/* I - Width */
               int        ysize,	/* I - Height */
               int        zsize)	/* I - Number of channels */
{
  FILE	*fp;				/* Test file */
  sgi_t	*sgip;				/* SGI image */


  if ((fp = make_sgi(comp, bpp, xsize, ysize, zsize)) == NULL)
  {
    fprintf(stderr, "FAIL: %s: unable to create test file\n", name);
    return (1);
  }

  if ((sgip = sgiOpenFile(fp, SGI_READ, 0, 0, 0, 0, 0)) != NULL)
  {
    fprintf(stderr, "FAIL: %s: malformed header was accepted\n", name);
    sgiClose(sgip);
    return (1);
  }

  fclose(fp);
  printf("PASS: %s\n", name);

  return (0);
}


/*
 * 'make_sgi()' - Create a temporary file with an SGI header.
 */

static FILE *				/* O - Temporary file or NULL */
make_sgi(int comp,			/* I - Compression */
         int bpp,			/* I - Bytes per pixel */
         int xsize,			/* I - Width */
         int ysize,			/* I - Height */
         int zsize)			/* I - Number of channels */
{
  FILE	*fp;				/* Temporary file */


  if ((fp = tmpfile()) == NULL)
    return (NULL);

  put_short(fp, SGI_MAGIC);
  putc(comp, fp);
  putc(bpp, fp);
  put_short(fp, 3);
  put_short(fp, (unsigned short)xsize);
  put_short(fp, (unsigned short)ysize);
  put_short(fp, (unsigned short)zsize);
  put_long(fp, 0);
  put_long(fp, 255);

  while (ftell(fp) < 512)
    putc(0, fp);

  rewind(fp);

  return (fp);
}


/*
 * 'put_long()' - Write a 32-bit big-endian integer.
 */

static void
put_long(FILE          *fp,		/* I - File */
         unsigned long v)		/* I - Value */
{
  putc((int)((v >> 24) & 255), fp);
  putc((int)((v >> 16) & 255), fp);
  putc((int)((v >> 8) & 255), fp);
  putc((int)(v & 255), fp);
}


/*
 * 'put_short()' - Write a 16-bit big-endian integer.
 */

static void
put_short(FILE          *fp,		/* I - File */
          unsigned short v)		/* I - Value */
{
  putc((int)((v >> 8) & 255), fp);
  putc((int)(v & 255), fp);
}
