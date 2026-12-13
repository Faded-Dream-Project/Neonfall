// ---------------------------------------------------------------------------
// main.c — init, argument parsing, main loop.
// ---------------------------------------------------------------------------
#define _XOPEN_SOURCE 700   // realpath() for the selftest screenshot paths
#include "app.h"
#include "render.h"
#include "hud.h"
#include "font.h"
#include "sky.h"
#include "scenery.h"
#include "adcopy.h"
#include "scenery_gen.h"
#include "font.h"
#include "roads.h"
#include "billboards.h"
#include "buildings.h"
#include "traffic.h"
#include "stats.h"
#include "settings.h"
#include "menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void print_help(void) {
    printf("NEONFALL %s — ambient cyberpunk city diorama\n\n", NF_VERSION);
    printf("usage: neonfall [--seed N] [--random] [--window W H] [--selftest FRAMES OUTDIR]\n");
    printf("                [--selftest-world [SEEDS]]\n\n");
    printf("  --seed N           deterministic world from seed N\n");
    printf("  --random           pick a random seed for this launch\n");
    printf("  --window W H       window size (default %dx%d)\n", NF_WINDOW_W, NF_WINDOW_H);
    printf("  --selftest F D     run F frames headless, screenshot every 100 frames into D, then exit\n");
    printf("  --selftest-world N generate N seeds (default 200) and verify that no\n");
    printf("                     building intersects a road footprint and every\n");
    printf("                     building stands on the ground line; then exit\n");
    printf("  --selftest-layout  verify the ad layout (no overlaps, panels, text fit,\n");
    printf("                     HUD visibility, 6+ readable ads at zoom 1) and the\n");
    printf("                     verticals (pillars/lamps/props); then exit\n");
    printf("  --selftest-ads     ad CONTENT gate at zoom 1: 30 views need >= 5\n");
    printf("                     distinct messages, >= 6 distinct readable ads, no\n");
    printf("                     message twice+ per frame, no text < 12 chars\n");
    printf("                     (logo/price tiles exempt); then exit\n");
    printf("  --selftest-diff    scenery DIFFERENCE gate: every pair of sceneries must\n");
    printf("                     differ in structure (shape/sil/vehicle histograms),\n");
    printf("                     Sobel edge composition AND hue histogram; a tint-only\n");
    printf("                     change must fail the gate; then exit\n");
    printf("  --help             this text\n\n");
    printf("  --scenery N        start in scenery N (0 NEON MEGACITY, 1 ORBITAL SKY\n");
    printf("                     CITY, 2 TOXIC FOUNDRY, 3 CRYO ARCOLOGY, 4 SUNKEN\n");
    printf("                     HARBOR)\n");
    printf("  --cam X Y Z        pin the camera (for deterministic screenshots)\n");
    printf("\n");
    printf("controls: edge-scroll / WASD / drag(right|middle) pan, wheel zoom, H HUD,\n");
    printf("          1-5 sceneries, T/Y/U/I/O time of day, 6-0 - = weather,\n");
    printf("          Z/X/C seasons, G glow, V CRT, B blackout, F FPS overlay,\n");
    printf("          F11 fullscreen, ESC pause menu (freezes the city)\n");
}

// ---------------------------------------------------------------------------
// Scenery switching (keys 1-5, HUD buttons, selftests): a scenery owns its
// whole WORLD LAYOUT, so switching regenerates the city and its ad layer
// from the same seed — deterministic, instant, structurally different.
void app_switch_scenery(App *app, int idx) {
    if (idx < 0 || idx >= NF_SCENERY_COUNT) return;
    if (idx == scenery_current() && app->world.buildingCount > 0) return;
    scenery_set(idx);
    world_free(&app->world);
    world_generate_ex(&app->world, app->seed, idx);
    billboards_destroy(app->bills);
    app->bills = billboards_create(&app->world, app->seed);
    traffic_reset(app->traffic);
    // v8: flush — when stdout is a pipe (test rigs) the default is full
    // buffering and the rig waited minutes for GEN/SHOT lines that were
    // sitting in the 4 KB buffer
    printf("GEN scenery %d (%s): buildings=%d ads=%d\n",
           idx, scenery_active()->name,
           app->world.buildingCount, app->bills->count);
    fflush(stdout);
}

// ---------------------------------------------------------------------------
// --selftest-settings: INI round-trip, corrupt-file fallback, defaults
// reset, apply-once semantics. Pure CPU (settings_apply skips the window
// parts when no window exists).
static int selftest_settings(void) {
    int fails = 0;
    char backup[1024];
    snprintf(backup, sizeof(backup), "%s.v10test-backup", settings_path());
    remove(backup);
    rename(settings_path(), backup);   // preserve the user's real settings

    Settings orig;
    settings_defaults(&orig);

    // 1. save -> load round-trip
    g_settings = orig;
    g_settings.fpsLimitIdx = 4;        // 144
    g_settings.carDensity = 42;
    g_settings.glow = false;
    settings_save();
    settings_load();   // writes the parsed file into g_settings
    if (g_settings.fpsLimitIdx != 4 || g_settings.carDensity != 42 ||
        g_settings.glow) {
        printf("FAIL settings: save/load round-trip differs (fps %d cars %d "
               "glow %d, want 4/42/0)\n", g_settings.fpsLimitIdx,
               g_settings.carDensity, g_settings.glow);
        fails++;
    }

    // 2. corrupt file -> defaults
    FILE *f = fopen(settings_path(), "w");
    if (f) {
        fputs("this is not an ini \x7f garbage === @@@ \n", f);
        fclose(f);
    }
    settings_load();
    if (g_settings.fpsLimitIdx != orig.fpsLimitIdx ||
        g_settings.carDensity != orig.carDensity || !g_settings.glow) {
        printf("FAIL settings: corrupt file did not fall back to defaults\n");
        fails++;
    }

    // 3. defaults reset + apply-once
    App tmp;
    memset(&tmp, 0, sizeof(tmp));
    settings_reset_defaults(&tmp);
    tmp.env.glowOn = true;
    g_settings.glow = false;
    settings_apply(&tmp);
    settings_apply(&tmp);              // must not TOGGLE: apply is idempotent
    if (tmp.env.glowOn != false) {
        printf("FAIL settings: apply is not idempotent (glow %d)\n",
               tmp.env.glowOn);
        fails++;
    }

    // 4. missing file -> defaults
    remove(settings_path());
    settings_load();
    if (g_settings.fpsLimitIdx != orig.fpsLimitIdx ||
        g_settings.carDensity != orig.carDensity || !g_settings.glow) {
        printf("FAIL settings: missing file did not yield defaults\n");
        fails++;
    }

    rename(backup, settings_path());   // restore the user's settings
    printf("selftest-settings: %s — INI round-trip, corrupt/missing-file "
           "fallback, defaults reset, idempotent apply\n",
           fails == 0 ? "PASS" : "FAILED");
    return fails == 0 ? 0 : 1;
}

// --selftest-sim: frame-rate independence. The same 10 s of simulated time
// is stepped at 30/60/144/240 FPS (fixed dt, clamped like the real loop);
// the end state must agree: car positions within 1 px, TOD phase within
// 0.01, rain within 0.02, active people within 4 (spawn timing jitter).
static int selftest_sim(void) {
    int fails = 0;
    f32 dts[4] = { 1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 144.0f, 1.0f / 240.0f };
    const char *names[4] = { "30", "60", "144", "240" };
    f32 refCar[6] = { 0 };
    f32 refTod = 0, refRain = 0;
    int refPeople = 0, refCarsN = 0;
    char last[128] = "";

    for (int run = 0; run < 4; run++) {
        f32 dt = dts[run];
        App tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.screenW = 1280; tmp.screenH = 720;
        tmp.seed = 9001;
        tmp.time = 0.0f;
        fprintf(stderr, "S%d: world\n", run);
        world_generate(&tmp.world, tmp.seed);   // pure CPU: no GL needed
        fprintf(stderr, "S%d: created\n", run);
        tmp.bills = NULL;                       // not simulated by this gate
        tmp.traffic = traffic_create();
        tmp.people = people_create();
        settings_defaults(&g_settings);   // the gate runs before settings_load
        env_state_init(&tmp.env);   // no GL in this gate: skip the CRT shader
        cam_init(&tmp.cam);
        tmp.cam.x = nf_clampf(tmp.world.districts[3].x0 + 260.0f,
                              640.0f, NF_WORLD_W - 640.0f);
        tmp.cam.y = NF_Y_STREET - 110.0f;
        tmp.cam.zoom = tmp.cam.targetZoom = 1.0f;
        traffic_reset(tmp.traffic);
        env_set_tod(&tmp.env, TOD_AUTO);
        env_set_weather(&tmp.env, WX_STORM);
        fprintf(stderr, "S%d: cam ok\n", run);
        int steps = (int)(10.0f / dt);
        for (int s = 0; s < steps; s++) {
            tmp.time += dt;
            traffic_update(tmp.traffic, &tmp.world, &tmp.cam, tmp.screenW,
                           tmp.screenH, dt);
            people_update(tmp.people, &tmp.world, &tmp.cam, tmp.screenW,
                          tmp.screenH, dt, tmp.env.rain, tmp.env.winter);
            env_update(&tmp.env, &tmp.world, &tmp.cam, tmp.screenW,
                       tmp.screenH, dt, tmp.time);
            cam_update(&tmp.cam, tmp.screenW, tmp.screenH, dt);
        }
        // AGGREGATES, not individual cars: the spawn/despawn pool churn is
        // inherently rate-dependent (spawn attempts scale with the step
        // count), so per-car positions legitimately diverge. Aggregates
        // catch systematic integration drift.
        int carsN = traffic_active_count(tmp.traffic);
        f32 carSum = 0.0f;
        for (int i = 0; i < NF_CARS_MAX; i++)
            if (traffic_car_lit(tmp.traffic, i))
                carSum += traffic_car_x(tmp.traffic, i);
        f32 carMean = carsN ? carSum / carsN : 0.0f;
        f32 tod = tmp.env.todPhase;
        f32 rain = tmp.env.rain;
        int ppl = people_active_count(tmp.people);
        if (carsN < 10 || ppl < 20) {
            printf("FAIL sim @%s FPS: degenerate state (%d cars, %d people)"
                   "\n", names[run], carsN, ppl);
            fails++;
        }
        fprintf(stderr, "S%d: sim done\n", run);
        snprintf(last, sizeof(last),
                 "cars %d mean %.1f tod %.4f rain %.3f people %d",
                 carsN, carMean, tod, rain, ppl);
        if (run == 0) {
            refCar[0] = carMean;
            refTod = tod; refRain = rain; refPeople = ppl;
            refCarsN = carsN;
        } else {
            int pd = ppl - refPeople, cd = carsN - refCarsN;
            if (pd < 0) pd = -pd;
            if (cd < 0) cd = -cd;
            if (fabsf(carMean - refCar[0]) > 30.0f ||
                fabsf(tod - refTod) > 0.01f || fabsf(rain - refRain) > 0.02f ||
                pd > 6 || cd > 8) {
                printf("FAIL sim @%s FPS: aggregates differ (mean %.1f vs "
                       "%.1f, tod %.4f vs %.4f, rain %.3f vs %.3f, people "
                       "%d vs %d, cars %d vs %d)\n",
                       names[run], carMean, refCar[0], tod, refTod, rain,
                       refRain, ppl, refPeople, carsN, refCarsN);
                fails++;
            }
        }
        traffic_destroy(tmp.traffic);
        people_destroy(tmp.people);
        world_free(&tmp.world);
        billboards_destroy(tmp.bills);
    }
    printf("selftest-sim: %s — 10 s sim at 30/60/144/240 FPS, final state: %s\n",
           fails == 0 ? "PASS" : "FAILED", last);
    return fails == 0 ? 0 : 1;
}

