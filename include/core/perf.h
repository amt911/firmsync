/* How long an operation takes and its longest pause on screen, for one line in log.txt. Pure: the caller gives the time. */
#ifndef FIRMSYNC_CORE_PERF_H
#define FIRMSYNC_CORE_PERF_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint64_t start_ms, last_ms; /* when it began; when the last frame was drawn */
    uint32_t frames, max_gap_ms;
    char step[48]; /* what is running now */
    char at[48];   /* what was running during the longest gap */
} fs_perf;

void fs_perf_begin(fs_perf *p, uint64_t now_ms, const char *step);
/* Names what runs from now on (NULL = no name; cut when long). */
void fs_perf_step(fs_perf *p, const char *step);
/* A frame was drawn. A clock that goes back counts as no gap. */
void fs_perf_frame(fs_perf *p, uint64_t now_ms);
/* "perf <what>: 400 ms, 14 requests, ..., longest gap 334 ms at <step>". The end counts as the last gap. */
void fs_perf_line(fs_perf *p, uint64_t now_ms, const char *what, uint32_t requests, uint32_t connections, uint32_t connect_ms,
                  char *out, size_t n);
/* "perf download: 3072 KiB in 2000 ms (1536 KiB/s), ...": one large body. `store_ms` is the time spent keeping it (SD, hash),
 * part of `ms`; `ticks` is how often the main thread had its turn; `rcvbuf` is the socket's receive buffer (-1 = not known). */
void fs_perf_transfer_line(uint64_t bytes, uint32_t ms, uint32_t store_ms, uint32_t ticks, int rcvbuf, char *out, size_t n);

#endif
