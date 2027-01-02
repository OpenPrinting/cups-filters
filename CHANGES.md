# CHANGES - OpenPrinting CUPS Filters v2.0.1 - 2024-08-15

## CHANGES IN V2.1b1 (TBA)

- Searchable PDF output via OCR
  - gstopdf: Searchable PDF (OCR) output for scans, via the
    `CF_FILTER_OUT_FORMAT_PDF_OCR` output format of
    `cfFilterGhostscript()` of libcupsfilters 2.3 or newer (Ghostscript
    `pdfocr8`/`pdfocr24` devices, Tesseract OCR). gstopdf does the OCR
    when the job's final type is the OCR type and its input is PDF (from
    pdftopdf). Only enabled if libcupsfilters provides the output format.
  - New MIME type `application/vnd.cups-pdf-ocr` for the output,
    conversion from `application/vnd.cups-pdf` via gstopdf (individual
    filters) and via the universal filter, so any PDF, PostScript, image,
    or Raster input can be requested as searchable PDF.
  - Settings via the job options `ocr-language`, `ocr-engine`,
    `ocr-fallback`, `ocr-resolution`, `ocr-tessdata-dir`.
  - CI test `filter/test-gstopdf-ocr.sh`, with the Tesseract language data
    installed in CI and skipped if Ghostscript cannot produce the test
    input.
  - Thanks to Ishpreet Singh
  - Pull requests #765, #839, #840

