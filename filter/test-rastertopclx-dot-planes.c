//
// Regression test for rastertopclx dithered bit plane packing.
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

  return (0);
}
