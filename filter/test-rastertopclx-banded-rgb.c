//
// Regression test for 1-bit banded RGB pages in rastertopclx.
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
#define TEST_BYTES	((TEST_WIDTH + 7) / 8)


int					// O - Exit status
main(void)
{
  cups_page_header2_t	header;		// Page header
  cf_filter_data_t	data;		// Filter data
  FILE			*output;	// Captured output
  int			saved_stdout;	// Original stdout
  int			status;		// Return value of StartPage()
  char			record[64];	// Captured raster row
  size_t		length;		// Length of captured row
  static const unsigned char pixels[] =	// Red, green, and blue band
  {
    0xff, 0x00, 0x0f, 0xf0, 0xaa, 0x55
  };
  static const char	expected[] =	// Inverted bands, one plane each
    "\033*b2V\x00\xff\033*b2V\xf0\x0f\033*b2W\x55\xaa";


  memset(&data, 0, sizeof(data));
  memset(&header, 0, sizeof(header));
  header.HWResolution[0]  = 300;
  header.HWResolution[1]  = 300;
  header.PageSize[0]      = 612;
  header.PageSize[1]      = 792;
  header.cupsWidth        = TEST_WIDTH;
  header.cupsHeight       = 1;
  header.cupsBitsPerColor = 1;
  header.cupsBitsPerPixel = 1;
  header.cupsNumColors    = 3;
  header.cupsColorOrder   = CUPS_ORDER_BANDED;
  header.cupsColorSpace   = CUPS_CSPACE_RGB;
  header.cupsBytesPerLine = 3 * TEST_BYTES;

  //
  // Run the filter functions with stdout going to a file...
  //

  if ((output = tmpfile()) == NULL || (saved_stdout = dup(1)) < 0)
  {
    perror("Unable to capture stdout");
    return (1);
  }

  dup2(fileno(output), 1);
  Page   = 1;
  status = StartPage(&data, NULL, &header, 1, "user", "title", 0, NULL);
  fflush(stdout);

  if (status)
  {
    if (ftruncate(fileno(output), 0))
      status = 0;
    lseek(fileno(output), 0, SEEK_SET);
    memcpy(PixelBuffer, pixels, sizeof(pixels));
    OutputLine(NULL, &header);
    fflush(stdout);
  }

  dup2(saved_stdout, 1);
  close(saved_stdout);

  if (!status)
  {
    fputs("FAIL: 1-bit banded RGB page got rejected.\n", stderr);
    return (1);
  }

  rewind(output);
  length = fread(record, 1, sizeof(record), output);
  fclose(output);

  if (length != sizeof(expected) - 1 || memcmp(record, expected, length))
  {
    fputs("FAIL: Wrong raster data for 1-bit banded RGB page.\n", stderr);
    return (1);
  }

  //
  // Other RGB pages still need chunked pixels...
  //

  header.cupsBitsPerColor = 8;
  header.cupsBitsPerPixel = 8;
  header.cupsBytesPerLine = 3 * TEST_WIDTH;

  if (StartPage(&data, NULL, &header, 1, "user", "title", 0, NULL))
  {
    fputs("FAIL: 8-bit banded RGB page got accepted.\n", stderr);
    return (1);
  }

  return (0);
}
