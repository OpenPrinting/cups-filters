//
// Regression test for the dithered output of rastertopclx.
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
#define TEST_POISON	0xaa


//
// 'capture_output_line()' - Run OutputLine() with stdout on a pipe.
//

static int				// O - Bytes captured or -1
capture_output_line(
    cups_page_header2_t *header,		// I - Page header
    unsigned char       *output,	// O - Captured output
    size_t              output_size)	// I - Size of output buffer
{
  int		pipefds[2];		// Capture pipe
  int		saved_stdout;		// Original stdout
  ssize_t	bytes_read;		// Bytes read from the pipe
  size_t	total = 0;		// Bytes captured so far


  if (pipe(pipefds) != 0)
  {
    perror("pipe");
    return (-1);
  }

  saved_stdout = dup(STDOUT_FILENO);
  if (saved_stdout < 0)
  {
    perror("dup");
    close(pipefds[0]);
    close(pipefds[1]);
    return (-1);
  }

  fflush(stdout);

  if (dup2(pipefds[1], STDOUT_FILENO) < 0)
  {
    perror("dup2");
    close(saved_stdout);
    close(pipefds[0]);
    close(pipefds[1]);
    return (-1);
  }

  close(pipefds[1]);

  OutputLine(NULL, header);

  fflush(stdout);

  if (dup2(saved_stdout, STDOUT_FILENO) < 0)
  {
    perror("dup2 restore");
    close(saved_stdout);
    close(pipefds[0]);
    return (-1);
  }

  close(saved_stdout);

  while ((bytes_read = read(pipefds[0], output + total,
                            output_size - total)) > 0)
  {
    total += (size_t)bytes_read;
    if (total >= output_size)
      break;
  }

  close(pipefds[0]);

  return ((int)total);
}


//
// 'find_plane()' - Locate the payload of the Nth "ESC * b <len> <end>" record.
//

static const unsigned char *		// O - Payload or NULL
find_plane(const unsigned char *output,	// I - Captured output
           int                 output_len,
					// I - Length of captured output
           int                 plane,	// I - Record to return
           int                 *length,	// O - Payload length
           char                *pend)	// O - End character
{
  int	i = 0,				// Offset into output
	n = 0,				// Current record
	len;				// Length from the record header


  while ((i + 3) < output_len)
  {
    if (output[i] != 0x1b || output[i + 1] != '*' || output[i + 2] != 'b')
      return (NULL);

    i += 3;

    for (len = 0; i < output_len && output[i] >= '0' && output[i] <= '9'; i ++)
      len = len * 10 + (output[i] - '0');

    if (i >= output_len)
      return (NULL);

    if (n == plane)
    {
      *length = len;
      *pend   = (char)output[i];
      return (output + i + 1);
    }

    i += 1 + len;
    n ++;
  }

  return (NULL);
}


//
// 'expect_plane()' - Check one raster plane against the expected packing.
//

static int				// O - 1 on success, 0 on failure
expect_plane(const char          *label,// I - Test label
             const unsigned char *output,
					// I - Captured output
             int                 output_len,
					// I - Length of captured output
             int                 plane,	// I - Record to check
             char                expected_pend,
					// I - Expected end character
             const unsigned char *expected)
					// I - Expected payload
{
  const unsigned char	*payload;	// Payload from the output
  int			length;		// Payload length
  char			pend;		// End character
  int			i;		// Looping var


  payload = find_plane(output, output_len, plane, &length, &pend);

  if (!payload)
  {
    fprintf(stderr, "%s: no raster plane %d in the output.\n", label, plane);
    return (0);
  }

  if (length != TEST_BYTES || pend != expected_pend)
  {
    fprintf(stderr, "%s: expected %d bytes ending in '%c', got %d ending in "
                    "'%c'.\n", label, TEST_BYTES, expected_pend, length, pend);
    return (0);
  }

  if ((payload + length) > (output + output_len))
  {
    fprintf(stderr, "%s: raster plane %d is truncated.\n", label, plane);
    return (0);
  }

  if (memcmp(payload, expected, (size_t)length))
  {
    fprintf(stderr, "%s: expected", label);
    for (i = 0; i < length; i ++)
      fprintf(stderr, " %02x", expected[i]);
    fputs(", got", stderr);
    for (i = 0; i < length; i ++)
      fprintf(stderr, " %02x", payload[i]);
    fputc('\n', stderr);
    return (0);
  }

  return (1);
}


//
// 'read_row()' - Read a dithered page with a single row of one value.
//

