#include "core/perf.h"

#include <stdio.h>

static void set_name(char *out, size_t n, const char *name)
{
    snprintf(out, n, "%s", name != NULL ? name : "");
}

void fs_perf_begin(fs_perf *p, uint64_t now_ms, const char *step)
{
    p->start_ms = p->last_ms = now_ms;
    p->frames = p->max_gap_ms = 0;
    set_name(p->step, sizeof(p->step), step);
    set_name(p->at, sizeof(p->at), step);
}

void fs_perf_step(fs_perf *p, const char *step)
{
    set_name(p->step, sizeof(p->step), step);
}

static void gap_until(fs_perf *p, uint64_t now_ms)
{
    uint64_t gap = now_ms > p->last_ms ? now_ms - p->last_ms : 0;
    if (gap > p->max_gap_ms) {
        p->max_gap_ms = (uint32_t)gap;
        set_name(p->at, sizeof(p->at), p->step);
    }
    p->last_ms = now_ms;
}

void fs_perf_frame(fs_perf *p, uint64_t now_ms)
{
    gap_until(p, now_ms);
    p->frames++;
}

void fs_perf_line(fs_perf *p, uint64_t now_ms, const char *what, uint32_t requests, uint32_t connections, uint32_t connect_ms,
                  char *out, size_t n)
{
    gap_until(p, now_ms);
    unsigned long total = now_ms > p->start_ms ? (unsigned long)(now_ms - p->start_ms) : 0;
    snprintf(out, n, "perf %s: %lu ms, %lu requests, %lu connections (%lu ms connecting), %lu frames, longest gap %lu ms at %s", what, total,
             (unsigned long)requests, (unsigned long)connections, (unsigned long)connect_ms, (unsigned long)p->frames,
             (unsigned long)p->max_gap_ms, p->at);
}

void fs_perf_transfer_line(uint64_t bytes, uint32_t ms, uint32_t store_ms, uint32_t ticks, int rcvbuf, char *out, size_t n)
{
    unsigned long long rate = ms > 0 ? (unsigned long long)(bytes * 1000 / 1024 / ms) : 0;
    snprintf(out, n, "perf download: %llu KiB in %lu ms (%llu KiB/s), %lu ms storing it, %lu screen ticks, socket buffer %d",
             (unsigned long long)(bytes / 1024), (unsigned long)ms, rate, (unsigned long)store_ms, (unsigned long)ticks, rcvbuf);
}

bool fs_perf_redraw_due(uint64_t now_ms, uint64_t nav_ms, uint64_t last_ms, uint64_t drawn_ms, uint32_t cost_ms)
{
    if (now_ms - nav_ms < 300) {
        return true;
    }
    return now_ms - last_ms >= 33 && now_ms - drawn_ms >= cost_ms;
}
