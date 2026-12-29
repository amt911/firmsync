#include "work.h"

#include <3ds.h>

#include "log.h"

#define WORK_STACK (64 * 1024) /* a TLS handshake runs on it (the main thread has 32 KiB by default) */
#define FRAME_NS 16600000LL
#define MIN_WAIT_NS 2000000LL /* the worker's share when a tick takes longer than a frame: unless it is ahead (fs_work_ahead), it only runs while the main thread sleeps */

static struct {
    Thread thread;
    bool failed;  /* threadCreate said no: not tried again */
    bool running; /* a job is on the worker */
    volatile bool quit;
    volatile bool ended; /* the job has ended: this decides, `done` only wakes the main thread */
    LightEvent start, done;
    fs_work_fn job;
    void *arg;
    s32 prio; /* the worker's usual one, just below the main thread's */
    bool ahead; /* the job asked for fs_work_ahead */
} w;

static void worker(void *unused)
{
    (void)unused;
    for (;;) {
        LightEvent_Wait(&w.start);
        if (w.quit) {
            return;
        }
        w.job(w.arg);
        if (w.ahead) {
            svcSetThreadPriority(CUR_THREAD_HANDLE, w.prio);
            w.ahead = false;
        }
        w.ended = true;
        LightEvent_Signal(&w.done);
    }
}

static bool ensure_thread(void)
{
    if (w.thread != NULL || w.failed) {
        return w.thread != NULL;
    }
    LightEvent_Init(&w.start, RESET_ONESHOT);
    LightEvent_Init(&w.done, RESET_ONESHOT);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    w.prio = prio + 1;
    w.thread = threadCreate(worker, NULL, WORK_STACK, w.prio, -2, false); /* a lower priority: drawing goes first, except after fs_work_ahead */
    if (w.thread == NULL) {
        w.failed = true;
        fs_log("WARNING no worker thread: the screen will stop while waiting");
    }
    return w.thread != NULL;
}

bool fs_work_on_worker(void)
{
    return w.thread != NULL && threadGetCurrent() == w.thread;
}

void fs_work_ahead(void)
{
    if (fs_work_on_worker() && !w.ahead) {
        w.ahead = R_SUCCEEDED(svcSetThreadPriority(CUR_THREAD_HANDLE, w.prio - 2)); /* refused: only slower */
    }
}

static s64 ticks_to_ns(u64 ticks)
{
    return (s64)((double)ticks * 1000000.0 / CPU_TICKS_PER_MSEC);
}

void fs_work_run(fs_work_fn job, void *arg, fs_work_fn tick, void *tick_ctx)
{
    if (fs_work_on_worker() || w.running || !ensure_thread()) {
        job(arg);
        return;
    }
    w.job = job;
    w.arg = arg;
    w.running = true;
    w.ended = false;
    u64 last = svcGetSystemTick();
    LightEvent_Signal(&w.start);
    while (!w.ended) {
        if (tick == NULL) {
            LightEvent_Wait(&w.done);
            continue;
        }
        /* Its result is not used: Azahar says "timed out" for a wait that was signaled, and a signal can be the last job's. */
        s64 left = FRAME_NS - ticks_to_ns(svcGetSystemTick() - last);
        LightEvent_WaitTimeout(&w.done, left > MIN_WAIT_NS ? left : MIN_WAIT_NS);
        if (!w.ended && ticks_to_ns(svcGetSystemTick() - last) >= FRAME_NS - MIN_WAIT_NS) {
            last = svcGetSystemTick();
            tick(tick_ctx);
        }
    }
    w.running = false;
}

void fs_work_exit(void)
{
    if (w.thread == NULL) {
        return;
    }
    w.quit = true;
    LightEvent_Signal(&w.start);
    threadJoin(w.thread, U64_MAX);
    threadFree(w.thread);
    w.thread = NULL;
    w.failed = true; /* a job asked for after this runs in place */
}
