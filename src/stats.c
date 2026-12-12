// ---------------------------------------------------------------------------
// stats.c — see stats.h.
// ---------------------------------------------------------------------------
#include "stats.h"

static int s_counts[NF_ST_COUNT_];

void nf_stats_reset(void) {
    for (int i = 0; i < NF_ST_COUNT_; i++) s_counts[i] = 0;
}

void nf_stats_add(int slot, int n) {
    if (slot >= 0 && slot < NF_ST_COUNT_) s_counts[slot] += n;
}

int nf_stats_get(int slot) {
    return (slot >= 0 && slot < NF_ST_COUNT_) ? s_counts[slot] : 0;
}