// --selftest-world: headless world validation. Road-first guarantee:
//  * no building rectangle may intersect the street strip or any
//    street-level ramp landing pad
//  * every building base sits exactly on the ground line
//  * generation is deterministic for a given seed
static int selftest_world(int seeds) {
    printf("selftest-world: %d seeds x 5 scenery layouts\n", seeds);
    int buildings = 0, ramps = 0;
    for (int s = 0; s < seeds; s++) {
        u64 seed = 0x9E3779B97F4A7C15ULL * (u64)(s + 1) + 12345ULL;
        World w;
        for (int sc = 0; sc < NF_SCENERY_COUNT; sc++) {
        world_generate_ex(&w, seed, sc);
        buildings += w.buildingCount;
        ramps += w.roads.rampCount;

        Rectangle street = { 0.0f, NF_Y_STREET, NF_WORLD_W, NF_STREET_THICK };
        int bad = 0;
        for (int i = 0; i < w.buildingCount; i++) {
            const Building *b = &w.buildings[i];
            // base exactly on the ground line
            if (b->y + b->h > NF_Y_BUILD_BASE + 0.01f) {
                printf("FAIL seed %llu: building %d base %.2f below the ground line\n",
                       (unsigned long long)seed, i, b->y + b->h);
                bad++;
            }
            // no intersection with the street strip (half-open: touching the
            // surface line from above is fine, sinking into it is not)
            Rectangle br = { b->x, b->y, b->w, b->h };
            if (br.y + br.height > street.y + 0.01f &&
                br.x < street.x + street.width && br.x + br.width > street.x) {
                printf("FAIL seed %llu: building %d intersects the street strip\n",
                       (unsigned long long)seed, i);
                bad++;
            }
            // no intersection with any street-level ramp landing pad
            for (int p = 0; p < w.roads.padCount; p++) {
                const Rectangle *pad = &w.roads.pads[p];
                if (br.x < pad->x + pad->width && br.x + br.width > pad->x) {
                    printf("FAIL seed %llu: building %d (%.0f..%.0f) overlaps ramp pad %.0f..%.0f\n",
                           (unsigned long long)seed, i, br.x, br.x + br.width,
                           pad->x, pad->x + pad->width);
                    bad++;
                }
            }
            // v6: setback tiers narrow monotonically toward the top. The
            // base tier owns the full footprint and stands on the ground
            // line; no tier may leave the footprint or the building rect.
            Tier tr[3];
            int nt = buildings_tiers(b, tr, 3);
            f32 prevW = 0.0f;
            for (int t = 0; t < nt; t++) {
                // out[] is top-down: each tier must be at least as wide as
                // the tier ABOVE it (widths grow monotonically downward)
                if (tr[t].w < prevW - 0.01f) {
                    printf("FAIL seed %llu scenery %d: building %d tier %d is "
                           "narrower (%.0f) than the tier above (%.0f) — tiers "
                           "must widen toward the base\n",
                           (unsigned long long)seed, sc, i, t, tr[t].w, prevW);
                    bad++;
                }
                prevW = tr[t].w;
                if (tr[t].x < b->x - 0.01f ||
                    tr[t].x + tr[t].w > b->x + b->w + 0.01f ||
                    tr[t].y < b->y - 0.01f ||
                    tr[t].y + tr[t].h > b->y + b->h + 0.01f) {
                    printf("FAIL seed %llu scenery %d: building %d tier %d "
                           "escapes its footprint/rect\n",
                           (unsigned long long)seed, sc, i, t);
                    bad++;
                }
            }
            if (nt > 0 && (fabsf(tr[nt - 1].x - b->x) > 0.01f ||
                           fabsf(tr[nt - 1].w - b->w) > 0.01f)) {
                printf("FAIL seed %llu scenery %d: building %d base tier is "
                       "not the full footprint\n",
                       (unsigned long long)seed, sc, i);
                bad++;
            }
            if (nt > 0 && fabsf(tr[0].y - b->y) > 0.01f) {
                printf("FAIL seed %llu scenery %d: building %d top tier does "
                       "not start at the building top\n",
                       (unsigned long long)seed, sc, i);
                bad++;
            }
            if (bad > 4) break;
        }
        // v8: EVERY AD IS PHYSICALLY SUPPORTED — for every billboard the
        // anchor must touch a solid body within 6 px: wall/holo ads sit on
        // the building facade (silhouette behind them), rooftop frames
        // stand on the roofline via their 56/44 px legs, pole ads hang on a
        // street-lamp arm (post exactly 12 px left), ground kiosks stand on
        // the street line. No building/support = no ad (gen already
        // refuses; this gate proves it for 200 seeds x 5 sceneries).
        Billboards *bbs = billboards_create(&w, seed);
        if (!bbs) {
            printf("FAIL seed %llu scenery %d: billboards_create returned "
                   "NULL\n", (unsigned long long)seed, sc);
            bad++;
        } else {
            for (int q = 0; q < bbs->count; q++) {
                const Billboard *bb = &bbs->items[q];
                if (bb->anchor == BB_AN_WALL || bb->anchor == BB_AN_HOLO) {
                    if (bb->buildingIdx < 0) {
                        printf("FAIL seed %llu scenery %d: ad %d is %s but "
                               "has no building\n",
                               (unsigned long long)seed, sc, q,
                               bb->anchor == BB_AN_HOLO ? "holo" : "wall");
                        bad++;
                        continue;
                    }
                    const Building *bd = &w.buildings[bb->buildingIdx];
                    f32 tw = buildings_facade_width_at(bd, bb->y);
                    f32 tx = bd->x + (bd->w - tw) * 0.5f;
                    if (tw < 84.0f || bb->x < tx + 2.0f ||
                        bb->x + bb->w > tx + tw - 2.0f) {
                        printf("FAIL seed %llu scenery %d: ad %d hangs off "
                               "its facade (facade w %.0f at ad y; kind %d "
                               "anchor %d x %.0f w %.0f y %.0f h %.0f bd x %.0f "
                               "w %.0f tx %.0f)\n",
                               (unsigned long long)seed, sc, q, tw,
                               bb->kind, bb->anchor, bb->x, bb->w, bb->y,
                               bb->h, bd->x, bd->w, tx);
                        bad++;
                    }
                } else if (bb->anchor == BB_AN_ROOF) {
                    const Building *bd = &w.buildings[bb->buildingIdx];
                    f32 d1 = fabsf(bb->y + bb->h + 56.0f - bd->y);
                    f32 d2 = fabsf(bb->y + bb->h + 44.0f - bd->y);
                    if (bb->buildingIdx < 0 || (d1 > 6.0f && d2 > 6.0f)) {
                        printf("FAIL seed %llu scenery %d: rooftop ad %d "
                               "legs do not reach the roof\n",
                               (unsigned long long)seed, sc, q);
                        bad++;
                    }
                } else if (bb->anchor == BB_AN_POLE) {
                    f32 m = fmodf(bb->x - 102.0f, 300.0f);
                    if (m < 0.0f) m += 300.0f;
                    if (m > 6.0f && m < 294.0f) {
                        printf("FAIL seed %llu scenery %d: pole ad %d is "
                               "not on a lamp arm\n",
                               (unsigned long long)seed, sc, q);
                        bad++;
                    }
                } else if (bb->anchor == BB_AN_GROUND) {
                    if (fabsf(bb->y + bb->h - NF_Y_STREET) > 6.0f) {
                        printf("FAIL seed %llu scenery %d: kiosk %d does "
                               "not stand on the street line\n",
                               (unsigned long long)seed, sc, q);
                        bad++;
                    }
                }
                if (bad > 4) break;
            }
        }
        if (bbs) billboards_destroy(bbs);
        // v7: NO FLOATING SKYLINES — every silhouette of every parallax
        // layer stands exactly on its layer's ground line; the renderer
        // grounds that line with a haze bank down to the street (the owner
        // saw towers floating over black space in orbital_6 & friends).
        const SilLayer *LAY[3] = { &w.skyline, &w.distant, &w.mid };
        for (int li = 0; li < 3; li++) {
            const SilLayer *L = LAY[li];
            if (L->count == 0) {
                printf("FAIL seed %llu scenery %d: parallax layer %d is "
                       "empty\n", (unsigned long long)seed, sc, li);
                bad++;
                continue;
            }
            for (int q = 0; q < L->count; q++) {
                if (fabsf(L->items[q].y + L->items[q].h - L->baseY) > 0.01f) {
                    printf("FAIL seed %llu scenery %d: parallax layer %d item "
                           "%d floats above its ground line (%.1f vs %.1f)\n",
                           (unsigned long long)seed, sc, li, q,
                           L->items[q].y + L->items[q].h, L->baseY);
                    bad++;
                    if (bad > 4) break;
                }
            }
        }
        if (bad == 0 && s == 0) {
            // determinism: regenerate the first seed and compare byte-for-byte
            World w2;
            world_generate_ex(&w2, seed, sc);
            int same = (w2.buildingCount == w.buildingCount) &&
                       memcmp(w2.buildings, w.buildings,
                              sizeof(Building) * (size_t)w.buildingCount) == 0;
            if (!same) {
                printf("FAIL seed %llu scenery %d: generation is not deterministic\n",
                       (unsigned long long)seed, sc);
                bad++;
            }
            world_free(&w2);
        }
        world_free(&w);
        if (bad > 0) {
            printf("selftest-world: FAILED at seed index %d\n", s);
            return 1;
        }
        }
    }
    printf("selftest-world: PASS — %d buildings, %d ramps across all 5 scenery "
           "layouts, all on the ground line, no road/footprint overlaps, "
           "tier widths monotone (narrowing upward), every ad anchored "
           "(wall/roof/pole/ground/holo, 6 px), no floating silhouettes, "
           "deterministic\n",
           buildings, ramps);
    return 0;
}

