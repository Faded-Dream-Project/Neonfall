// Standalone world dump for the test rig: prints buildings in a world-x range
// plus district boundaries, so generation bugs are directly observable.
#include "world.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    u64 seed = argc > 1 ? strtoull(argv[1], 0, 10) : 777;
    f32 x0 = argc > 2 ? strtof(argv[2], 0) : 28000;
    f32 x1 = argc > 3 ? strtof(argv[3], 0) : 32000;

    World w;
    world_generate(&w, seed);
    printf("districts:\n");
    for (int i = 0; i < w.districtCount; i++) {
        District *d = &w.districts[i];
        printf("  [%2d] %-14s corp=%d x=[%7.0f,%7.0f]\n", i, d->name, d->corpIndex, d->x0, d->x1);
    }
    printf("buildings in [%.0f, %.0f]: total=%d\n", x0, x1, w.buildingCount);
    int shown = 0, prevEnd = -1;
    for (int i = 0; i < w.buildingCount; i++) {
        Building *b = &w.buildings[i];
        if (b->x >= x0 && b->x <= x1) {
            printf("  [%3d] x=%8.0f w=%5.0f h=%6.0f%s district=%d\n",
                   i, b->x, b->w, b->h, b->isMega ? " MEGA" : "", b->district);
            if (++shown > 40) { printf("  ...\n"); break; }
        }
    }
    printf("shown=%d\n", shown);
    // gap check over the range
    for (int i = 1; i < w.buildingCount; i++) {
        f32 gap = w.buildings[i].x - (w.buildings[i-1].x + w.buildings[i-1].w);
        if (gap > 200 && w.buildings[i].x > x0 - 3000 && w.buildings[i].x < x1 + 3000)
            printf("  gap %.0f at x=%.0f (between idx %d and %d)\n", gap, w.buildings[i].x, i-1, i);
    }
    world_free(&w);
    return 0;
}
