// ---------------------------------------------------------------------------
// config.h — every tuning knob of Neonfall in one place.
// All sizes in world pixels unless stated otherwise.
// ---------------------------------------------------------------------------
#ifndef NF_CONFIG_H
#define NF_CONFIG_H

#include "raylib.h"   // Color lives here; config.h is included first everywhere

// Neonfall requires raylib 6.2 or newer.
#if RAYLIB_VERSION_MAJOR < 6 || (RAYLIB_VERSION_MAJOR == 6 && RAYLIB_VERSION_MINOR < 2)
#error "Neonfall requires raylib 6.2 or newer"
#endif

// ------------------------------------------------------------------ identity
#define NF_VERSION      "1.0.0"
#define NF_TITLE        "NEONFALL // ambient city diorama"
#define NF_ORG          "Faded Dream Project"

// ------------------------------------------------------------------ window
#define NF_WINDOW_W             1280
#define NF_WINDOW_H             720
#define NF_TARGET_FPS           60

// ------------------------------------------------------------------ world
// The world is a wide scrollable strip. Raise these freely — generation cost
// is linear at startup, per-frame cost depends only on the visible area.
#define NF_WORLD_W              60000.0f
#define NF_WORLD_H              6000.0f

// Vertical layout (world y grows downward; ground is near the bottom).
// The street is a layered cross-section: sidewalk surface at NF_Y_STREET
// (people's feet), concrete plates, curb, asphalt for the cars, and below
// everything soil/rock with pipes and tunnels down to the world bottom.
#define NF_Y_SKYLANE_HOVER      1250.0f   // hover-car sky lane
#define NF_Y_HIGHWAY_TOP        3250.0f   // upper elevated highway deck
#define NF_Y_HIGHWAY_MID        4250.0f   // lower elevated highway deck
#define NF_Y_STREET            (NF_WORLD_H - 560.0f)  // sidewalk surface line
#define NF_SIDEWALK_H            16.0f   // concrete sidewalk plates
#define NF_CURB_H                 6.0f   // curb between sidewalk and asphalt
#define NF_ASPHALT_H            108.0f   // road surface below the curb
#define NF_ASPHALT_Y            (NF_Y_STREET + NF_SIDEWALK_H + NF_CURB_H)
#define NF_SOIL_Y               (NF_ASPHALT_Y + NF_ASPHALT_H)  // rock starts
#define NF_STREET_THICK         (NF_SIDEWALK_H + NF_CURB_H + NF_ASPHALT_H)
#define NF_Y_BUILD_BASE         (NF_Y_STREET)        // building baseline

// ------------------------------------------------------------------ ad bands
// Vertical sign bands near the street, deliberately separated so ads can
// NEVER overlap (see billboards.c and --selftest-layout):
//   * facade ads (LED walls, banners, holo) live ABOVE NF_SIGN_FACADE_BOTTOM
//   * lamp flags / sidewalk posters: [NF_SIGN_LAMP_TOP, NF_SIGN_LAMP_BOT]
//   * awning strip signs:            [NF_SIGN_AWNING_TOP, NF_SIGN_AWNING_BOT]
//   * street-level shop signs:       [NF_SIGN_STREET_TOP, NF_SIGN_STREET_BOT]
// The gaps between bands are >= 16px (the layout test inflates by 8px each).
#define NF_SIGN_FACADE_BOTTOM   (NF_Y_STREET - 348.0f)
#define NF_SIGN_LAMP_TOP        (NF_Y_STREET - 330.0f)
#define NF_SIGN_LAMP_BOT        (NF_Y_STREET - 200.0f)
#define NF_SIGN_AWNING_TOP      (NF_Y_STREET - 184.0f)
#define NF_SIGN_AWNING_BOT      (NF_Y_STREET - 116.0f)
#define NF_SIGN_STREET_TOP      (NF_Y_STREET - 88.0f)
#define NF_SIGN_STREET_BOT      (NF_Y_STREET - 26.0f)

// ------------------------------------------------------------------ seed
// The default launch world is FIXED so every player sees the same city.
// Chosen by looking at candidate seeds at 1920x1080 (see CONTINUATION.md).
// `--seed N` overrides, `--random` picks a fresh seed per launch.
#define NF_DEFAULT_SEED         9001ULL

