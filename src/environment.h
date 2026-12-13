// ---------------------------------------------------------------------------
// environment.h — time of day, weather, seasons; smooth blending, particles,
// blackout. Data-driven: every state is a table entry, new ones are one line.
// ---------------------------------------------------------------------------
#ifndef NF_ENVIRONMENT_H
#define NF_ENVIRONMENT_H

#include "camera.h"
#include "util.h"
#include "world.h"

typedef enum { TOD_DAWN = 0, TOD_MIDDAY, TOD_DUSK, TOD_NIGHT, TOD_COUNT, TOD_AUTO } TodId;
typedef enum { WX_CLEAR = 0, WX_RAIN, WX_HEAVYRAIN, WX_ACID, WX_FOG, WX_SMOG, WX_STORM, WX_SNOW, WX_COUNT } WeatherId;
typedef enum { SE_SUMMER = 0, SE_AUTUMN, SE_WINTER, SE_COUNT } SeasonId;

// one full set of environment parameters (used for blend snapshots)
typedef struct EnvBlend {
    Color sky[3];
    f32 neon, windows;
    Color tint;
    f32 rain, snow, fog, lightning, winter;
} EnvBlend;

typedef struct Env {
    // current requested state
    TodId tod;              // TOD_AUTO = cycle through the day
    WeatherId weather;
    SeasonId season;
    bool autoCycle;

    // blended output (what renderers read)
    Color sky[3];           // gradient top / mid / bottom
    f32 neon;               // neon emission 0..1.4
    f32 windows;            // window emission 0..1
    Color tint;             // world tint
    f32 rain, snow, fog, lightning;
    f32 winter;                // winter season factor (breath puffs, snow caps)

    f32 todPhase;           // 0..1 through the 4 keys when auto-cycling
    f32 todClock;           // in-world time of day in hours 0..24

    // blend state: snapshot the current output when the target changes,
    // then interpolate toward the (recomputed each frame) target
    f32 blend;              // 0..1 progress toward the target
    struct EnvBlend from;

    // particles (screen-space pools, no allocation)
    Vector2 rainP[NF_RAIN_PARTICLES_MAX];
    Vector2 snowP[NF_SNOW_PARTICLES_MAX];
    int rainN, snowN;

    // lightning
    f32 boltT;              // > 0 while a flash animates
    f32 nextBolt;

    // blackout: per-district emission multiplier (1 = normal)
    f32 districtLight[NF_DISTRICT_COUNT];
    f32 blackoutT;          // remaining seconds
    int blackoutDistrict;

    // presentation toggles
    bool glowOn;              // additive neon halos (not multipass bloom)
    bool crtOn;               // CRT post shader
    Shader crtShader;
    int crtTimeLoc;
    RenderTexture2D rt;   // world render target for the CRT pass
    int rtW, rtH;
} Env;

void env_init(Env *e);
void env_state_init(Env *e);   // v10: no-GL half of env_init (headless gates)
void env_shutdown(Env *e);   // unload shader + render texture
void env_update(Env *e, const World *w, const CameraState *cam, int screenW, int screenH, f32 dt, f32 time);
void env_cycle_tod(Env *e);            // advance phase by dt (auto cycle)

// state setters (each starts a smooth blend)
void env_set_tod(Env *e, TodId id);   // TOD_AUTO toggles the auto cycle
void env_set_weather(Env *e, WeatherId id);
void env_set_season(Env *e, SeasonId id);
void env_trigger_blackout(Env *e, const World *w, const CameraState *cam);

// screen-space overlays: rain, snow, fog tint, lightning flash, scanlines
void env_draw_overlays(const Env *e, int screenW, int screenH, f32 time);

const char *env_tod_name(Env *e);
const char *env_weather_name(const Env *e);
const char *env_season_name(const Env *e);

#endif // NF_ENVIRONMENT_H