static int				// O - Return value of ReadLine() or -1
read_row(ppd_file_t    *ppd,		// I - PPD file
         cups_cspace_t cspace,		// I - Color space
         int           num_colors,	// I - Number of colors
         unsigned char value)		// I - Value of all bytes
{
  cf_filter_data_t	data;		// Filter data
  cups_page_header2_t	header;		// Page header
  cups_raster_t		*ras;		// Raster stream
  FILE			*fp;		// Raster file
  unsigned char		row[TEST_WIDTH * 3];
					// Pixels
  int			fd,		// /dev/null
			saved_stdout,	// Original stdout
			ret = -1;	// Return value


  if ((fp = tmpfile()) == NULL)
  {
    perror("Unable to create temporary file");
    return (-1);
  }

  memset(&data, 0, sizeof(data));
  memset(&header, 0, sizeof(header));
  header.HWResolution[0]  = 300;
  header.HWResolution[1]  = 300;
  header.PageSize[0]      = 612;
  header.PageSize[1]      = 792;
  header.cupsWidth        = TEST_WIDTH;
  header.cupsHeight       = 1;
  header.cupsBitsPerColor = 8;
  header.cupsBitsPerPixel = 8 * num_colors;
  header.cupsNumColors    = num_colors;
  header.cupsBytesPerLine = TEST_WIDTH * num_colors;
  header.cupsColorSpace   = cspace;
  memset(row, value, sizeof(row));

  ras = cupsRasterOpen(fileno(fp), CUPS_RASTER_WRITE);
  cupsRasterWriteHeader2(ras, &header);
  cupsRasterWritePixels(ras, row, header.cupsBytesPerLine);
  cupsRasterClose(ras);

  lseek(fileno(fp), 0, SEEK_SET);
  ras = cupsRasterOpen(fileno(fp), CUPS_RASTER_READ);

  //
  // Do not mix the printer commands with the test output...
  //

  fflush(stdout);
  saved_stdout = dup(1);
  fd = open("/dev/null", O_WRONLY);
  dup2(fd, 1);
  close(fd);

  Page = 1;

  if (cupsRasterReadHeader2(ras, &header) &&
      StartPage(&data, ppd, &header, 1, "user", "title", 0, NULL))
  {
    if (OutputMode == OUTPUT_DITHERED)
      ret = ReadLine(ras, &header);
    EndPage(ppd, &header);
  }

  fflush(stdout);
  dup2(saved_stdout, 1);
  close(saved_stdout);

  cupsRasterClose(ras);
  fclose(fp);

  return (ret);
}


//
// 'check_blank_rows()' - Check that only white rows are treated as blank.
//

static int				// O - 1 on success, 0 on failure
check_blank_rows(void)
{
  int			i,		// Looping var
			black,		// Return value for a black row
			white,		// Return value for a white row
			success = 1;	// Return value
  FILE			*fp;		// PPD file
  ppd_file_t		*ppd;		// PPD without PCL_RASTER_RGB24, otherwise
					// RGB is not dithered
  static const struct
  {
    const char		*name;		// Name of color space
    cups_cspace_t	cspace;		// Color space
    int			num_colors;	// Number of colors
    unsigned char	black;		// Value of black, white is the inverse
  } tests[] =
  {
    { "W",        CUPS_CSPACE_W,        1, 0x00 },
    { "K",        CUPS_CSPACE_K,        1, 0xff },
    { "RGB",      CUPS_CSPACE_RGB,      3, 0x00 },
    { "sRGB",     CUPS_CSPACE_SRGB,     3, 0x00 },
    { "AdobeRGB", CUPS_CSPACE_ADOBERGB, 3, 0x00 }
  };


  if ((fp = tmpfile()) == NULL)
  {
    perror("Unable to create temporary file");
    return (0);
  }

  fputs("*PPD-Adobe: \"4.3\"\n"
        "*FormatVersion: \"4.3\"\n"
        "*FileVersion: \"1.0\"\n"
        "*LanguageVersion: English\n"
        "*LanguageEncoding: ISOLatin1\n"
        "*PCFileName: \"TEST.PPD\"\n"
        "*Manufacturer: \"Test\"\n"
        "*Product: \"(Test)\"\n"
        "*ModelName: \"Test\"\n"
        "*ShortNickName: \"Test\"\n"
        "*NickName: \"Test\"\n"
        "*PSVersion: \"(3010.000) 0\"\n"
        "*cupsModelNumber: 0\n", fp);
  rewind(fp);
  ppd = ppdOpen(fp);
  fclose(fp);

  if (!ppd)
  {
    fputs("Unable to load the test PPD.\n", stderr);
    return (0);
  }

  for (i = 0; i < (int)(sizeof(tests) / sizeof(tests[0])); i ++)
  {
    black = read_row(ppd, tests[i].cspace, tests[i].num_colors,
                     tests[i].black);
    white = read_row(ppd, tests[i].cspace, tests[i].num_colors,
                     tests[i].black ^ 0xff);

    if (black != 1 || white != 0)
    {
      fprintf(stderr, "blank rows in %s: expected 1 for black and 0 for "
                      "white, got %d and %d.\n", tests[i].name, black, white);
      success = 0;
    }
  }

  ppdClose(ppd);

  return (success);
}