// ------------------------------------------------------------------ districts
#define NF_DISTRICT_COUNT       12       // number of districts across the world
#define NF_DISTRICT_MIN_WIDTH   3200.0f

// ------------------------------------------------------------------ parallax
// Depth factors for each layer (1.0 = main street layer).
#define NF_PARALLAX_SKYLINE     0.10f
#define NF_PARALLAX_DISTANT    0.25f
#define NF_PARALLAX_MID         0.50f
#define NF_PARALLAX_MAIN       1.00f
#define NF_PARALLAX_FOREGROUND 1.35f

// ------------------------------------------------------------------ camera
#define NF_ZOOM_MIN             0.35f
#define NF_ZOOM_MAX             2.50f
#define NF_ZOOM_DEFAULT         1.00f
#define NF_ZOOM_WHEEL_FACTOR    1.16f   // per wheel notch
#define NF_ZOOM_SMOOTH          9.0f    // exp. approach rate (1/s)

// Edge / corner auto-scroll: engages only within the margin of a screen
// border, speed ramps smoothly to full at the very edge. The whole middle of
// the screen is a dead zone.
#define NF_EDGE_MARGIN          170.0f  // px from the border where it engages
#define NF_EDGE_MAX_SPEED       2600.0f // world px / s at the very edge
#define NF_EDGE_ACCEL           5.5f    // how quickly scroll speed ramps in
#define NF_KEY_PAN_SPEED        2400.0f // WASD / arrows, world px / s
#define NF_CAM_DAMP             6.0f    // general velocity smoothing (1/s)

// ------------------------------------------------------------------ buildings
#define NF_BLDG_MIN_W           170.0f
#define NF_BLDG_MAX_W           520.0f
#define NF_BLDG_MIN_H           320.0f
#define NF_BLDG_MAX_H           1800.0f
#define NF_BLDG_GAP_MIN         18.0f
#define NF_BLDG_GAP_MAX         90.0f
#define NF_BLDG_WINDOW_CELL     14.0f   // window grid cell size
#define NF_BLDG_WINDOW_LIT      0.38f   // fraction of windows lit at night
#define NF_MEGATOWER_CHANCE     0.05f   // per building (plus 1 forced per district)
#define NF_MEGA_MIN_H           2000.0f
#define NF_MEGA_MAX_H           2700.0f

// ------------------------------------------------------------------ traffic
#define NF_CARS_MAX             700     // active car pool (all levels)
#define NF_CAR_SPAWN_MARGIN     2600.0f // spawn/despawn range beyond the viewport
#define NF_CAR_MIN_GAP          26.0f  // bumper gap kept behind the car ahead
#define NF_HOVER_CARS           110     // share of the pool on the sky lane
#define NF_TRAFFIC_LANES_PER_DIR 2      // ground street lanes per direction

// ------------------------------------------------------------------ people
#define NF_PEOPLE_MAX           520     // active pedestrian pool
#define NF_PEOPLE_MARGIN        1700.0f // simulation range beyond the viewport
#define NF_PERSON_MIN_H          9.0f   // px tall
#define NF_PERSON_MAX_H         17.0f

// ------------------------------------------------------------------ environment
#define NF_ENV_FADE             1.6f   // seconds for toggle blends
#define NF_TOD_CYCLE_SECONDS    300.0f // full dawn->midday->dusk->night->dawn
#define NF_RAIN_PARTICLES_MAX   460
#define NF_SNOW_PARTICLES_MAX   520

// Foreground (closest) layer cap: every street prop must stay within this
// many world px of the street line — nothing in the near layer may cross the
// sky (see --selftest-layout).
#define NF_FG_MAX_HEIGHT        150.0f

// ------------------------------------------------------------------ hud
#define NF_HUD_COLOR_CYAN       ((Color){ 90, 240, 255, 255 })
#define NF_HUD_COLOR_MAGENTA    ((Color){ 255, 60, 180, 255 })
#define NF_HUD_COLOR_YELLOW     ((Color){ 255, 220, 80, 255 })

// ------------------------------------------------------------------ misc
#define NF_STRING_MAX           96      // max string buffer in structs

#endif // NF_CONFIG_H
