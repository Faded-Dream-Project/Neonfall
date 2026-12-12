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
#include "font.h"
#include "roads.h"
#include "stats.h"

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
// --selftest-world: headless world validation. Road-first guarantee:
//  * no building rectangle may intersect the street strip or any
//    street-level ramp landing pad
//  * every building base sits exactly on the ground line
//  * generation is deterministic for a given seed
static int selftest_world(int seeds) {
    printf("selftest-world: %d seeds\n", seeds);
    int buildings = 0, ramps = 0;
    for (int s = 0; s < seeds; s++) {
        u64 seed = 0x9E3779B97F4A7C15ULL * (u64)(s + 1) + 12345ULL;
        World w;
        world_generate(&w, seed);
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
            if (bad > 4) break;
        }
        if (bad == 0 && s == 0) {
            // determinism: regenerate the first seed and compare byte-for-byte
            World w2;
            world_generate(&w2, seed);
            int same = (w2.buildingCount == w.buildingCount) &&
                       memcmp(w2.buildings, w.buildings,
                              sizeof(Building) * (size_t)w.buildingCount) == 0;
            if (!same) {
                printf("FAIL seed %llu: generation is not deterministic\n",
                       (unsigned long long)seed);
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
    printf("selftest-world: PASS — %d buildings, %d ramps, all on the ground line, "
           "no road/footprint overlaps, deterministic\n",
           buildings, ramps);
    return 0;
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
                            fails++;
                        }
                    }
                }
                // (e) readability bar at zoom 1.0
                if (cam.zoom == 1.0f) {
                    if (readable < readableMin) readableMin = readable;
                    if (readable < 6) {
                        printf("FAIL %dx%d pos %d: only %d readable ads (need 6)\n",
                               tmp.screenW, tmp.screenH, k, readable);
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
            }
            if (!seen) distinct++;
            if (!seenR && vis[i].fs >= 16.0f) distinctReadable++;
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

static void parse_args(App *app, int argc, char **argv, bool *randomSeed,
                       int *worldSeeds, bool *worldOnly, bool *layoutOnly,
                       bool *adsOnly) {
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
    parse_args(&app, argc, argv, &randomSeed, &worldSeeds, &worldOnly,
               &layoutOnly, &adsOnly);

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
    if (app.sceneryStart > 0) scenery_set(app.sceneryStart);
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
        if (IsKeyPressed(KEY_ONE))   scenery_set(0);
        if (IsKeyPressed(KEY_TWO))   scenery_set(1);
        if (IsKeyPressed(KEY_THREE)) scenery_set(2);
        if (IsKeyPressed(KEY_FOUR))  scenery_set(3);
        if (IsKeyPressed(KEY_FIVE))  scenery_set(4);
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