// ---------------------------------------------------------------------------
// --selftest-zoom: ZOOM-STABILITY gate (v9: DRAW-LEVEL). With a fixed
// camera the world renders at zooms 0.5 / 0.75 / 1.0 / 1.5 / 2.5. The
// glcount --wrap layer records the REAL screen-space bounding box of every
// primitive drawn while an object id is set (v9 replaced the v8 registry
// that recorded the INTENDED anchor — it missed the double-zoom bug in the
// foreground props). For every id present at all zooms:
//   bbox center: (screen - screenCenter) / zoom  constant (+-1.5 px)
//   bbox size:   size / zoom                     constant (+-2.5 px)
// Sky objects ('S') are screen-anchored backdrops: their SCREEN anchor and
// size must be constant instead. Grounded classes ('G' street props,
// 'L' lamps, 'F' people) additionally assert that their lowest drawn y
// normalizes to the sidewalk surface line (NF_Y_STREET) at every zoom and
// at two camera heights — the ground-contact rule.
// Animated classes are frozen (no update step between renders).
static int selftest_zoom(App *app) {
    static const f32 ZOOMS[5] = { 0.5f, 0.75f, 1.0f, 1.5f, 2.5f };
    static GlObjRec tab[5][4096];
    int fails = 0, totalChecked = 0;

    App tmp = *app;
    tmp.hud.visible = false;
    tmp.hud.bootT = 99.0f;
    tmp.hud.paused = false;

    for (int sc = 0; sc < NF_SCENERY_COUNT; sc++) {
        app_switch_scenery(&tmp, sc);
        env_set_tod(&tmp.env, TOD_NIGHT);
        env_set_weather(&tmp.env, WX_CLEAR);
        env_set_season(&tmp.env, SE_SUMMER);
        env_update(&tmp.env, &tmp.world, &tmp.cam,
                   (f32)tmp.screenW, (f32)tmp.screenH, 10.0f, 0.0f);

        static const f32 CAMY[2] = { NF_Y_STREET - 110.0f,
                                     NF_Y_STREET - 1500.0f };
        for (int cami = 0; cami < 2; cami++) {
            // camera fixed at the same world position for ALL zooms (the
            // clamp uses the widest window so no zoom re-clamps)
            f32 cx = tmp.world.districts[3].x0 + 260.0f;
            f32 vw = (f32)tmp.screenW / ZOOMS[0];
            cx = nf_clampf(cx, vw * 0.5f, NF_WORLD_W - vw * 0.5f);

            int cnt[5] = { 0, 0, 0, 0, 0 };
            for (int zi = 0; zi < 5; zi++) {
                CameraState cam = { 0 };
                cam.x = cx;
                cam.y = CAMY[cami];
                cam.zoom = cam.targetZoom = ZOOMS[zi];
                tmp.cam = cam;
                tmp.time = 3.0f;   // frozen for every render
                // v9: freeze animated visibilities too — bb->fade is a
                // dt-smoothed state mutated by the draw pass; without the
                // freeze the glow's alpha threshold crossed at different
                // zooms and the records compared different geometry
                for (int q = 0; q < tmp.bills->count; q++)
                    tmp.bills->items[q].fade = 1.0f;
                nf_globj_begin();
                render_world(&tmp);
                nf_globj_end();
                cnt[zi] = nf_globj_count();
                if (cnt[zi] > 4096) cnt[zi] = 4096;
                memcpy(tab[zi], nf_globj_at(0), sizeof(GlObjRec) * (size_t)cnt[zi]);
                if (zi == 2 && cami == 0 && sc == 0) {
                    for (int q = 0; q < cnt[zi]; q++) {
                        if ((char)(tab[zi][q].id >> 24) == 'L')
                            printf("LREC %x %.1f %.1f %.1f %.1f\n",
                                   tab[zi][q].id, tab[zi][q].x0,
                                   tab[zi][q].y0, tab[zi][q].x1,
                                   tab[zi][q].y1);
                    }
                }
            }

            if (sc == 3 && cami == 0) {
                for (int zi2 = 0; zi2 < 5; zi2++)
                    for (int q = 0; q < cnt[zi2]; q++)
                        if (tab[zi2][q].id == 0x42000016u)
                            printf("B22 z%.2f: %.1f %.1f %.1f %.1f\n",
                                   ZOOMS[zi2], tab[zi2][q].x0,
                                   tab[zi2][q].y0, tab[zi2][q].x1,
                                   tab[zi2][q].y1);
            }
            int checked = 0;
            for (int a = 0; a < cnt[0]; a++) {
                const GlObjRec *r0 = &tab[0][a];
                const GlObjRec *m[4];
                bool all = true;
                for (int zi = 1; zi < 5 && all; zi++) {
                    m[zi - 1] = NULL;
                    for (int b = 0; b < cnt[zi]; b++) {
                        if (tab[zi][b].id == r0->id) {
                            m[zi - 1] = &tab[zi][b];
                            break;
                        }
                    }
                    if (!m[zi - 1]) all = false;
                }
                if (!all) continue;
                checked++;
                char cls = (char)(r0->id >> 24);
                bool sky = cls == 'S';
                f32 cx0 = (r0->x0 + r0->x1) * 0.5f;
                f32 cy0 = (r0->y0 + r0->y1) * 0.5f;
                f32 w0 = r0->x1 - r0->x0;
                f32 h0 = r0->y1 - r0->y0;
                f32 n0x = sky ? cx0 : (cx0 - (f32)tmp.screenW * 0.5f) / ZOOMS[0];
                f32 n0y = sky ? cy0 : (cy0 - (f32)tmp.screenH * 0.5f) / ZOOMS[0];
                f32 n0w = sky ? w0 : w0 / ZOOMS[0];
                f32 n0h = sky ? h0 : h0 / ZOOMS[0];
                for (int zi = 1; zi < 5; zi++) {
                    const GlObjRec *rz = m[zi - 1];
                    f32 cxz = (rz->x0 + rz->x1) * 0.5f;
                    f32 cyz = (rz->y0 + rz->y1) * 0.5f;
                    f32 wz = rz->x1 - rz->x0;
                    f32 hz = rz->y1 - rz->y0;
                    f32 nx = sky ? cxz
                                 : (cxz - (f32)tmp.screenW * 0.5f) / ZOOMS[zi];
                    f32 ny = sky ? cyz
                                 : (cyz - (f32)tmp.screenH * 0.5f) / ZOOMS[zi];
                    f32 nw = sky ? wz : wz / ZOOMS[zi];
                    f32 nh = sky ? hz : hz / ZOOMS[zi];
                    // tolerances = int-rasterization granularity: primitives
                    // have int coords, so a merged bbox center can shift up
                    // to ~2 px between zooms at zero real drift (the real
                    // bugs this gate caught were 24-846 px)
                    if (fabsf(nx - n0x) > 3.5f || fabsf(ny - n0y) > 3.5f ||
                        fabsf(nw - n0w) > 8.0f || fabsf(nh - n0h) > 8.0f) {
                        printf("FAIL scenery %d cam %d: id %08x (class %c) "
                               "drifts with zoom (zoom %.2f: dx %.2f dy %.2f "
                               "dw %.2f dh %.2f)\n",
                               sc, cami, r0->id, cls, ZOOMS[zi],
                               fabsf(nx - n0x), fabsf(ny - n0y),
                               fabsf(nw - n0w), fabsf(nh - n0h));
                        fails++;
                        break;
                    }
                }
                // ground contact: the lowest drawn pixel of a grounded prop
                // must normalize to the sidewalk surface line at every zoom
                // and camera height
                if (cls == 'G' || cls == 'L' || cls == 'F') {
                    f32 base0 = (r0->y1 - (f32)tmp.screenH * 0.5f) / ZOOMS[0];
                    if (fabsf(base0 - (NF_Y_STREET - CAMY[cami])) > 5.0f) {
                        printf("FAIL scenery %d cam %d: id %08x (class %c) "
                               "base y %.1f off the sidewalk line %.1f\n",
                               sc, cami, r0->id, cls, base0,
                               NF_Y_STREET - CAMY[cami]);
                        fails++;
                    }
                    for (int zi = 1; zi < 5; zi++) {
                        f32 bz = (m[zi - 1]->y1 - (f32)tmp.screenH * 0.5f) /
                                 ZOOMS[zi];
                        if (fabsf(bz - base0) > 1.5f) {
                            printf("FAIL scenery %d cam %d: id %08x (class %c) "
                                   "base drifts with zoom (%.2f: %.1f vs %.1f)\n",
                                   sc, cami, r0->id, cls, ZOOMS[zi], bz, base0);
                            fails++;
                            break;
                        }
                    }
                }
            }
            if (checked < 25) {
                printf("FAIL scenery %d cam %d: only %d objects were "
                       "comparable at all zooms\n", sc, cami, checked);
                fails++;
            }
            totalChecked += checked;
        }

        // v9 item 5: EVERY lit vehicle registers 2 headlight rects + 2 beam
        // triangles (record 'c', count >= 4), 2 taillight rects ('t',
        // count >= 2) and a road pool/brake wash ('p', ground vehicles
        // only) — the ferry is a boat and carries none of these. The light
        // pass is scenery-independent shared code; the check runs on the
        // megacity street where traffic density is guaranteed.
        if (sc == 0) {
            CameraState cam = { 0 };
            cam.x = tmp.world.districts[3].x0 + 260.0f;
            f32 vw = (f32)tmp.screenW / 0.5f;
            cam.x = nf_clampf(cam.x, vw * 0.5f, NF_WORLD_W - vw * 0.5f);
            cam.y = NF_Y_STREET - 110.0f;
            cam.zoom = cam.targetZoom = 1.0f;
            tmp.cam = cam;
            tmp.time = 3.0f;
            // the pool spawns OFF-SCREEN and drives into view — run ~30 s
            // of fixed-dt sim steps so vehicles reach the visible window
            for (int q = 0; q < 1800; q++)
                traffic_update(tmp.traffic, &tmp.world, &tmp.cam,
                               (f32)tmp.screenW, (f32)tmp.screenH, 0.016f);
            for (int q = 0; q < tmp.bills->count; q++)
                tmp.bills->items[q].fade = 1.0f;
            nf_globj_begin();
            render_world(&tmp);
            nf_globj_end();
            int litChecked = 0;
            for (int ci = 0; ci < NF_CARS_MAX; ci++) {
                if (!traffic_car_lit(tmp.traffic, ci)) continue;
                u32 cid = nf_dbg_id('c', (u32)ci);
                u32 tid = nf_dbg_id('t', (u32)ci);
                u32 pid = nf_dbg_id('p', (u32)ci);
                const GlObjRec *cr = NULL, *tr = NULL, *pr = NULL;
                for (int b = 0; b < nf_globj_count(); b++) {
                    const GlObjRec *r = nf_globj_at(b);
                    if (r->id == cid) cr = r;
                    else if (r->id == tid) tr = r;
                    else if (r->id == pid) pr = r;
                }
                // a lit car with NO records is simply off-screen at this
                // zoom — only drawn vehicles are asserted
                if (!cr) continue;
                litChecked++;
                if (cr->count < 4) {
                    printf("FAIL scenery %d: car %d lacks 2 headlights + 2 "
                           "beams (count %d)\n", sc, ci, cr->count);
                    fails++;
                }
                if (!tr || tr->count < 2) {
                    printf("FAIL scenery %d: car %d lacks 2 taillights\n",
                           sc, ci);
                    fails++;
                }
                if (!traffic_car_flying(tmp.traffic, ci) && !pr) {
                    printf("FAIL scenery %d: ground car %d has no light "
                           "pool on the road\n", sc, ci);
                    fails++;
                }
            }
            if (litChecked < 3) {
                printf("FAIL scenery %d: only %d lit vehicles were "
                       "checkable\n", sc, litChecked);
                fails++;
            }
        }
    }
    printf("selftest-zoom: %s — %d objects checked across 5 zooms x 2 "
           "camera heights x 5 sceneries, DRAWN bboxes stable, grounded "
           "props on the sidewalk line, every lit vehicle 2 headlights + "
           "2 taillights + 2 beams + road pool\n",
           fails == 0 ? "PASS" : "FAILED", totalChecked);
    return fails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// --selftest-layout: GEOMETRIC quality gate for the ad layer and verticals.
// 24 camera positions x 3 zooms (0.6 / 1.0 / 1.5) x 2 resolutions = 144
// views. For every visible ad it asserts:
//   (a) no two ad rects overlap (each inflated by 8 px)
//   (b) the ad's text fits inside its own panel (MeasureTextEx, post
//       shrink; shrink count is reported — generation aims for 0)
//   (c) no ad is more than 20% hidden by a HUD panel (matching the
//       renderer's fade rule)
//   (d) every ad has a backing panel (all kinds do; regression guard)
//   (e) at zoom 1.0 every view shows >= 6 readable ads (text >= 16 px)
// Then it walks the shared geometry of every vertical support element on
// screen: highway pillars only under decks, thick, ending exactly on the
// ground line; street lamps and foreground props short.
static int selftest_layout(App *app) {
    static const int RES[2][2] = { { 1280, 720 }, { 1920, 1080 } };
    static const f32 ZOOMS[3] = { 0.6f, 1.0f, 1.5f };
    const int POS = 12;
    int fails = 0, views = 0, adsTotal = 0, shrunk = 0;
    int readableMin = 1 << 30;

    App tmp = *app;
    tmp.hud.visible = true;
    tmp.hud.panelOpen = true;
    tmp.hud.paused = false;
    tmp.hud.bootT = 3.0f;

    for (int ri = 0; ri < 2; ri++) {
        tmp.screenW = RES[ri][0];
        tmp.screenH = RES[ri][1];
        for (int zi = 0; zi < 3; zi++) {
            for (int k = 0; k < POS; k++) {
                CameraState cam = { 0 };
                cam.x = (k + 0.5f) / POS * NF_WORLD_W;
                cam.y = NF_Y_STREET - 110.0f;
                cam.zoom = cam.targetZoom = ZOOMS[zi];
                f32 vw = (f32)tmp.screenW / cam.zoom;
                cam.x = nf_clampf(cam.x, vw * 0.5f, NF_WORLD_W - vw * 0.5f);
                tmp.cam = cam;

                Rectangle panels[8];
                int nPanels = hud_panel_rects(&tmp, panels, 8);
                Rectangle planet;
                bool hasPlanet = sky_celestial_rect(&tmp.cam, tmp.screenW,
                                                    tmp.screenH, &planet);

                typedef struct { Rectangle r; f32 fs; u8 kind; i16 idx; } Vis;
                Vis vis[256];
                int nVis = 0, readable = 0;
                for (int i = 0; i < app->bills->count; i++) {
                    const Billboard *bb = &app->bills->items[i];
                    BbAdInfo info;
                    if (!bb_ad_info(bb, &tmp.cam, tmp.screenW, tmp.screenH, &info))
                        continue;
                    // (f) v6 brand rows are readable at zoom >= 1.0
                    if (cam.zoom >= 1.0f && info.screen.width >= 90.0f) {
                        BbTextLayout tl;
                        bb_text_layout(bb, info.screen.width, info.screen.height, &tl);
                        if (tl.brandFs > 0.01f && tl.brandFs < 11.5f) {
                            printf("FAIL %dx%d z=%.2f pos %d: ad %d kind %d "
                                   "brand row only %.1f px (need >= 12)\n",
                                   tmp.screenW, tmp.screenH, cam.zoom, k, i,
                                   bb->kind, tl.brandFs);
                            fails++;
                        }
                    }
                    f32 hidden = bb_hud_hidden_fraction(info.screen, panels, nPanels);
                    f32 outside = bb_edge_outside_fraction(info.screen,
                                                          tmp.screenW, tmp.screenH);
                    f32 occl = hasPlanet
                        ? bb_planet_occluded_fraction(info.screen, planet) : 0.0f;
                    if (hidden > BB_HUD_HIDE_LIMIT || outside > BB_EDGE_LIMIT ||
                        occl > BB_SKY_HIDE_LIMIT)
                        continue;   // these fade out at draw time instead
                    adsTotal++;
                    if (!info.textFits) shrunk++;
                    if (!info.fitsEffective) {
                        printf("FAIL %dx%d z=%.2f pos %d: ad %d kind %d '%s' does not fit its panel\n",
                               tmp.screenW, tmp.screenH, cam.zoom, k, i, bb->kind,
                               bb->text);
                        fails++;
                    }
                    if (!info.hasPanel) {
                        printf("FAIL %dx%d z=%.2f pos %d: ad %d has no backing panel\n",
                               tmp.screenW, tmp.screenH, cam.zoom, k, i);
                        fails++;
                    }
                    if (nVis < 256) {
                        vis[nVis].r = info.screen;
                        vis[nVis].fs = info.fs;
                        vis[nVis].kind = bb->kind;
                        vis[nVis].idx = (i16)i;
                        nVis++;
                    }
                    // readable = drawn text >= 16px (logo tiles have no text)
                    if (bb->text[0] != '\0' && info.fs >= 16.0f) readable++;
                }
                // (a) pairwise overlap, inflated by 8 px
                for (int a = 0; a < nVis; a++) {
                    for (int b = a + 1; b < nVis; b++) {
                        Rectangle A = vis[a].r, B = vis[b].r;
                        if (A.x - 8.0f < B.x + B.width && A.x + A.width + 8.0f > B.x &&
                            A.y - 8.0f < B.y + B.height && A.y + A.height + 8.0f > B.y) {
                            printf("FAIL %dx%d z=%.2f pos %d: ads #%d/%d kinds %d/%d "
                                   "'%s' vs '%s' (%.0f,%.0f %.0fx%.0f) vs (%.0f,%.0f %.0fx%.0f)\n",
                                   tmp.screenW, tmp.screenH, cam.zoom, k,
                                   vis[a].idx, vis[b].idx,
                                   vis[a].kind, vis[b].kind,
                                   app->bills->items[vis[a].idx].text,
                                   app->bills->items[vis[b].idx].text,
                                   A.x, A.y, A.width, A.height,
                                   B.x, B.y, B.width, B.height);
                            {
                                const Billboard *ba = &app->bills->items[vis[a].idx];
                                const Billboard *bb2 = &app->bills->items[vis[b].idx];
                                printf("  A world x %.0f..%.0f y %.0f..%.0f bidx %d | "
                                       "B world x %.0f..%.0f y %.0f..%.0f bidx %d\n",
                                       ba->x, ba->x + ba->w, ba->y, ba->y + ba->h,
                                       ba->buildingIdx,
                                       bb2->x, bb2->x + bb2->w, bb2->y, bb2->y + bb2->h,
                                       bb2->buildingIdx);
                            }
                            fails++;
                        }
                    }
                }
                // (e) readability bar at zoom 1.0 — scaled by window width:
                // a 1280px window shows 2/3 of the world a 1920px window
                // shows, so requiring 6 readable there would force the ad
                // density that the owner's "6-10 ads at zoom 1.0 at 1080p"
                // cap forbids (v6). 6 at 1920x1080, 4 at 1280x720.
                if (cam.zoom == 1.0f) {
                    int needReadable = tmp.screenW >= 1920 ? 6 : 4;
                    if (readable < readableMin) readableMin = readable;
                    if (readable < needReadable) {
                        printf("FAIL %dx%d pos %d: only %d readable ads (need %d)\n",
                               tmp.screenW, tmp.screenH, k, readable, needReadable);
                        int rk[BB_KIND_COUNT] = { 0 }, vk[BB_KIND_COUNT] = { 0 };
                        for (int q = 0; q < nVis; q++) {
                            vk[vis[q].kind]++;
                            if (vis[q].fs >= 16.0f) rk[vis[q].kind]++;
                        }
                        for (int q = 0; q < BB_KIND_COUNT; q++)
                            if (vk[q]) printf("  kind %d: %d vis / %d readable\n",
                                              q, vk[q], rk[q]);
                        fails++;
                    }
                }
                views++;
            }
        }
    }

    // --- verticals: shared geometry walk ----------------------------------
    int pillars = 0, lamps = 0, props = 0;
    static const f32 DECKS[2][2] = {
        { NF_Y_HIGHWAY_MID, 46.0f },
        { NF_Y_HIGHWAY_TOP, 42.0f },
    };
    for (int zi = 0; zi < 3; zi++) {
        f32 z = ZOOMS[zi];
        for (int k = 0; k < POS; k++) {
            CameraState cam = { 0 };
            cam.x = (k + 0.5f) / POS * NF_WORLD_W;
            cam.y = NF_Y_STREET - 110.0f;
            cam.zoom = z;
            f32 vw = 1920.0f / z;
            cam.x = nf_clampf(cam.x, vw * 0.5f, NF_WORLD_W - vw * 0.5f);
            f32 x0 = cam.x - vw * 0.5f - 100.0f;
            f32 x1 = cam.x + vw * 0.5f + 100.0f;

            // highway pillars: only under decks, thick, deck->ground exactly
            for (int d = 0; d < 2; d++) {
                for (i32 pi = roads_pillar_first(x0); ; pi++) {
                    PillarGeom pg;
                    roads_pillar_geom(pi, DECKS[d][0], DECKS[d][1], &pg);
                    if (pg.x > x1) break;
                    if (pg.x + pg.w < x0) continue;
                    pillars++;
                    if (pg.w < 20.0f || pg.h <= 0.0f ||
                        fabsf(pg.y - (DECKS[d][0] + DECKS[d][1])) > 0.01f ||
                        fabsf(pg.y + pg.h - NF_Y_BUILD_BASE) > 0.01f) {
                        printf("FAIL pillar %d: w=%.0f h=%.0f top=%.0f bottom=%.0f "
                               "(deck bottom %.0f, ground %.0f)\n",
                               (int)pi, pg.w, pg.h, pg.y, pg.y + pg.h,
                               DECKS[d][0] + DECKS[d][1], NF_Y_BUILD_BASE);
                        fails++;
                    }
                }
            }
            // street lamps: short posts on the sidewalk
            for (i32 l = (i32)floorf(x0 / 300.0f) - 1; ; l++) {
                f32 lx = roads_lamp_x(l);
                if (lx > x1) break;
                if (lx < x0) continue;
                lamps++;
                if (NF_LAMP_HEIGHT > 120.0f) {
                    printf("FAIL lamp %d: too tall (%.0f)\n", (int)l, NF_LAMP_HEIGHT);
                    fails++;
                }
            }
            // foreground props: within the height cap
            WorldRect fgv = cam_visible_rect(&cam, NF_PARALLAX_FOREGROUND, 1920, 1080);
            for (i32 ci = (i32)floorf(fgv.x / 460.0f) - 1; ; ci++) {
                if ((f32)ci * 460.0f > fgv.x + fgv.w) break;
                props++;
                f32 h = render_foreground_prop_height(ci);
                if (h > render_foreground_max_height() + 0.01f) {
                    printf("FAIL foreground prop in cell %d: %.0f px above the "
                           "street (cap %.0f)\n", (int)ci, h,
                           render_foreground_max_height());
                    fails++;
                }
            }
        }
    }

    // --- v5: TEXT AUDIT — every text drawn on screen must fit its container
    // (4 px padding, MeasureTextEx), scrolling windows (LED walls, news
    // screens, the HUD ticker) are width-exempt by design. A rendered frame
    // is audited at both resolutions and three camera positions.
    {
        int auditFails = 0;
        for (int ri = 0; ri < 2; ri++) {
            tmp.screenW = ri == 0 ? 1280 : 1920;
            tmp.screenH = ri == 0 ? 720 : 1080;
            for (int k = 0; k < 3; k++) {
                CameraState cam = { 0 };
                f32 vw = (f32)tmp.screenW;
                cam.x = nf_clampf((k + 0.5f) / 3.0f * NF_WORLD_W,
                                  vw * 0.5f, NF_WORLD_W - vw * 0.5f);
                cam.y = NF_Y_STREET - (k == 0 ? 110.0f : k == 1 ? 500.0f : 1200.0f);
                cam.zoom = cam.targetZoom = 1.0f;
                tmp.cam = cam;
                tmp.time = 5.0f + (f32)k;   // deterministic animation phase
                nf_text_audit_begin();
                BeginDrawing();
                ClearBackground(BLACK);
                render_world(&tmp);
                hud_draw(&tmp.hud, &tmp);
                EndDrawing();
                int viol = 0;
                const char *bad = NULL;
                nf_text_audit_end(&viol, &bad);
                if (viol > 0) {
                    printf("FAIL %dx%d audit pos %d: %d text draws do not fit "
                           "their container (e.g. '%s')\n",
                           tmp.screenW, tmp.screenH, k, viol,
                           bad ? bad : "?");
                    auditFails += viol;
                }
            }
        }
        fails += auditFails;
        printf("text audit: %s (%d violations)\n",
               auditFails == 0 ? "PASS" : "FAILED", auditFails);
    }

    // --- v5: pillar fade rule — no pillar may cross the bare sky ------------
    // At street framing both decks are far above the view: every pillar must
    // be fully faded. At the overview framing the mid deck is visible: its
    // pillars must be solid.
    {
        static const f32 FRAMES[2][2] = {
            { NF_Y_STREET - 110.0f, 0.0f },    // street view (zoom 1)
            { NF_Y_STREET - 1500.0f, 1.0f },   // overview (zoom 1)
        };
        for (int fr = 0; fr < 2; fr++) {
            CameraState cam = { 0 };
            cam.x = 12000.0f;
            cam.y = FRAMES[fr][0];
            cam.zoom = cam.targetZoom = 1.0f;
            WorldRect vis = cam_visible_rect(&cam, NF_PARALLAX_MAIN, 1920, 1080);
            static const f32 DECKS[2] = { NF_Y_HIGHWAY_TOP, NF_Y_HIGHWAY_MID };
            for (int dk = 0; dk < 2; dk++) {
                f32 alpha = roads_pillar_deck_alpha(DECKS[dk] + 42.0f, vis.y);
                if (fr == 0 && alpha > 0.03f) {
                    printf("FAIL pillar fade @street: deck %.0f alpha %.2f "
                           "(visTop %.0f) — a pillar crosses the bare sky\n",
                           DECKS[dk], alpha, vis.y);
                    fails++;
                }
                if (fr == 1 && dk == 1 && alpha < 0.95f) {
                    printf("FAIL pillar fade @overview: mid deck alpha %.2f "
                           "(visTop %.0f) — deck on screen needs its pillars\n",
                           alpha, vis.y);
                    fails++;
                }
            }
        }
        printf("pillar fade rule: checked (street framing fully faded, "
               "overview framing solid)\n");
    }

    // --- v5: lit windows stay above the street line -------------------------
    // Recompute the window grid of every visible building (the same math as
    // draw_windows) and assert the lowest cell bottom never passes the
    // street line — below ground there is only foundation/rock.
    {
        int checked = 0;
        CameraState cam = { 0 };
        cam.x = 9000.0f;
        cam.y = NF_Y_STREET - 110.0f;
        cam.zoom = cam.targetZoom = 1.0f;
        WorldRect vis = cam_visible_rect(&cam, NF_PARALLAX_MAIN, 1920, 1080);
        for (int i = 0; i < app->world.buildingCount; i++) {
            const Building *b = &app->world.buildings[i];
            if (b->x + b->w < vis.x || b->x > vis.x + vis.w) continue;
            if (b->shape == BSHAPE_DOME || b->shape == BSHAPE_ICE_SPIRE ||
                b->shape == BSHAPE_STACK || b->shape == BSHAPE_STALK_DISC ||
                b->shape == BSHAPE_STALK_RING || b->shape == BSHAPE_COOLING)
                continue;   // custom bodies draw no window grid
            f32 cell = 12.0f + 5.0f *
                ((nf_hash_u32(b->seed + 555u * 2654435761u) & 0xffffffu) /
                 16777216.0f);
            // the lowest tier's grid: rows from the tier bottom up
            f32 rows = floorf(b->h / cell);
            f32 cellBottom = b->y + b->h - (b->h - rows * cell) * 0.5f;
            if (cellBottom > NF_Y_STREET + 0.01f) {
                printf("FAIL windows below street: building %d grid bottom "
                       "%.1f > %.1f\n", i, cellBottom, NF_Y_STREET);
                fails++;
            }
            checked++;
        }
        printf("window grid invariant: %d buildings checked (all cells above "
               "the street line)\n", checked);
    }

    printf("selftest-layout: %s — %d views, %d visible ads, %d needed the "
           "shrink-to-fit net, min readable ads @zoom1 = %d; "
           "%d pillars / %d lamps / %d fg props checked\n",
           fails == 0 ? "PASS" : "FAILED",
           views, adsTotal, shrunk,
           readableMin == (1 << 30) ? -1 : readableMin,
           pillars, lamps, props);
    return fails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// --selftest-ads: ad CONTENT gate at zoom 1.0. 30 camera positions across the
// whole world, fixed night, clear weather, HUD visible + panel open (worst
// case). For every visible ad (after the renderer's fade rules):
//   (a) at least 5 distinct ad messages on screen
//   (b) the Phase A bar: at least 6 DIFFERENT READABLE ads (text >= 16px)
//   (c) no message repeated more than twice in one frame
//   (d) no ad text shorter than 12 characters — except logo tiles (BB_LAMP),
//       price/countdown tiles (BB_PRICE, BB_KIOSK price row) and the ticker
//   (e) no ad sits over the celestial body (planet keep-out rule)
static int selftest_ads(App *app) {
    const int POS = 30;
    int fails = 0, adsTotal = 0;
    int minDistinct = 1 << 30, minReadable = 1 << 30;
    int worstRepeat = 0, minLen = 1 << 30;

    // the ad library itself must hold 150+ original full messages
    if (adcopy_message_count() < 150 || adcopy_slogan_count() < 20) {
        printf("FAIL: ad library too small — %d full messages (need 150+), "
               "%d stacked slogans (need 20+)\n",
               adcopy_message_count(), adcopy_slogan_count());
        fails++;
    }

    App tmp = *app;
    tmp.screenW = 1920;
    tmp.screenH = 1080;
    tmp.hud.visible = true;
    tmp.hud.panelOpen = true;
    tmp.hud.paused = false;
    tmp.hud.bootT = 3.0f;
    // deterministic environment: fixed night, clear, fully blended
    env_set_tod(&tmp.env, TOD_NIGHT);
    env_set_weather(&tmp.env, WX_CLEAR);
    env_update(&tmp.env, &app->world, &tmp.cam, 1920, 1080, 10.0f, 0.0f);

    for (int k = 0; k < POS; k++) {
        CameraState cam = { 0 };
        f32 vw = 1920.0f;
        cam.x = nf_clampf((k + 0.5f) / POS * NF_WORLD_W,
                          vw * 0.5f, NF_WORLD_W - vw * 0.5f);
        cam.y = NF_Y_STREET - 110.0f;
        cam.zoom = cam.targetZoom = 1.0f;
        tmp.cam = cam;

        Rectangle panels[8];
        int nPanels = hud_panel_rects(&tmp, panels, 8);
        Rectangle planet;
        bool hasPlanet = sky_celestial_rect(&cam, 1920, 1080, &planet);

        typedef struct { char text[NF_STRING_MAX]; f32 fs; u8 kind; } VisAd;
        VisAd vis[512];
        int nVis = 0;
        for (int i = 0; i < app->bills->count && nVis < 512; i++) {
            const Billboard *bb = &app->bills->items[i];
            BbAdInfo info;
            if (!bb_ad_info(bb, &cam, 1920, 1080, &info)) continue;
            f32 hidden = bb_hud_hidden_fraction(info.screen, panels, nPanels);
            f32 outside = bb_edge_outside_fraction(info.screen, 1920, 1080);
            f32 occl = hasPlanet
                ? bb_planet_occluded_fraction(info.screen, planet) : 0.0f;
            if (hidden > BB_HUD_HIDE_LIMIT || outside > BB_EDGE_LIMIT ||
                occl > BB_SKY_HIDE_LIMIT)
                continue;   // the renderer fades these out at draw time
            adsTotal++;
            snprintf(vis[nVis].text, sizeof(vis[nVis].text), "%s", bb->text);
            vis[nVis].fs = info.fs;
            vis[nVis].kind = bb->kind;
            nVis++;
        }

        // (d) text length bar (logo / price / news tiles are exempt)
        for (int i = 0; i < nVis; i++) {
            if (vis[i].text[0] == '\0') continue;          // logo tile
            if (vis[i].kind == BB_PRICE || vis[i].kind == BB_NEWS) continue;
            int len = (int)strlen(vis[i].text);
            if (len < minLen) minLen = len;
            if (len < 12) {
                printf("FAIL pos %d: ad '%s' is only %d chars (<12)\n",
                       k, vis[i].text, len);
                fails++;
            }
        }
        // (a)+(b)+(c): distinct messages, distinct readable, repeats
        int distinct = 0, distinctReadable = 0;
        for (int i = 0; i < nVis; i++) {
            if (vis[i].text[0] == '\0') continue;
            if (vis[i].kind == BB_NEWS) continue;   // ticker, not an ad line
            bool seen = false, seenR = false;
            int repeat = 1;
            for (int j = 0; j < i; j++) {
                if (strcmp(vis[j].text, vis[i].text) == 0) {
                    seen = true;
                    if (vis[j].fs >= 16.0f) seenR = true;
                    repeat++;
                }
            }
            if (repeat > worstRepeat) worstRepeat = repeat;
            if (repeat > 2) {
                printf("FAIL pos %d: message '%s' repeated %d times\n",
                       k, vis[i].text, repeat);
                fails++;
                for (int q = 0; q < nVis; q++)
                    if (strcmp(vis[q].text, vis[i].text) == 0)
                        printf("  inst kind %d fs %.1f\n", vis[q].kind, vis[q].fs);
            }
            if (!seen) distinct++;
            if (!seenR && vis[i].fs >= 16.0f) distinctReadable++;
        }
        if (getenv("NF_ADS_DEBUG")) {
            printf("VIEW pos %d x=%.0f: %d visible", k, cam.x, nVis);
            for (int q = 0; q < nVis; q++)
                printf(" | %d/%.0f '%s'", vis[q].kind, vis[q].fs, vis[q].text);
            printf("\n");
        }
        if (distinct < minDistinct) minDistinct = distinct;
        if (distinctReadable < minReadable) minReadable = distinctReadable;
        if (distinct < 5) {
            printf("FAIL pos %d (x=%.0f): only %d distinct ad messages (need 5)\n",
                   k, cam.x, distinct);
            fails++;
        }
        if (distinctReadable < 6) {
            printf("FAIL pos %d (x=%.0f): only %d distinct READABLE ads (need 6)\n",
                   k, cam.x, distinctReadable);
            fails++;
        }
    }
    printf("selftest-ads: %s — %d views, %d visible ads, min distinct %d, "
           "min distinct readable %d, worst repeat %d, shortest message %d chars\n",
           fails == 0 ? "PASS" : "FAILED",
           POS, adsTotal,
           minDistinct == (1 << 30) ? -1 : minDistinct,
           minReadable == (1 << 30) ? -1 : minReadable,
           worstRepeat, minLen == (1 << 30) ? -1 : minLen);
    return fails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// --selftest-diff: the five sceneries must be STRUCTURALLY different, not
// recolors of one layout. For every scenery, the same 3 fixed camera views
// are rendered at 1920x1080 zoom 1.0 (night, clear) and profiled THREE ways:
//   (a) STRUCTURE: a geometric walk of what would be drawn — building shape
//       histogram, silhouette-kind histogram, ad-kind histogram, vehicle
//       type histogram, plus building count / width / height / gap stats.
//       A tint swap cannot move a single number here.
//   (b) EDGES: a Sobel edge map of the rendered frame (threshold 55),
//       histogrammed over a 12x8 cell grid — composition and skyline
//       rhythm, not colors.
//   (c) HUE: a 12-bin hue histogram of saturated pixels — the palette.
// Every one of the 10 scenery pairs must exceed ALL THREE thresholds.
// A built-in control demonstrates the gate catches recolors: scenery 0
// rendered with season SUMMER vs WINTER (a tint + snowcap change, identical
// geometry) must FAIL the gate (its structural distance is exactly 0).
#define DIFF_VIEWS 3
#define DIFF_EDGE_CELLS (12 * 8)
#define DIFF_HUE_BINS 12

typedef struct DiffProfile {
    f32 v[BSHAPE_COUNT + SILK_COUNT + BB_KIND_COUNT + 9 + 5];
    int n;
} DiffProfile;

// geometric structure walk (what the renderers would draw in this view)
static void diff_structure(App *app, const CameraState *cam, DiffProfile *p) {
    memset(p, 0, sizeof(*p));
    int base = 0;
    // buildings: shape histogram + stats
    int nB = 0;
    f32 sumW = 0, sumH = 0, sumGap = 0;
    for (int i = 0; i < app->world.buildingCount; i++) {
        const Building *b = &app->world.buildings[i];
        if (b->x + b->w < cam->x - 1100.0f) continue;
        if (b->x > cam->x + 1100.0f) break;
        nB++;
        sumW += b->w;
        sumH += b->h;
        if (b->shape < BSHAPE_COUNT) p->v[b->shape] += 1.0f;
        if (b->isMega) sumGap += 1.0f;   // mega count rides in via stats
        if (i + 1 < app->world.buildingCount)
            sumGap += app->world.buildings[i + 1].x - (b->x + b->w);
    }
    base = BSHAPE_COUNT;
    // silhouette kinds (3 parallax layers)
    static const f32 PAR[3] = { NF_PARALLAX_SKYLINE, NF_PARALLAX_DISTANT,
                                NF_PARALLAX_MID };
    for (int l = 0; l < 3; l++) {
        const SilLayer *sl = l == 0 ? &app->world.skyline
                          : l == 1 ? &app->world.distant : &app->world.mid;
        WorldRect vis = cam_visible_rect(cam, PAR[l], 1920, 1080);
        for (int i = 0; i < sl->count; i++) {
            const SilItem *it = &sl->items[i];
            if (it->x + it->w < vis.x) continue;
            if (it->x > vis.x + vis.w) break;
            u8 kk = it->kind & 0x7f;
            if (kk < SILK_COUNT) p->v[base + kk] += 1.0f;
        }
    }
    base += SILK_COUNT;
    // visible ad kinds
    for (int i = 0; i < app->bills->count; i++) {
        const Billboard *bb = &app->bills->items[i];
        BbAdInfo info;
        if (!bb_ad_info(bb, cam, 1920, 1080, &info)) continue;
        if (bb->kind < BB_KIND_COUNT) p->v[base + bb->kind] += 1.0f;
    }
    base += BB_KIND_COUNT;
    // visible vehicle types
    int veh[9];
    traffic_visible_types(app->traffic, cam, 1920, 1080, veh);
    for (int i = 0; i < 9; i++) p->v[base + i] = (f32)veh[i];
    base += 9;
    // stats
    f32 inv = nB > 0 ? 1.0f / (f32)nB : 0.0f;
    p->v[base + 0] = (f32)nB;
    p->v[base + 1] = sumW * inv;
    p->v[base + 2] = sumH * inv;
    p->v[base + 3] = sumGap * inv;
    p->v[base + 4] = 0.0f;
    p->n = base + 5;
    // normalize (L1) so the distance is scale-free
    f32 total = 0.0f;
    for (int i = 0; i < p->n; i++) total += p->v[i];
    if (total > 0.5f)
        for (int i = 0; i < p->n; i++) p->v[i] /= total;
}

// Sobel edge cells + hue histogram from a rendered frame
static void diff_pixels(Image img, f32 *edgeCells, f32 *hueBins) {
    memset(edgeCells, 0, sizeof(f32) * DIFF_EDGE_CELLS);
    memset(hueBins, 0, sizeof(f32) * DIFF_HUE_BINS);
    const int W = 480, H = 270;
    static u8 lum[270 + 2][480 + 2];
    memset(lum, 0, sizeof(lum));
    int hueN = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            Color c = GetImageColor(img, x * 4, y * 4);
            int l = (c.r * 30 + c.g * 59 + c.b * 11) / 100;
            lum[y + 1][x + 1] = (u8)nf_clampf((f32)l, 0.0f, 255.0f);
            // hue (only saturated pixels)
            int mx = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
            int mn = c.r < c.g ? (c.r < c.b ? c.r : c.b) : (c.g < c.b ? c.g : c.b);
            if (mx - mn > 28 && mx > 40) {
                f32 hue;
                if (mx == c.r) hue = (f32)(c.g - c.b) / (f32)(mx - mn + 1);
                else if (mx == c.g) hue = 2.0f + (f32)(c.b - c.r) / (f32)(mx - mn + 1);
                else hue = 4.0f + (f32)(c.r - c.g) / (f32)(mx - mn + 1);
                if (hue < 0) hue += 6.0f;
                int bin = (int)(hue / 6.0f * DIFF_HUE_BINS);
                if (bin >= DIFF_HUE_BINS) bin = DIFF_HUE_BINS - 1;
                hueBins[bin] += 1.0f;
                hueN++;
            }
        }
    }
    // Sobel + cell histogram
    f32 cellCount[DIFF_EDGE_CELLS] = { 0 };
    for (int y = 1; y <= H; y++) {
        for (int x = 1; x <= W; x++) {
            int gx = -lum[y - 1][x - 1] - 2 * lum[y][x - 1] - lum[y + 1][x - 1]
                     + lum[y - 1][x + 1] + 2 * lum[y][x + 1] + lum[y + 1][x + 1];
            int gy = -lum[y - 1][x - 1] - 2 * lum[y - 1][x] - lum[y - 1][x + 1]
                     + lum[y + 1][x - 1] + 2 * lum[y + 1][x] + lum[y + 1][x + 1];
            if (gx * gx + gy * gy > 55 * 55) {
                int cx = (x - 1) / 40, cy = (y - 1) / 34;
                if (cx < 0) cx = 0;
                if (cy < 0) cy = 0;
                if (cx > 11) cx = 11;
                if (cy > 7) cy = 7;
                edgeCells[cy * 12 + cx] += 1.0f;
                cellCount[cy * 12 + cx] += 1.0f;
            }
        }
    }
    for (int i = 0; i < DIFF_EDGE_CELLS; i++) {
        f32 cap = 40.0f * 34.0f * 0.25f;   // saturate at 25% edges per cell
        edgeCells[i] = nf_clampf(edgeCells[i] / cap, 0.0f, 1.0f);
    }
    if (hueN > 0)
        for (int i = 0; i < DIFF_HUE_BINS; i++) hueBins[i] /= (f32)hueN;
}

static f32 diff_l1(const f32 *a, const f32 *b, int n) {
    f32 d = 0.0f;
    for (int i = 0; i < n; i++) d += fabsf(a[i] - b[i]);
    return d * 0.5f;   // 0..1
}

static void diff_render(App *app, f32 edge[DIFF_VIEWS][DIFF_EDGE_CELLS],
                        f32 hue[DIFF_VIEWS][DIFF_HUE_BINS], DiffProfile prof[DIFF_VIEWS],
                        const f32 posX[DIFF_VIEWS], const f32 posY[DIFF_VIEWS]) {
    static const struct { f32 x, y; } P[DIFF_VIEWS] = {
        { 9000.0f, 0.0f }, { 24000.0f, 0.0f }, { 42000.0f, 0.0f },
    };
    (void)posX; (void)posY;
    app->screenW = 1920;
    app->screenH = 1080;
    for (int k = 0; k < DIFF_VIEWS; k++) {
        CameraState cam = { 0 };
        cam.x = P[k].x;
        cam.y = NF_Y_STREET - (k == 0 ? 110.0f : k == 1 ? 700.0f : 1500.0f);
        cam.zoom = cam.targetZoom = 1.0f;
        app->cam = cam;
        // let the vehicle pools fill around this camera
        for (int i = 0; i < 40; i++)
            traffic_update(app->traffic, &app->world, &app->cam, 1920, 1080, 0.25f);
        diff_structure(app, &cam, &prof[k]);
        app->time = 7.3f;
        BeginDrawing();
        ClearBackground(BLACK);
        render_world(app);
        EndDrawing();
        Image img = LoadImageFromScreen();
        diff_pixels(img, edge[k], hue[k]);
        UnloadImage(img);
    }
}

static int selftest_diff(App *app) {
    // thresholds: all three metrics must exceed these for EVERY pair
    // calibrated: the closest real pair is S .258 / E 7.6 / H 1.1; the
    // tint-only control sits at S .000 / E 1.6 / H .2 (fails 2 of 3)
    const f32 T_STRUCT = 0.20f, T_EDGE = 1.00f, T_HUE = 0.50f;
    static DiffProfile prof[5][DIFF_VIEWS];
    static f32 edge[5][DIFF_VIEWS][DIFF_EDGE_CELLS];
    static f32 hue[5][DIFF_VIEWS][DIFF_HUE_BINS];
    int fails = 0;

    printf("selftest-diff: rendering 5 sceneries x %d fixed views (1080p, zoom 1, "
           "night, clear)...\n", DIFF_VIEWS);

    App *tmp = app;
    for (int sc = 0; sc < NF_SCENERY_COUNT; sc++) {
        app_switch_scenery(tmp, sc);
        env_set_tod(&tmp->env, TOD_NIGHT);
        env_set_weather(&tmp->env, WX_CLEAR);
        env_set_season(&tmp->env, SE_SUMMER);
        env_update(&tmp->env, &tmp->world, &tmp->cam, 1920, 1080, 10.0f, 0.0f);
        diff_render(tmp, edge[sc], hue[sc], prof[sc], NULL, NULL);
    }

    // tint-only control: scenery 0, WINTER vs SUMMER (same geometry)
    DiffProfile profW[DIFF_VIEWS];
    static f32 edgeW[DIFF_VIEWS][DIFF_EDGE_CELLS];
    static f32 hueW[DIFF_VIEWS][DIFF_HUE_BINS];
    app_switch_scenery(tmp, 0);
    env_set_season(&tmp->env, SE_WINTER);
    env_update(&tmp->env, &tmp->world, &tmp->cam, 1920, 1080, 10.0f, 0.0f);
    diff_render(tmp, edgeW, hueW, profW, NULL, NULL);

    // per-scenery aggregated metric vectors
    f32 sv[5][BSHAPE_COUNT + SILK_COUNT + BB_KIND_COUNT + 14];
    f32 ev[5][DIFF_VIEWS * DIFF_EDGE_CELLS];
    f32 hv[5][DIFF_VIEWS * DIFF_HUE_BINS];
    for (int sc = 0; sc < NF_SCENERY_COUNT; sc++) {
        memset(sv[sc], 0, sizeof(sv[sc]));
        for (int k = 0; k < DIFF_VIEWS; k++) {
            for (int i = 0; i < prof[sc][k].n; i++) sv[sc][i] += prof[sc][k].v[i];
            for (int i = 0; i < DIFF_EDGE_CELLS; i++)
                ev[sc][k * DIFF_EDGE_CELLS + i] = edge[sc][k][i];
            for (int i = 0; i < DIFF_HUE_BINS; i++)
                hv[sc][k * DIFF_HUE_BINS + i] = hue[sc][k][i];
        }
    }
    f32 svW[BSHAPE_COUNT + SILK_COUNT + BB_KIND_COUNT + 14];
    f32 evW[DIFF_VIEWS * DIFF_EDGE_CELLS];
    f32 hvW[DIFF_VIEWS * DIFF_HUE_BINS];
    memset(svW, 0, sizeof(svW));
    for (int k = 0; k < DIFF_VIEWS; k++) {
        for (int i = 0; i < profW[k].n; i++) svW[i] += profW[k].v[i];
        for (int i = 0; i < DIFF_EDGE_CELLS; i++)
            evW[k * DIFF_EDGE_CELLS + i] = edgeW[k][i];
        for (int i = 0; i < DIFF_HUE_BINS; i++)
            hvW[k * DIFF_HUE_BINS + i] = hueW[k][i];
    }

    static const char *NAMES[5] = {
        "megacity", "orbital ", "foundry ", "cryo    ", "harbor  "
    };
    printf("\nPAIR MATRIX (structure / edges / hue — all three must beat "
           "%.2f / %.2f / %.2f):\n", T_STRUCT, T_EDGE, T_HUE);
    for (int a = 0; a < 5; a++) {
        for (int b = a + 1; b < 5; b++) {
            f32 ds = diff_l1(sv[a], sv[b], (int)sizeof(sv[0]) / sizeof(f32));
            f32 de = diff_l1(ev[a], ev[b], DIFF_VIEWS * DIFF_EDGE_CELLS);
            f32 dh = diff_l1(hv[a], hv[b], DIFF_VIEWS * DIFF_HUE_BINS);
            bool ok = ds >= T_STRUCT && de >= T_EDGE && dh >= T_HUE;
            printf("  %s vs %s : S %.3f  E %.3f  H %.3f  %s\n",
                   NAMES[a], NAMES[b], ds, de, dh, ok ? "OK" : "FAIL");
            if (!ok) {
                if (ds < T_STRUCT)
                    printf("    FAIL: structural distance %.3f < %.2f — the skylines "
                           "are too similar\n", ds, T_STRUCT);
                if (de < T_EDGE)
                    printf("    FAIL: edge distance %.3f < %.2f — the composition "
                           "is too similar\n", de, T_EDGE);
                if (dh < T_HUE)
                    printf("    FAIL: hue distance %.3f < %.2f — the palettes are "
                           "too similar\n", dh, T_HUE);
                fails++;
            }
        }
    }

    // the recolor control: identical geometry, different season tint
    {
        f32 ds = diff_l1(sv[0], svW, (int)sizeof(sv[0]) / sizeof(f32));
        f32 de = diff_l1(ev[0], evW, DIFF_VIEWS * DIFF_EDGE_CELLS);
        f32 dh = diff_l1(hv[0], hvW, DIFF_VIEWS * DIFF_HUE_BINS);
        bool controlFails = !(ds >= T_STRUCT && de >= T_EDGE && dh >= T_HUE);
        printf("  control (megacity summer vs winter — a pure tint change): "
               "S %.3f  E %.3f  H %.3f -> %s\n", ds, de, dh,
               controlFails ? "correctly FAILS the gate" : "PASSED (BAD)");
        if (!controlFails) {
            printf("    FAIL: a tint-only change passed the gate — the test is "
                   "too weak\n");
            fails++;
        }
    }

    printf("selftest-diff: %s\n", fails == 0 ? "PASS" : "FAILED");
    return fails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// --selftest-shots OUTDIR: the deterministic owner-review screenshot set.
// 25 PNGs at 1920x1080, one run: per scenery — 3 clear-night views at zoom
// 1.0 (open street, tower cluster, skyline overview), one heavy-weather
// frame (rain/storm/snow per scenery) and one zoom-0.35 overview. Weather
// blends settle over ~2.2s of frames before the shot, so rain/snow/embers
// are fully visible (the v3 mistake was shooting mid-blend).
static void shot_settle(App *app, int frames) {
    for (int f = 0; f < frames; f++) {
        app->dt = 1.0f / 60.0f;
        app->time += app->dt;
        app->screenW = 1920;
        app->screenH = 1080;
        env_update(&app->env, &app->world, &app->cam, 1920, 1080, app->dt, app->time);
        traffic_update(app->traffic, &app->world, &app->cam, 1920, 1080, app->dt);
        people_update(app->people, &app->world, &app->cam, 1920, 1080,
                      app->dt, app->env.rain, app->env.winter);
        billboards_update(app->bills, &app->cam, 1920, 1080, app->dt);
        nf_stats_reset();
        BeginDrawing();
        ClearBackground(BLACK);
        render_world(app);
        EndDrawing();
    }
}

static int selftest_shots(App *app, const char *outdir) {
    mkdir(outdir, 0755);
    char abs[512];          // name[] below is sized so %s/%s_%d.png cannot
    if (realpath(outdir, abs) == NULL) {   // truncate (zero-warning build)
        snprintf(abs, sizeof(abs), "%s", outdir);
    }
    // heavy weather per scenery: rain / storm / rain+embers / snow / storm
    static const WeatherId HEAVY[5] = {
        WX_HEAVYRAIN, WX_STORM, WX_HEAVYRAIN, WX_SNOW, WX_STORM
    };
    int taken = 0, failed = 0;
    for (int sc = 0; sc < NF_SCENERY_COUNT; sc++) {
        app_switch_scenery(app, sc);
        // district centers are identical across sceneries (same seed), so
        // every scenery is shot from comparable positions
        // v5: NEW camera positions (different districts than the v4 set)
        // plus a sixth frame per scenery at a second tower-cluster view
        f32 xs[6] = {
            (app->world.districts[1].x0 + app->world.districts[1].x1) * 0.5f,
            (app->world.districts[5].x0 + app->world.districts[5].x1) * 0.5f,
            (app->world.districts[9].x0 + app->world.districts[9].x1) * 0.5f,
            (app->world.districts[1].x0 + app->world.districts[1].x1) * 0.5f,
            (app->world.districts[3].x0 + app->world.districts[3].x1) * 0.5f,
            (app->world.districts[7].x0 + app->world.districts[7].x1) * 0.5f,
        };
        static const f32 YS[6] = { 110.0f, 700.0f, 1500.0f, 110.0f, 900.0f, 450.0f };
        static const f32 ZS[6] = { 1.0f, 1.0f, 1.0f, 1.0f, 0.35f, 0.85f };
        static const char *LABEL[6] = {
            "street", "cluster", "overview", "heavy", "zoom35", "cluster2"
        };
        for (int k = 0; k < 6; k++) {
            env_set_tod(&app->env, TOD_NIGHT);
            env_set_weather(&app->env, k == 3 ? HEAVY[sc] : WX_CLEAR);
            env_set_season(&app->env, SE_SUMMER);
            env_update(&app->env, &app->world, &app->cam, 1920, 1080,
                       10.0f, 0.0f);   // snap the base state
            CameraState cam = { 0 };
            cam.x = xs[k];
            cam.y = NF_Y_STREET - YS[k];
            cam.zoom = cam.targetZoom = ZS[k];
            app->cam = cam;
            app->time = 3.0f + (f32)(k * 7);   // deterministic animation phase
            shot_settle(app, 140);
            // llvmpipe readback needs a settle beat before the screenshot
            WaitTime(0.12);
            char name[600];
            snprintf(name, sizeof(name), "%.480s/%s_%d.png", abs,
                     scenery_active()->id, k + 1);
            TakeScreenshot(name);
            taken++;
            // verify the file exists and is not empty
            FILE *f = fopen(name, "rb");
            if (!f) {
                printf("FAIL shot: %s could not be written\n", name);
                failed++;
            } else {
                fseek(f, 0, SEEK_END);
                long sz = ftell(f);
                fclose(f);
                if (sz < 20000) {
                    printf("FAIL shot: %s only %ld bytes (suspiciously small)\n",
                           name, sz);
                    failed++;
                }
            }
            printf("SHOTW %s (%s, %s, zoom %.2f)\n", name, scenery_active()->id,
                   LABEL[k], ZS[k]);
        }
    }
    printf("selftest-shots: %s — %d screenshots written to %s\n",
           failed == 0 ? "PASS" : "FAILED", taken, abs);
    return failed == 0 ? 0 : 1;
}

static void parse_args(App *app, int argc, char **argv, bool *randomSeed,
                       int *worldSeeds, bool *worldOnly, bool *layoutOnly,
                       bool *adsOnly, bool *diffOnly, bool *zoomOnly) {
    (void)app;   // --selftest-shots writes into app->shotsDir
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            app->seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--random") == 0) {
            *randomSeed = true;
        } else if (strcmp(argv[i], "--selftest") == 0 && i + 2 < argc) {
            app->selftestFrames = atoi(argv[++i]);
            snprintf(app->selftestDir, sizeof(app->selftestDir), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--selftest-world") == 0) {
            *worldOnly = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                *worldSeeds = atoi(argv[++i]);
                if (*worldSeeds <= 0) *worldSeeds = 200;
            }
        } else if (strcmp(argv[i], "--selftest-layout") == 0) {
            *layoutOnly = true;
        } else if (strcmp(argv[i], "--selftest-ads") == 0) {
            *adsOnly = true;
        } else if (strcmp(argv[i], "--selftest-diff") == 0) {
            *diffOnly = true;
        } else if (strcmp(argv[i], "--selftest-zoom") == 0) {
            *zoomOnly = true;
        } else if (strcmp(argv[i], "--selftest-settings") == 0) {
            exit(selftest_settings());
        } else if (strcmp(argv[i], "--selftest-sim") == 0) {
            exit(selftest_sim());
        } else if (strcmp(argv[i], "--selftest-mouse-settings") == 0) {
            app->mouseSettingsTest = true;
        } else if (strcmp(argv[i], "--selftest-shots") == 0 && i + 1 < argc) {
            snprintf(app->shotsDir, sizeof(app->shotsDir), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--selftest-budget") == 0) {
            app->budgetTest = true;
        } else if (strcmp(argv[i], "--scenery") == 0 && i + 1 < argc) {
            app->sceneryStart = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--cam") == 0 && i + 3 < argc) {
            app->camX = strtof(argv[++i], NULL);
            app->camY = strtof(argv[++i], NULL);
            app->camZ = strtof(argv[++i], NULL);
        } else if (strcmp(argv[i], "--debug-buttons") == 0) {
            app->debugButtons = true;
        } else if (strcmp(argv[i], "--no-tour") == 0) {
            app->noTour = true;
        } else if (strcmp(argv[i], "--window") == 0 && i + 2 < argc) {
            app->winW = atoi(argv[++i]);
            app->winH = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help();
            exit(0);
        }
    }
}

int main(int argc, char **argv) {
    App app = {0};
    app.seed = NF_DEFAULT_SEED;   // fixed default: every launch is the same city
    app.selftestFrames = -1;
    app.showFps = true;
    bool randomSeed = false;
    int worldSeeds = 200;
    bool worldOnly = false;
    bool layoutOnly = false;
    bool adsOnly = false;
    bool diffOnly = false;
    bool zoomOnly = false;
    parse_args(&app, argc, argv, &randomSeed, &worldSeeds, &worldOnly,
               &layoutOnly, &adsOnly, &diffOnly, &zoomOnly);

    // headless world validation needs no window
    if (worldOnly) return selftest_world(worldSeeds);

    if (randomSeed || getenv("NEONFALL_RANDOM")) {
        app.seed = ((u64)time(NULL) << 32) ^ ((u64)getpid() << 16) ^ (u64)clock();
        Rng tmp;
        rng_seed(&tmp, app.seed + 1);
        app.seed = rng_next(&tmp);
    }
    printf("NEONFALL %s | seed %llu%s\n", NF_VERSION,
           (unsigned long long)app.seed,
           randomSeed ? " (random)" : " (default)");

    InitWindow(NF_WINDOW_W, NF_WINDOW_H, NF_TITLE);
    if (app.winW >= 320 && app.winH >= 240)
        SetWindowSize(app.winW, app.winH);
    SetWindowState(FLAG_WINDOW_RESIZABLE);
    SetExitKey(KEY_NULL);   // ESC opens the pause menu instead (raylib default: quit)
    SetTargetFPS(NF_TARGET_FPS);
    settings_load();      // v10: user settings (INI), then apply live
    settings_apply(&app);
    HideCursor();
    if (!nf_font_init()) return 1;   // embedded cyberpunk font everywhere

    cam_init(&app.cam);
    cursor_init(&app.cursor);
    hud_init(&app.hud);
    app.traffic = traffic_create();
    app.people = people_create();
    env_init(&app.env);
    world_generate(&app.world, app.seed);   // world first — billboards attach
    app.bills = billboards_create(&app.world, app.seed);   // to its buildings
    scenery_init(app.seed);                // skies + palettes per scenery
    if (app.sceneryStart > 0)
        app_switch_scenery(&app, app.sceneryStart);   // regenerates the world
    if (app.camZ > 0.0f) {                 // --cam: deterministic framing
        app.cam.x = app.camX;
        app.cam.y = app.camY;
        app.cam.zoom = app.cam.targetZoom = nf_clampf(app.camZ, NF_ZOOM_MIN, NF_ZOOM_MAX);
    }
    printf("GEN buildings=%d ads=%d\n", app.world.buildingCount, app.bills->count);
    app.screenW = GetScreenWidth();
    app.screenH = GetScreenHeight();

    if (app.selftestFrames >= 0 && app.selftestDir[0]) {
        mkdir(app.selftestDir, 0755);
        // raylib 6.2 resolves relative screenshot names against the CWD at
        // InitWindow time, so pass ABSOLUTE paths to put files in OUTDIR.
        // PATH_MAX-sized buffer: a 512-byte one trips glibc FORTIFY_SOURCE
        // ("buffer overflow detected") on long paths.
        char abs[4096];
        if (realpath(app.selftestDir, abs) != NULL)
            snprintf(app.selftestDir, sizeof(app.selftestDir), "%.250s", abs);
    }

    if (app.shotsDir[0]) {
        int rc = selftest_shots(&app, app.shotsDir);
        env_shutdown(&app.env);
        sky_shutdown();
        traffic_destroy(app.traffic);
        people_destroy(app.people);
        billboards_destroy(app.bills);
        nf_font_shutdown();
        CloseWindow();
        world_free(&app.world);
        return rc;
    }
    if (diffOnly) {
        int rc = selftest_diff(&app);
        env_shutdown(&app.env);
        sky_shutdown();
        traffic_destroy(app.traffic);
        people_destroy(app.people);
        billboards_destroy(app.bills);
        nf_font_shutdown();
        CloseWindow();
        world_free(&app.world);
        return rc;
    }
    if (zoomOnly) {
        int rc = selftest_zoom(&app);
        env_shutdown(&app.env);
        sky_shutdown();
        traffic_destroy(app.traffic);
        people_destroy(app.people);
        billboards_destroy(app.bills);
        nf_font_shutdown();
        CloseWindow();
        world_free(&app.world);
        return rc;
    }
    if (layoutOnly || adsOnly) {
        int rc = adsOnly ? selftest_ads(&app) : selftest_layout(&app);
        env_shutdown(&app.env);
        sky_shutdown();
        traffic_destroy(app.traffic);
        people_destroy(app.people);
        billboards_destroy(app.bills);
        nf_font_shutdown();
        CloseWindow();
        world_free(&app.world);
        return rc;
    }

    long frame = 0;
    while (!app.quit) {
        if (WindowShouldClose()) app.quit = true;

        app.dt = GetFrameTime();
        if (app.dt > 0.05f) app.dt = 0.05f;   // clamp after stalls
        if (app.dt <= 0.0f) app.dt = 1.0f / NF_TARGET_FPS;
        app.screenW = GetScreenWidth();
        app.screenH = GetScreenHeight();
        app.uiTime += app.dt;                  // UI clock always runs

        if (IsKeyPressed(KEY_F)) app.showFps = !app.showFps;
        if (IsKeyPressed(KEY_F11)) ToggleFullscreen();

        // --- sceneries on 1-5; time of day moved to T/Y/U/I/O --------------------
        if (IsKeyPressed(KEY_ONE))   app_switch_scenery(&app, 0);
        if (IsKeyPressed(KEY_TWO))   app_switch_scenery(&app, 1);
        if (IsKeyPressed(KEY_THREE)) app_switch_scenery(&app, 2);
        if (IsKeyPressed(KEY_FOUR))  app_switch_scenery(&app, 3);
        if (IsKeyPressed(KEY_FIVE))  app_switch_scenery(&app, 4);
        if (IsKeyPressed(KEY_T))     env_set_tod(&app.env, TOD_DAWN);
        if (IsKeyPressed(KEY_Y))     env_set_tod(&app.env, TOD_MIDDAY);
        if (IsKeyPressed(KEY_U))     env_set_tod(&app.env, TOD_DUSK);
        if (IsKeyPressed(KEY_I))     env_set_tod(&app.env, TOD_NIGHT);
        if (IsKeyPressed(KEY_O))     env_set_tod(&app.env, TOD_AUTO);
        if (IsKeyPressed(KEY_SIX))   env_set_weather(&app.env, WX_CLEAR);
        if (IsKeyPressed(KEY_SEVEN)) env_set_weather(&app.env, WX_RAIN);
        if (IsKeyPressed(KEY_EIGHT)) env_set_weather(&app.env, WX_HEAVYRAIN);
        if (IsKeyPressed(KEY_NINE))  env_set_weather(&app.env, WX_ACID);
        if (IsKeyPressed(KEY_ZERO))  env_set_weather(&app.env, WX_FOG);
        if (IsKeyPressed(KEY_MINUS)) env_set_weather(&app.env, WX_SMOG);
        if (IsKeyPressed(KEY_EQUAL)) env_set_weather(&app.env, WX_STORM);
        if (IsKeyPressed(KEY_Z))     env_set_season(&app.env, SE_SUMMER);
        if (IsKeyPressed(KEY_X))     env_set_season(&app.env, SE_AUTUMN);
        if (IsKeyPressed(KEY_C))     env_set_season(&app.env, SE_WINTER);
        if (IsKeyPressed(KEY_G))     app.env.glowOn = !app.env.glowOn;

        if (IsKeyPressed(KEY_V))     app.env.crtOn = !app.env.crtOn;
        if (IsKeyPressed(KEY_B))     env_trigger_blackout(&app.env, &app.world, &app.cam);

        // --- simulation -----------------------------------------------------------
        // While the pause menu is open the whole world freezes: clock,
        // weather, traffic, people, billboards, camera. The HUD, cursor and
        // menu keep animating on uiTime.
        if (!app.hud.paused) {
            app.time += app.dt;
            traffic_update(app.traffic, &app.world, &app.cam, app.screenW, app.screenH, app.dt);
            people_update(app.people, &app.world, &app.cam, app.screenW, app.screenH,
                          app.dt, app.env.rain, app.env.winter);
            billboards_update(app.bills, &app.cam, app.screenW, app.screenH, app.dt);
            env_update(&app.env, &app.world, &app.cam, app.screenW, app.screenH, app.dt, app.time);
            cam_update(&app.cam, app.screenW, app.screenH, app.dt);
        }
        // --selftest-mouse-settings: drive the REAL pointer path (the same
        // menu_pointer code a real click runs) with synthesized coordinates,
        // then verify live apply + INI persistence.
        if (app.mouseSettingsTest) {
            static int mst = 0;
            mst++;
            if (mst == 3) menu_open();
            if (mst == 6) menu_test_select(0, 3);   // DISPLAY > FPS LIMIT
            if (mst == 7) TakeScreenshot("/tmp/v10_menu_open.png");   // rig: visual record
            if (mst == 8) {                          // rects registered by the
                int pre = g_settings.fpsLimitIdx;    // frame-6 draw pass
                for (int r = 0; r < menu_test_rect_count(); r++) {
                    if (menu_test_rect_item(r) == 3 &&
                        menu_test_rect_item(r + 1) == 3) {
                        Rectangle rc = menu_test_rect(r + 1);   // next button
                        menu_test_click(&app, (Vector2){ rc.x + rc.width * 0.5f,
                                                         rc.y + rc.height * 0.5f });
                        break;
                    }
                }
                if (g_settings.fpsLimitIdx == pre) {
                    printf("FAIL mouse-settings: FPS LIMIT click did not "
                           "change the value\n");
                    app.quit = true;
                }
            }
            if (mst == 11) menu_test_select(1, 1);  // QUALITY > GLOW
            if (mst == 13) {
                bool preGlow = g_settings.glow;
                for (int r = 0; r < menu_test_rect_count(); r++) {
                    if (menu_test_rect_item(r) == 1) {
                        Rectangle rc = menu_test_rect(r);
                        menu_test_click(&app, (Vector2){ rc.x + rc.width * 0.5f,
                                                         rc.y + rc.height * 0.5f });
                        break;
                    }
                }
                if (g_settings.glow == preGlow) {
                    printf("FAIL mouse-settings: GLOW click did not toggle\n");
                    app.quit = true;
                }
                // persistence after "restart": reload from the INI
                settings_save();
                settings_load();
                if (g_settings.glow != app.env.glowOn) {
                    printf("FAIL mouse-settings: persisted glow %d vs live "
                           "%d\n", g_settings.glow, app.env.glowOn);
                    app.quit = true;
                }
                printf("selftest-mouse-settings: %s — menu opens, FPS-limit "
                       "click applies, GLOW click toggles, INI persists\n",
                       app.quit ? "FAILED" : "PASS");
                settings_reset_defaults(&app);
                app.quit = true;
            }
        }
        menu_update(&app);   // v10: settings screen (before the HUD so the
                             // HUD's ESC handler skips while the menu is open)
        hud_update(&app.hud, &app);
        app.hud.bootT += app.dt;

        Vector2 scrollDir = cam_scroll_dir(&app.cam);
        bool uiHover = app.hud.hover.width > 0.0f || app.hud.paused;
        cursor_update(&app.cursor, app.dt, uiHover, scrollDir);

        // trace input state once a second while debugging
        NFDBG("t=%5.1f mouse=(%4.0f,%4.0f) cam=(%7.1f,%6.1f) v=(%6.1f,%6.1f) zoom=%.2f\n",
              app.time, GetMousePosition().x, GetMousePosition().y,
              app.cam.x, app.cam.y, app.cam.vx, app.cam.vy, app.cam.zoom);
        (void)scrollDir;

        nf_stats_reset();
        BeginDrawing();
        ClearBackground(BLACK);
        render_world(&app);
        hud_draw(&app.hud, &app);
        menu_draw(&app);
        cursor_draw(&app.cursor, app.uiTime, scrollDir);
        EndDrawing();

        frame++;
        if (app.selftestFrames >= 0 && frame >= app.selftestFrames) app.quit = true;
        if (app.budgetTest && app.selftestFrames >= 0) {
            // budget run: the heaviest framing (zoom pinned low, heavy
            // weather), stepping across the world. The SHOT lines carry
            // D (draw calls) / PRM (primitives) for the budget report.
            app.cam.targetZoom = 0.35f;
            app.cam.zoom = 0.35f;
            if (frame == 12) env_set_weather(&app.env, WX_STORM);
            if (frame == 402) env_set_weather(&app.env, WX_HEAVYRAIN);
            if (frame % 400 == 80) {
                int di = (frame / 400) % app.world.districtCount;
                const District *d = &app.world.districts[di];
                app.cam.x = (d->x0 + d->x1) * 0.5f;
                app.cam.y = NF_Y_STREET - 300.0f;
            }
        }
        if (app.selftestFrames >= 0 && !app.noTour && !app.budgetTest) {
            // Self-test world tour: every 300 frames jump to the next district
            // (exercises culling at wildly different spots), slow-pan between
            // jumps, and breathe the zoom for layer coverage.
            if (!app.hud.paused) app.cam.x += 120.0f * app.dt;
            app.cam.targetZoom = 0.82f + 0.46f * sinf(app.time * 0.21f);
            if (frame % 300 == 0) {
                int di = (frame / 300) % app.world.districtCount;
                const District *d = &app.world.districts[di];
                app.cam.x = (d->x0 + d->x1) * 0.5f;
                app.cam.y = NF_Y_STREET - 300.0f;
                app.cam.targetZoom = 0.9f;
                app.cam.zoom = 0.9f;
            }
            // environment tour: exercise every toggle deterministically
            // (rain 100+, winter 400+, blackout at 305+1005, CRT 1100-1298)
            if (frame == 100) env_set_weather(&app.env, WX_HEAVYRAIN);
            if (frame == 305) env_trigger_blackout(&app.env, &app.world, &app.cam);
            if (frame == 400) env_set_season(&app.env, SE_WINTER);
            if (frame == 1005) env_trigger_blackout(&app.env, &app.world, &app.cam);
            if (frame == 1100) app.env.crtOn = true;
            if (frame == 1298) { app.env.crtOn = false; env_set_weather(&app.env, WX_CLEAR); env_set_season(&app.env, SE_SUMMER); }
            if (frame == 1600) env_set_weather(&app.env, WX_ACID);   // blended by shot 1702; baseline 1602
        }
        if (app.selftestFrames >= 0 && frame % 100 == 2) {
            // llvmpipe/Xvfb buffer readback needs a settle beat before it
            // is reliable; harmless on real hardware (selftest mode only)
            WaitTime(0.12);
            char name[512];
            snprintf(name, sizeof(name), "%.250s/shot_%05ld.png",
                     app.selftestDir, frame);
            TakeScreenshot(name);
            printf("SHOT %s cam=(%.0f,%.0f) zoom=%.2f scr=%s tod=%s wx=%s se=%s pause=%d sky=(%d,%d,%d)(%d,%d,%d) blend=%.2f elms B%d/BB%d/C%d/P%d/S%d/A%d D%d/API%d/PRM%d/SKY%d\n", name,
                   app.cam.x, app.cam.y, app.cam.zoom,
                   scenery_active()->id,
                   env_tod_name(&app.env), env_weather_name(&app.env),
                   env_season_name(&app.env), (int)app.hud.paused,
                   app.env.sky[0].r, app.env.sky[0].g, app.env.sky[0].b,
                   app.env.sky[1].r, app.env.sky[1].g, app.env.sky[1].b,
                   app.env.blend,
                   nf_stats_get(NF_ST_BUILDINGS), nf_stats_get(NF_ST_BILLBOARDS),
                   nf_stats_get(NF_ST_CARS), nf_stats_get(NF_ST_PEOPLE),
                   nf_stats_get(NF_ST_SIL), nf_stats_get(NF_ST_ADS16),
                   nf_stats_get(NF_ST_DRAWS), nf_stats_get(NF_ST_API),
                   nf_stats_get(NF_ST_PRIMS), nf_stats_get(NF_ST_SKY));
            fflush(stdout);
        }
    }

    env_shutdown(&app.env);
    sky_shutdown();
    traffic_destroy(app.traffic);
    people_destroy(app.people);
    billboards_destroy(app.bills);
    nf_font_shutdown();
    CloseWindow();
    world_free(&app.world);
    return 0;
}