//
// 'check_job_options()' - Run the whole filter on an 8-bit grayscale page and
//                         check that the job options reach the library.
//

static int				// O - 1 on success, 0 on failure
check_job_options(void)
{
  char			filename[] = "/tmp/test-rastertopclx-XXXXXX",
					// Raster file
			messages[65536];// Log messages of the filter
  char			*argv[] = { "rastertopclx", "1", "user", "title", "1",
				    "cm-calibration", filename, NULL };
					// Command line of the filter
  cups_page_header2_t	header;		// Page header
  cups_raster_t		*ras;		// Raster stream
  unsigned char		row[TEST_WIDTH];// Pixels
  FILE			*log;		// Captured stderr
  int			fd,		// Raster file, /dev/null
			saved_stdout,	// Original stdout
			saved_stderr,	// Original stderr
			status;		// Exit status of the filter
  size_t		length;		// Length of the log messages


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
  header.cupsColorSpace   = CUPS_CSPACE_W;
  memset(row, 0x80, sizeof(row));

  if ((fd = mkstemp(filename)) < 0 || (log = tmpfile()) == NULL)
  {
    perror("Unable to create temporary files");
    return (0);
  }

  ras = cupsRasterOpen(fd, CUPS_RASTER_WRITE);
  cupsRasterWriteHeader2(ras, &header);
  cupsRasterWritePixels(ras, row, sizeof(row));
  cupsRasterClose(ras);
  close(fd);

  unsetenv("PPD");
  fflush(stdout);
  saved_stdout = dup(1);
  saved_stderr = dup(2);
  fd = open("/dev/null", O_WRONLY);
  dup2(fd, 1);
  dup2(fileno(log), 2);
  close(fd);

  status = rastertopclx_filter_main(7, argv);

  fflush(stdout);
  dup2(saved_stdout, 1);
  dup2(saved_stderr, 2);
  close(saved_stdout);
  close(saved_stderr);
  unlink(filename);

  rewind(log);
  length = fread(messages, 1, sizeof(messages) - 1, log);
  messages[length] = '\0';
  fclose(log);

  if (status || !strstr(messages, "Calibration Mode/Enabled"))
  {
    fprintf(stderr, "job options: exit status %d, cm-calibration not used.\n",
            status);
    return (0);
  }

  return (1);
}


int					// O - Exit status
main(void)
{
  cups_page_header2_t	header;		// Page header
  unsigned char		expected[2][TEST_BYTES];
					// Expected packing of both bit planes
  unsigned char		output[256];	// Captured output
  int			output_len;	// Length of captured output
  int			i;		// Looping var


  //
  // A two-bit color plane is sent as two bit planes, each one row of
  // TEST_BYTES bytes, and StartPage() reserves a slice of DotBuffers[] for
  // each of them.
  //

  memset(&header, 0, sizeof(header));
  header.cupsWidth       = TEST_WIDTH;
  header.cupsCompression = 0;

  OutputMode        = OUTPUT_DITHERED;
  PrinterPlanes     = 1;
  DotBits[0]        = 2;
  DotBufferSizes[0] = (size_t)TEST_BYTES * 2;
  DotBufferSize     = DotBufferSizes[0];
  OutputFeed        = 0;
  SeedInvalid       = 1;

  DotBuffers[0]    = malloc(DotBufferSize);
  OutputBuffers[0] = malloc(TEST_WIDTH);

  if (!DotBuffers[0] || !OutputBuffers[0])
  {
    fputs("Unable to allocate the test buffers.\n", stderr);
    return (1);
  }

  //
  // StartPage() uses malloc(), so poison the dot buffer: a bit plane that is
  // never packed reaches the printer as whatever the heap held.
  //

  memset(DotBuffers[0], TEST_POISON, DotBufferSize);

  //
  // Four dot levels, so that both bit planes carry data and the two differ.
  //

  for (i = 0; i < TEST_WIDTH; i ++)
    OutputBuffers[0][i] = (unsigned char)(i % 4);

  cfPackHorizontalBit(OutputBuffers[0], expected[0], TEST_WIDTH, 0, 1);
  cfPackHorizontalBit(OutputBuffers[0], expected[1], TEST_WIDTH, 0, 2);

  output_len = capture_output_line(&header, output, sizeof(output));
  if (output_len < 0)
    return (1);

  if (!expect_plane("first bit plane", output, output_len, 0, 'V', expected[0]))
    return (1);

  if (!expect_plane("second bit plane", output, output_len, 1, 'W',
                    expected[1]))
    return (1);

  free(DotBuffers[0]);
  free(OutputBuffers[0]);

  if (!check_blank_rows())
    return (1);

  //
  // This has to be last, as the filter restricts its own access...
  //

  if (!check_job_options())
    return (1);

  return (0);
}
