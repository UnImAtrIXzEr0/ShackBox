/* SET > SD Card's words and numbers (sd_text.c): sizes, rates, which
 * files are Open705's and which of them the page may write. No card
 * access here, so the host tests run it (tests/test_sd_text.c). */
#ifndef SD_TEXT_H
#define SD_TEXT_H

#include <stdint.h>

/* @kb kilobytes (1024 bytes) as "512 KB", "12.3 MB", "29.72 GB" (cut, not
 * rounded) */
void sd_text_kb(char *t, int size, uint32_t kb);
/* a file's @bytes: "812 B", else in KB and up, a part KB counted whole */
void sd_text_bytes(char *t, int size, uint32_t bytes);
/* @kb moved in @ms: "850 KB/s", "1.25 MB/s" */
void sd_text_rate(char *t, int size, uint32_t kb, uint32_t ms);
/* @clusters of @bytes each (512..65536, a power of two) in KB, without
 * 64-bit sums (a 2 TB volume is 2^31 KB) */
uint32_t sd_text_kb_of(uint32_t clusters, uint32_t bytes);
/* @part of @whole in % (0..100), @whole 0: 0 */
int sd_text_percent(uint32_t part, uint32_t whole);

/* Open705's files in \IC-705, in the order the page lists them; those
 * moved into \SHACKBOX\CONFIG (sd_paths.h) are looked for where
 * sdp_file_dir says: sd_files_moved[i] is their enum sdp_file, -1 the rest */
#define SD_FILES 12
extern const char *const sd_files[SD_FILES];
extern const signed char sd_files_moved[SD_FILES];
/* 1 if the page may write @name (8.3, any case): only its own copy of
 * the settings. Nothing else on the card is written, deleted or
 * formatted from it; the speed test writes free clusters, never a file. */
int sd_text_writable(const char *name);

#endif