- Sandbox for the filters: On Linux each filter, including foomatic-rip,
  restricts itself and its child processes with Landlock when it gets
  started by CUPS, so that they cannot read other files in the spool
  directory or in home directories, only write temporary files, and not
  use the network or access other processes. Each filter also gets its own
  directory for its temporary files, which is removed when the filter is
  done, so that it cannot access the temporary files of other jobs there.
  What the kernel does not support is left out.
  `SetEnv CUPS_FILTERS_SANDBOX off` in `cups-files.conf` or
  `./configure --disable-sandbox` turn the sandbox off (Pull requests
  #890, #927).

- JPEG-XL input: Added the MIME type definitions and conversion rules for
  JPEG-XL images, also fixing the rule to recognize JPEG-XL files (Pull
  requests #651, #879).

- `configure`: Added `--enable-texttopdf`/`--disable-texttopdf` to select
  whether the texttopdf filter gets built (Pull request #630).

- foomatic-rip: Run Ghostscript without a shell and quote the file names
  added to the renderer command line, count PDF pages with Ghostscript in
  SAFER mode, fixed PDF printing with page-specific options (like
  "2:Tone=Dark") and the handling of the page setup sections in PostScript
  input, accept PDF 2.x files, find the filters in all CUPS filter
  directories, fall back to Ghostscript when the pdftops filter is not
  available, do not cut long home directory paths, emit the JCL even if
  the input already has PJL, replace only the `echo` command itself in the
  renderer command line and not every "echo" in it, keep NUL bytes when
  saving PostScript for re-feeding, and make `rip_die()` report its error
  so that cupsd shows it (Pull requests #649, #786, #788, #789, #803,
  #855, #857, #883, #895, #903, #910, #911, #925).

- SECURITY: rastertopclx: Fixed an infinite loop and heap buffer overflow
  of the compression buffer caused by a crafted raster file.

  (GHSA-rq44-2q5p-x3hv, CVE-2025-64524)

- SECURITY: foomatic-rip: Introduced the `foomatic-hash` tool and reject
  values of the `FoomaticRIPCommandLine`, `FoomaticRIPCommandLinePDF` and
  `FoomaticRIPOptionSetting` PPD keywords whose hashes were not allowed by
  the administrator, as these values end up in a shell command (Pull
  request #648).

  (GHSA-p9rh-jxmq-gq47)

- SECURITY: rastertoescpx: Check the column interleaving against the size
  of the band list, and use the banded output also when only the columns
  are interleaved (Pull request #859).

  (GHSA-9vp4-c3p9-hqc7)

- foomatic-rip: Extended the hash check to `FoomaticRIPPostPipe`
  (OCU-01-030), `FoomaticRIPOptionPrototype`, options defined by
  `FoomaticRIPOption` and CmdLine options declared later in the PPD, drop
  shell special characters from option values in the job, strip newlines
  from the job title, user and options, drop `%` and `\` from the job
  title and user, as PPD files insert them into format strings, check all
  characters in `is_valid_path()` and use `lstat()` there to see symlinks,
  and do not cut values at 2047 characters in `foomatic-hash` (Issue #745,
  foomatic-db issue #52, Pull requests #719, #744, #747, #751, #769, #811,
  #814, #824, #886, #899).

- rastertopclx, rastertoescpx: Keep job strings from breaking out of PJL
  and HP-GL/2, replace the format string handling of `EndJob` by a
  restricted one (OCU-01-019), use the selected page size for the
  rastertoescpx margins, reject unsupported plane counts, planar/banded
  RGB pages (except 1-bit banded RGB, which the HP DesignJet PPDs use),
  short rows, row geometry which overflows the buffers, zero or excessive
  resolutions and a negative or oversized `cupsRowFeed`, guard against
  `DotRowStep == 0`, compute buffer sizes and offsets in `size_t`, check
  the allocations, and allocate the CMYK buffer for 4 channels, fixed
  out-of-bounds reads in `CompressData()`, the conversion of grayscale and
  RGB pages in rastertoescpx if the color profile of the PPD file has only
  one channel, completely black rows getting skipped in grayscale and RGB,
  a crash in rastertopclx due to uninitialized filter data, with the job
  options now being used for the color management, the packing of 15-bit
  RGB differences and of planes with more than one bit per dot, check the
  `cfLutNew()` result and clear the dither LUTs between pages (Issues
  #705, #706, #709, #710, #711, #712, #715, #716, #718, Pull requests
  #675, #691, #701, #720, #725, #732, #733, #736, #737, #738, #740, #741,
  #800, #804, #806, #807, #808, #810, #833, #865, #866, #885, #897, #900,
  #901, #904, #907, #913, #919).

- foomatic-rip: Fixed buffer overflows and out-of-bounds accesses in the
  JCL, PPD and option parsing and in the dynamic string functions,
  use-after-free and invalid or double frees, NULL dereferences and
  unchecked allocations, remove CRLF line ends completely, check the size
  and the formatting result when growing dynamic strings, and use
  bounds-safe string writes (Issues #697, #713, #714, #875, #876, Pull
  requests #659, #675, #702, #707, #734, #735, #752, #754, #756, #758,
  #760, #766, #767, #768, #771, #772, #773, #775, #776, #777, #779, #780,
  #781, #782, #783, #784, #785, #787, #790, #791, #792, #796, #798, #799,
  #816, #818, #821, #822, #825, #826, #828, #829, #830, #831, #853, #864,
  #874, #877, #878, #891, #898, #906, #914, #917, #920, #928).

- foomatic-rip: Do the cleanup on job cancellation outside the signal
  handler and reliably stop the renderer then, wait for all child
  processes, also for the command of `FoomaticRIPPostPipe`, remove the
  temporary files when stopping with an error, and report failures of the
  renderer, the output command, `FoomaticRIPPostPipe`, the printing on raw
  queues, Ghostscript, the PDF-to-PostScript conversion, and of opening
  files, instead of finishing the job as successful (Pull requests #880,
  #881, #883, #884, #887, #888, #889, #892, #909, #923, #924).

- foomatic-hash: Fixed the return value for `--ppd-paths` without libppd.

- driverless: Escape TXT record values in the device and driver lists,
  stop at the line end when scanning the ippfind output, do not convert
  non-digit bytes to port numbers, null-terminate copied strings, close
  the stream of the ippfind output, fail if ippfind got killed by a
  signal, and check allocations (Pull requests #770, #794, #805, #809,
  #812, #813, #894, #918).

- commandtoescpx, commandtopclx: Fixed a stack buffer underflow on a line
  starting with a NUL byte (Issue #704, Pull request #739).

- pcl-common: Guard `pjl_write()` against a trailing, unescaped '%' (Pull
  request #774).

- beh backend: Cap the parsing of the attempt and delay values instead of
  overflowing a signed int, pass the cancellation of the job on to the
  actual backend, remove the temporary file also on invalid URIs, and fail
  if the job data cannot be written completely into it (Pull requests
  #795, #882, #926).

- serial, parallel backends: Do not let a low or invalid baud rate zero
  out the print size of the serial backend, do not poll the device any
  more after an error or end of file there, let the parallel backend
  report failures of sending the job data, and fixed the waiting for side
  channel requests (Pull requests #778, #893, #905, #912).

- `textonly.ppd`: Fixed the default numbers of lines and columns for
  Tabloid and Ledger, which were swapped (Pull request #902).

- CI: Added build and test workflows for 4 architectures and CUPS 2.4 and
  2.5, autopkgtests for the filter chain, CodeQL and cppcheck static
  analysis, and least-privilege permissions for the workflows (Pull
  requests #673, #674, #676, #677, #679, #696, #858).

- Build system: `mime/cupsfilters-ghostscript.convs` and
  `mime/cupsfilters-universal.convs` are now generated by `configure`
  (`.convs.in`), so that conditional entries work, which also makes the
  JPEG-XL entry in the universal conversions actually get substituted.
  Also require libcupsfilters and libppd 2.0.0, detect CUPS via pkg-config
  and take the CUPS directories from the `.pc` file, install `pcl.h` and
  `escp.h` into the ppdc directory of CUPS, fixed the Poppler check and
  the build with GCC 15 and `-std=c23`, and avoid a mkdir race in
  `install-sh` (Issues #589, #724, #860, Pull requests #618, #696, #765,
  #815, #817, #835, #836, #863).

- Documentation: Added the halftone/dithering algorithms and gamma to the
  README, clarified the Poppler grayscale warning message, documented the
  PostPipe hash requirement and the CodeQL configuration, escaped
  angle-bracket placeholders in the README, and updated outdated links
  (Pull requests #662, #676, #693, #695, #749, #837, #896).


## CHANGES IN V2.0.1 (15th August 2024)

- serial backend: Fixed bug in conversion of comments
  (Pull request #548)

- pclmtoraster: Properly set CFLAGS
  As this is a C program, set `pclmtoraster_CFLAGS`, not
  `pclmtoraster_CXXFLAGS` (Pull request #588).

- `configure`: Remove `==` bashism
  (Pull request #567)

- `configure.ac`: Remove Avahi check
  cups-filters does not use Avahi (Pull request #558)


## CHANGES IN V2.0.0 (22th September 2023)

- `universal`: Enable `application/vnd.cups-postscript` as input
  There are filters which produce this MIME type (such as `hpps` of
  HPLIP), and if someone uses such driver on a client and the server
  has an IPP Everywhere/driverless printer, the job fails (Pull
  request #534).


## CHANGES IN V2.0rc2 (20th June 2023)

- beh backend: Use `execv()` instead of `system()` - CVE-2023-24805
  With `execv()` command line arguments are passed as separate strings
  and not the full command line in a single string. This prevents
  arbitrary command execution by escaping the quoting of the arguments
  in a job with forged job title.

- beh backend: Extra checks against odd/forged input - CVE-2023-24805

  * Do not allow `/` in the scheme of the URI (= backend executable
    name), to assure that only backends inside
    `/usr/lib/cups/backend/` are used.

  * Pre-define scheme buffer to empty string, to be defined for case
    of URI being NULL.

  * URI must have `:`, to split off scheme, otherwise error.

  * Check return value of `snprintf()` to create call path for
    backend, to error out on truncation of a too long scheme or on
    complete failure due to a completely odd scheme.

- beh backend: Further improvements - CVE-2023-24805

  * Use `strncat()` instead of `strncpy()` for getting scheme from
    URI, the latter does not require setting terminating zero byte in
    case of truncation.

  * Also exclude `.` or `..` as scheme, as directories are not valid
    CUPS backends.

  * Do not use `fprintf()` in `sigterm_handler()`, to not interfere
    with a `fprintf()` which could be running in the main process when
    `sigterm_handler()` is triggered.

  * Use `static volatile int` for global variable job_canceled.

- `parallel` backend: Added missing `#include` lines


## CHANGES IN V2.0rc1 (12th April 2023)

- foomatic-rip: Fix a SIGPIPE error when calling gs (Pull request #517)
  [Ubuntu's autopkgtest for
  foo2zjs](https://autopkgtest.ubuntu.com/packages/f/foo2zjs/lunar/ppc64el)
  shows foo2zjs's testsuite failing with cups-filters 2.0beta3 on
  ppc64el. This is cause by a timing issue in foomatic-rip which is
  fixed now.

- Coverity check done by Zdenek Dohnal for the inclusion of
  cups-filters in Fedora and Red Hat. Zdenek has fixed all the issues:
  Missing `free()`, files not closed, potential string overflows,
  ... Thanks a lot! (Pull request #510).

- Dropped all C++ references and obsolete C standards (Pull requests
  #504 and #513)
  With no C++ compiler needed, there is no need for any checks or
  setting for C++ in configure.ac.

- configure.ac: Change deprecated AC_PROG_LIBTOOL for LT_INIT (Pull
  request #508)


## CHANGES IN V2.0b3 (31st January 2023)

- texttopdf: Do not include fontconfig.h in the CUPS filter wrapper

- Build system: Do not explicitly check for libpoppler-cpp
  The cups-filters package does not contain any code using
  libpoppler-cpp, therefore we let ./configure not check for it.

- COPYING, NOTICE: Simplification for autotools-generated files
  autotools-generated files can be included under the license of the
  upstream code, and FSF copyright added to upstream copyright
  list. Simplified COPYING appropriately.

- Makefile.am: Include LICENSE in distribution tarball

- Add templates for issue reports on GitHub. This makes a selection
  screen appear when clicking "New Issue" in the web UI, to selct
  whether the issue is a regular bug, a feature request, or a security
  vulnerability.


## CHANGES IN V2.0b2 (8th January 2023)

- Corrected installation path for *.h files of *.drv files.  The ppdc
  (and underlying functions) of libppd searches for include files in
  /usr/share/ppdc and not in /usr/share/cups/ppdc any more.

- configure.ac: Remove unnecessary "AVAHI_GLIB_..." definitions.

- Makefile.am: Include NOTICE in distribution tarball

- configure.ac: Added "foreign" to to AM_INIT_AUTOMAKE() call. Makes
  automake not require a file named README.

- Cleaned up .gitignore

- Tons of fixes in the source code documentation: README.md, INSTALL,
  DEVELOPING.md, CONTRIBUTING.md, COPYING, NOTICE, ... Adapted to the
  cups-filters component, added links.


## CHANGES IN V2.0b1 (18th November 2022)

- Converted nearly all filters to filter functions, only exceptions
  are `rastertoescpx`, `rastertopclx`, `commandtoescpx`,
  `commandtopclx`, and `foomatic-rip`. The latter is deeply involved
  with Foomatic PPDs and the others are legacy printer drivers. The
  filter functions are mainly in libcupsfilters, the ones which
  generate PostScript are in libppd.

- Replaced all the filters converted to filter functions by simple
  wrapper executables using `ppdFilterCUPSWrapper()` of libppd for
  backward compatibility with CUPS 2.x.

- Added new streaming mode triggered by the boolean
  "filter-streaming-mode" option. In this mode a filter (function) is
  supposed to avoid everything which prevents the job data from
  streaming, as loading the whole job (or good part of it) into a
  temporary file or into memory, interpreting PDF, pre-checking input
  file type or zero-page jobs, ... This is mainly to be used by
  Printer Applications when they do raster printing in streaming mode,
  to run with lowest resources possible. Currently `foomatic-rip`,
  `ghostscript`, and `pdftopdf` got a streaming mode. For the former
  two PostScript (not PDF) is assumed as input and no zero-page-job
  check is done, in the latter all QPDF processing (page management,
  page size adjustment, ...) is skipped and only JCL according to the
  PPD added.

- The CUPS filter `imagetops` uses the `ppdFilterImageToPS()` filter
  function of libppd now.

- `driverless`, `driverless-fax`: Added IPP Fax Out support. Now
  printer setup tools list an additional fax "driver". A fax queue is
  created by selecting this driver. Jobs have to be sent with "-o
  phone=12345" to supply the destination phone number (Pull request
  #280, #293, #296, #302, #304, #305, #306, #309, Issue #298, #308).

- `sys5ippprinter`: Removed `sys5ippprinter`, as CUPS does not support
  System V interface scripts any more. This first approach of PPD-less
  printing was also not actually made use of.

- `urftopdf`: Removed as we require CUPS 2.2.2+ now which supports
  Apple Raster by itself.

- Build system, `README.md`: Require CUPS 2.2.2+. Removed now unneeded
  `./configure` switches for use of the `urftopdf` filter for old CUPS
  versions.

- Sample PPDs: Renamed source directory from `ppd/` to `ppdfiles/`.

- Build system: Remove '-D_PPD_DEPRECATED=""' from the compiling
  command lines of the source files which use libcups. The flag is not
  supported any more for longer times already and all the PPD-related
  functions deprecated by CUPS have moved into libppd now.

- Build system: Add files in `.gitignore` that are generated by
  "autogen.sh", "configure", and "make" (Pull request #336).
