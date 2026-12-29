/* One worker thread for work that only waits or computes (network requests, large hashes), so the main thread keeps drawing and
 * reading input. A job never touches fs_app, the screen or a file it would change: only what its `arg` points to. */
#ifndef FIRMSYNC_WORK_H
#define FIRMSYNC_WORK_H

#include <stdbool.h>

typedef void (*fs_work_fn)(void *arg);

/* Runs `job(arg)` on the worker and returns when it has ended. Meanwhile `tick(tick_ctx)` runs here about 60 times a second
 * (NULL = just wait). The job runs right here, without ticks, when there is no thread, when a job is already running, or when
 * the caller is the worker itself. */
void fs_work_run(fs_work_fn job, void *arg, fs_work_fn tick, void *tick_ctx);
bool fs_work_on_worker(void); /* is this code running on the worker? The functions that write refuse to */
/* From a job: until it ends it goes before the main thread, for work that mostly waits (a download) and loses speed each time a frame
 * is drawn first. Never for work that only computes: the screen would stop. Does nothing outside the worker. */
void fs_work_ahead(void);
void fs_work_exit(void);      /* ends the thread and waits for it */

#endif
