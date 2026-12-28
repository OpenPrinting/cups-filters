//
// Regression test for fully black rows in rastertopclx.
//
// Licensed under Apache License v2.0. See the file "LICENSE" for more
// information.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define main rastertopclx_filter_main
#include "rastertopclx.c"
#undef main

#define TEST_WIDTH	16

//
// 'read_row()' - Read a page with a single row of one value.
//

static int				// O - Return value of ReadLine()
read_row(cups_page_header2_t *header,	// I - Page header
         unsigned char       value)	// I - Value of all pixels
{
  cf_filter_data_t	data;		// Filter data
  cups_raster_t		*ras;		// Raster stream
  FILE			*fp;		// Raster file
  int			saved_stdout;	// Original stdout
  unsigned char		row[TEST_WIDTH];// Pixels
  int			ret = -1;	// Return value


  if ((fp = tmpfile()) == NULL)
    return (-1);

  memset(row, value, sizeof(row));
  ras = cupsRasterOpen(fileno(fp), CUPS_RASTER_WRITE);
  cupsRasterWriteHeader2(ras, header);
  cupsRasterWritePixels(ras, row, sizeof(row));
  cupsRasterClose(ras);

  lseek(fileno(fp), 0, SEEK_SET);
  ras = cupsRasterOpen(fileno(fp), CUPS_RASTER_READ);

  //
  // Do not mix the printer commands with the test output...
  //

  memset(&data, 0, sizeof(data));
  fflush(stdout);
  saved_stdout = dup(1);
  if (freopen("/dev/null", "w", stdout) &&
      cupsRasterReadHeader2(ras, header) &&
      StartPage(&data, NULL, header, 1, "user", "title", 0, NULL))
  {
    ret = ReadLine(ras, header);
    EndPage(NULL, header);
  }
  fflush(stdout);
  dup2(saved_stdout, 1);
  close(saved_stdout);

  cupsRasterClose(ras);
  fclose(fp);

  return (ret);
}


int					// O - Exit status
main(void)
{
  cups_page_header2_t	header;		// Page header
  int			i, ret;		// Looping var, return value
  int			status = 0;	// Exit status
  static const struct
  {
    const char		*name;		// Test name
    cups_cspace_t	cspace;		// Color space
    unsigned char	value;		// Pixel value
    int			expected;	// 0 = blank, 1 = has something to print
  } tests[] =
  {
    { "black row in W", CUPS_CSPACE_W, 0x00, 1 },
    { "white row in W", CUPS_CSPACE_W, 0xff, 0 },
    { "black row in K", CUPS_CSPACE_K, 0xff, 1 },
    { "white row in K", CUPS_CSPACE_K, 0x00, 0 }
  };


  Page = 1;

  for (i = 0; i < (int)(sizeof(tests) / sizeof(tests[0])); i ++)
  {
    memset(&header, 0, sizeof(header));
    header.HWResolution[0]  = 300;
    header.HWResolution[1]  = 300;
    header.PageSize[0]      = 612;
    header.PageSize[1]      = 792;
    header.cupsWidth        = TEST_WIDTH;
    header.cupsHeight       = 1;
    header.cupsBitsPerColor = 8;
    header.cupsBitsPerPixel = 8;
    header.cupsNumColors    = 1;
    header.cupsBytesPerLine = TEST_WIDTH;
    header.cupsColorSpace   = tests[i].cspace;

    if ((ret = read_row(&header, tests[i].value)) != tests[i].expected)
    {
      fprintf(stderr, "FAIL: %s: expected %d, got %d.\n", tests[i].name,
              tests[i].expected, ret);
      status = 1;
    }
  }

  return (status);
}
