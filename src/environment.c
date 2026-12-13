// ---------------------------------------------------------------------------
// environment.c — time of day, weather, seasons.
//
// Everything is table-driven: each tod/weather/season is one row, the
// blended output (sky colors, neon/window emission, tint, rain/snow/fog/
// lightning) is recomputed every frame from the tables. State changes blend
// smoothly over NF_ENV_FADE seconds; the optional auto-cycle walks the day
// continuously. The CRT post pass and the neon-glow toggle live here too.
// ---------------------------------------------------------------------------
#include "environment.h"
#include "settings.h"
#include "scenery.h"

#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Data tables (add a state = add one line here)
typedef struct TodDef {
    const char *name;
    Color sky[3];       // gradient top/mid/bottom
    f32 neon, windows;  // emission multipliers
    Color tint;         // world tint overlay (alpha = strength)
} TodDef;


typedef struct WeatherDef {
    const char *name;
    f32 rain, snow, fog, lightning;
    Color tint;
} WeatherDef;


typedef struct SeasonDef {
    const char *name;
    Color tint;
    f32 winter;        // breath puffs, snow caps
} SeasonDef;



// tables, filled at runtime (nested Color initializers trip -Wmissing-braces)
static TodDef TODS[TOD_COUNT];
static WeatherDef WEATHERS[WX_COUNT];
static SeasonDef SEASONS[SE_COUNT];

static void init_tables(void) {
    // name, sky gradient (top/mid/bottom), neon, windows, tint
    TODS[TOD_DAWN].name = "DAWN";
    TODS[TOD_DAWN].sky[0] = (Color){ 30, 22, 60, 255 };
    TODS[TOD_DAWN].sky[1] = (Color){ 96, 62, 92, 255 };
    TODS[TOD_DAWN].sky[2] = (Color){ 208, 122, 88, 255 };
    TODS[TOD_DAWN].neon = 0.55f; TODS[TOD_DAWN].windows = 0.34f;
    TODS[TOD_DAWN].tint = (Color){ 255, 196, 150, 22 };

    TODS[TOD_MIDDAY].name = "MIDDAY";
    TODS[TOD_MIDDAY].sky[0] = (Color){ 66, 116, 188, 255 };
    TODS[TOD_MIDDAY].sky[1] = (Color){ 138, 178, 228, 255 };
    TODS[TOD_MIDDAY].sky[2] = (Color){ 208, 224, 234, 255 };
    TODS[TOD_MIDDAY].neon = 0.12f; TODS[TOD_MIDDAY].windows = 0.06f;
    TODS[TOD_MIDDAY].tint = (Color){ 255, 255, 255, 0 };

    TODS[TOD_DUSK].name = "DUSK";
    TODS[TOD_DUSK].sky[0] = (Color){ 40, 20, 70, 255 };
    TODS[TOD_DUSK].sky[1] = (Color){ 150, 62, 82, 255 };
    TODS[TOD_DUSK].sky[2] = (Color){ 240, 140, 72, 255 };
    TODS[TOD_DUSK].neon = 0.78f; TODS[TOD_DUSK].windows = 0.56f;
    TODS[TOD_DUSK].tint = (Color){ 255, 186, 140, 26 };

    TODS[TOD_NIGHT].name = "NIGHT";
    TODS[TOD_NIGHT].sky[0] = (Color){ 5, 5, 16, 255 };
    TODS[TOD_NIGHT].sky[1] = (Color){ 16, 12, 38, 255 };
    TODS[TOD_NIGHT].sky[2] = (Color){ 34, 16, 56, 255 };
    TODS[TOD_NIGHT].neon = 1.00f; TODS[TOD_NIGHT].windows = 1.00f;
    TODS[TOD_NIGHT].tint = (Color){ 150, 170, 255, 10 };

    // name, rain, snow, fog, lightning, tint
    WEATHERS[WX_CLEAR].name = "CLEAR";
    WEATHERS[WX_CLEAR].rain = 0.0f; WEATHERS[WX_CLEAR].snow = 0.0f;
    WEATHERS[WX_CLEAR].fog = 0.0f; WEATHERS[WX_CLEAR].lightning = 0.0f;
    WEATHERS[WX_CLEAR].tint = (Color){ 255, 255, 255, 0 };

    WEATHERS[WX_RAIN].name = "RAIN";
    WEATHERS[WX_RAIN].rain = 0.45f; WEATHERS[WX_RAIN].snow = 0.0f;
    WEATHERS[WX_RAIN].fog = 0.16f; WEATHERS[WX_RAIN].lightning = 0.0f;
    WEATHERS[WX_RAIN].tint = (Color){ 140, 160, 190, 26 };

    WEATHERS[WX_HEAVYRAIN].name = "HEAVY RAIN";
    WEATHERS[WX_HEAVYRAIN].rain = 0.92f; WEATHERS[WX_HEAVYRAIN].snow = 0.0f;
    WEATHERS[WX_HEAVYRAIN].fog = 0.30f; WEATHERS[WX_HEAVYRAIN].lightning = 0.0f;
    WEATHERS[WX_HEAVYRAIN].tint = (Color){ 118, 140, 180, 44 };

    WEATHERS[WX_ACID].name = "ACID RAIN";
    WEATHERS[WX_ACID].rain = 0.60f; WEATHERS[WX_ACID].snow = 0.0f;
    WEATHERS[WX_ACID].fog = 0.22f; WEATHERS[WX_ACID].lightning = 0.0f;
    WEATHERS[WX_ACID].tint = (Color){ 70, 255, 130, 38 };

    WEATHERS[WX_FOG].name = "FOG";
    WEATHERS[WX_FOG].rain = 0.0f; WEATHERS[WX_FOG].snow = 0.0f;
    WEATHERS[WX_FOG].fog = 0.85f; WEATHERS[WX_FOG].lightning = 0.0f;
    WEATHERS[WX_FOG].tint = (Color){ 178, 190, 205, 55 };

    WEATHERS[WX_SMOG].name = "SMOG";
    WEATHERS[WX_SMOG].rain = 0.0f; WEATHERS[WX_SMOG].snow = 0.0f;
    WEATHERS[WX_SMOG].fog = 0.55f; WEATHERS[WX_SMOG].lightning = 0.0f;
    WEATHERS[WX_SMOG].tint = (Color){ 205, 170, 90, 40 };

    WEATHERS[WX_STORM].name = "STORM";
    WEATHERS[WX_STORM].rain = 0.85f; WEATHERS[WX_STORM].snow = 0.0f;
    WEATHERS[WX_STORM].fog = 0.26f; WEATHERS[WX_STORM].lightning = 1.0f;
    WEATHERS[WX_STORM].tint = (Color){ 92, 102, 132, 46 };

    WEATHERS[WX_SNOW].name = "SNOW";
    WEATHERS[WX_SNOW].rain = 0.0f; WEATHERS[WX_SNOW].snow = 1.0f;
    WEATHERS[WX_SNOW].fog = 0.25f; WEATHERS[WX_SNOW].lightning = 0.0f;
    WEATHERS[WX_SNOW].tint = (Color){ 190, 205, 230, 40 };

    // name, tint, winter
    SEASONS[SE_SUMMER].name = "SUMMER";
    SEASONS[SE_SUMMER].tint = (Color){ 255, 255, 255, 0 };
    SEASONS[SE_SUMMER].winter = 0.0f;

    SEASONS[SE_AUTUMN].name = "AUTUMN";
    SEASONS[SE_AUTUMN].tint = (Color){ 255, 178, 96, 20 };
    SEASONS[SE_AUTUMN].winter = 0.0f;

    SEASONS[SE_WINTER].name = "WINTER";
    SEASONS[SE_WINTER].tint = (Color){ 186, 208, 255, 30 };
    SEASONS[SE_WINTER].winter = 1.0f;
}

// ---------------------------------------------------------------------------
// CRT post shader: scanlines + vignette + slight RGB shift (from a string).
static const char CRT_FS[] =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "in vec4 fragColor;\n"
    "uniform sampler2D texture0;\n"
    "uniform float uTime;\n"
    "out vec4 finalColor;\n"
    "void main() {\n"
    "    vec2 uv = fragTexCoord;\n"
    "    float shift = 0.0016 + 0.0007*sin(uTime*2.0);\n"
    "    vec3 col;\n"
    "    col.r = texture(texture0, uv + vec2(shift, 0.0)).r;\n"
    "    col.g = texture(texture0, uv).g;\n"
    "    col.b = texture(texture0, uv - vec2(shift, 0.0)).b;\n"
    "    col *= 0.87 + 0.13*sin(uv.y * 940.0);\n"
    "    vec2 d = uv - 0.5;\n"
    "    col *= 1.0 - dot(d, d) * 0.95;\n"
    "    finalColor = vec4(col, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// helpers: blend one parameter set (EnvBlend is declared in the header)

static void snap_to(EnvBlend *p, const Env *e) {
    for (int i = 0; i < 3; i++) p->sky[i] = e->sky[i];
    p->neon = e->neon; p->windows = e->windows; p->tint = e->tint;
    p->rain = e->rain; p->snow = e->snow; p->fog = e->fog;
    p->lightning = e->lightning;
}

static void compute_target(const Env *e, EnvBlend *out) {
    // tod: fixed key or interpolated along the auto cycle
    TodDef td;
    if (e->autoCycle) {
        f32 phase = e->todPhase * 4.0f;           // 0..4 across the day
        int k0 = (int)phase % TOD_COUNT;
        int k1 = (k0 + 1) % TOD_COUNT;
        f32 t = nf_smoothstep(phase - (f32)k0);
        for (int i = 0; i < 3; i++)
            td.sky[i] = nf_lerp_color(TODS[k0].sky[i], TODS[k1].sky[i], t);
        td.neon = nf_lerpf(TODS[k0].neon, TODS[k1].neon, t);
        td.windows = nf_lerpf(TODS[k0].windows, TODS[k1].windows, t);
        td.tint = nf_lerp_color(TODS[k0].tint, TODS[k1].tint, t);
    } else {
        td = TODS[e->tod];
    }
    const WeatherDef *wx = &WEATHERS[e->weather];
    const SeasonDef *se = &SEASONS[e->season];

    for (int i = 0; i < 3; i++) out->sky[i] = td.sky[i];
    out->neon = td.neon;
    out->windows = td.windows;
    // combine tint + weather + season overlays
    Color tint = td.tint;
    tint = nf_lerp_color(tint, wx->tint, 0.75f);
    tint = nf_lerp_color(tint, se->tint, 0.65f);
    out->tint = tint;
    const SceneryDef *scd = scenery_active();
    out->rain = wx->rain;
    out->snow = nf_maxf(nf_maxf(wx->snow, se->winter * 0.5f), scd->baseSnow);
    out->fog = wx->fog;
    out->lightning = wx->lightning;
}

static void apply_params(Env *e, const EnvBlend *p) {
    for (int i = 0; i < 3; i++) e->sky[i] = p->sky[i];
    e->neon = p->neon;
    e->windows = p->windows;
    e->tint = p->tint;
    e->rain = p->rain;
    e->snow = p->snow;
    e->fog = p->fog;
    e->lightning = p->lightning;
    e->winter = p->winter;
}

// ---------------------------------------------------------------------------
// v10: the state half of env_init, shared with --selftest-sim (which runs
// without a GL context and therefore cannot build the CRT shader)
void env_state_init(Env *e) {
    static bool tablesReady = false;
    if (!tablesReady) { init_tables(); tablesReady = true; }
    memset(e, 0, sizeof(*e));
    e->tod = TOD_NIGHT;
    e->weather = WX_CLEAR;
    e->season = SE_SUMMER;
    e->autoCycle = true;
    e->todPhase = 0.86f;            // start at night for the classic look
    e->todClock = e->todPhase * 24.0f;
    e->blend = 1.0f;
    e->glowOn = true;
    e->crtOn = false;
    for (int i = 0; i < NF_DISTRICT_COUNT; i++) e->districtLight[i] = 1.0f;
    e->nextBolt = 4.0f;
    e->rtW = e->rtH = 0;
}

void env_init(Env *e) {
    env_state_init(e);
    e->crtShader = LoadShaderFromMemory(NULL, CRT_FS);
    e->crtTimeLoc = GetShaderLocation(e->crtShader, "uTime");

    EnvBlend tgt;
    compute_target(e, &tgt);
    apply_params(e, &tgt);
    snap_to(&e->from, e);
}

void env_shutdown(Env *e) {
    if (e->rt.texture.id != 0) UnloadRenderTexture(e->rt);
    UnloadShader(e->crtShader);
    memset(&e->rt, 0, sizeof(e->rt));
    e->rtW = e->rtH = 0;
}

void env_set_tod(Env *e, TodId id) {
    if (id == TOD_AUTO) {
        if (!e->autoCycle) {
            // resume from the current clock position
            e->autoCycle = true;
            snap_to(&e->from, e);
            e->blend = 0.0f;
        }
        return;
    }
    e->autoCycle = false;
    e->tod = id;
    snap_to(&e->from, e);
    e->blend = 0.0f;
}

void env_set_weather(Env *e, WeatherId id) {
    e->weather = id;
    snap_to(&e->from, e);
    e->blend = 0.0f;
}

void env_set_season(Env *e, SeasonId id) {
    e->season = id;
    snap_to(&e->from, e);
    e->blend = 0.0f;
}

void env_trigger_blackout(Env *e, const World *w, const CameraState *cam) {
    if (e->blackoutT > 0.0f) return;   // one at a time
    e->blackoutDistrict = world_district_at(w, cam->x);
    e->blackoutT = 4.5f;
}

static void update_blackout(Env *e, f32 dt, f32 time) {
    for (int i = 0; i < NF_DISTRICT_COUNT; i++) e->districtLight[i] = 1.0f;
    if (e->blackoutT <= 0.0f) return;

    e->blackoutT -= dt;
    f32 elapsed = 4.5f - e->blackoutT;
    f32 light = 1.0f;
    if (elapsed < 0.5f) {
        // flickering drop-out
        u32 h = nf_hash_u32((u32)(time * 37.0f) + (u32)e->blackoutDistrict * 131);
        light = (h & 7) < 2 ? 0.15f : 1.0f - elapsed * 1.2f;
    } else if (e->blackoutT > 0.7f) {
        light = 0.03f;   // dark
    } else {
        // flickering recovery
        u32 h = nf_hash_u32((u32)(time * 41.0f) + (u32)e->blackoutDistrict * 97);
        light = (h & 7) < 3 ? 1.0f : 0.25f;
    }
    e->districtLight[e->blackoutDistrict] = light;
}

static void update_particles(Env *e, int screenW, int screenH, f32 dt, f32 time) {
    // rain
    // v10: weather intensity + particle density from settings
    f32 wxMul = nf_st_wx_intensity();
    f32 partMul = nf_st_particles();
    e->rainN = (int)(e->rain * wxMul * partMul * NF_RAIN_PARTICLES_MAX);
    if (e->rainN > NF_RAIN_PARTICLES_MAX) e->rainN = NF_RAIN_PARTICLES_MAX;
    if (e->rainN > 0 && e->rainP[0].x == 0.0f && e->rainP[0].y == 0.0f) {
        for (int i = 0; i < NF_RAIN_PARTICLES_MAX; i++) {
            e->rainP[i].x = (f32)(nf_hash_u32((u32)i * 2654435761u) % (u32)screenW);
            e->rainP[i].y = (f32)(nf_hash_u32((u32)i * 2246822519u) % (u32)screenH);
        }
    }
    for (int i = 0; i < e->rainN; i++) {
        e->rainP[i].y += (620.0f + (i % 7) * 26.0f) * dt * (0.5f + e->rain * 0.6f);
        e->rainP[i].x -= 140.0f * dt;
        if (e->rainP[i].y > screenH + 10.0f) {
            e->rainP[i].y = -10.0f;
            e->rainP[i].x = (f32)(nf_hash_u32((u32)i * 7919u + (u32)e->rainP[i].y) % (u32)screenW);
        }
        if (e->rainP[i].x < -10.0f) e->rainP[i].x = (f32)screenW + 10.0f;
    }

    // snow (or foundry embers, which reuse this pool drifting upward)
    e->snowN = (int)(e->snow * NF_SNOW_PARTICLES_MAX);
    if (e->snowN > NF_SNOW_PARTICLES_MAX) e->snowN = NF_SNOW_PARTICLES_MAX;
    if (e->snowN > 0 && e->snowP[0].x == 0.0f && e->snowP[0].y == 0.0f) {
        for (int i = 0; i < NF_SNOW_PARTICLES_MAX; i++) {
            e->snowP[i].x = (f32)(nf_hash_u32((u32)i * 40503u) % (u32)screenW);
            e->snowP[i].y = (f32)(nf_hash_u32((u32)i * 1013904223u) % (u32)screenH);
        }
    }
    bool embers = scenery_active()->embers;
    for (int i = 0; i < e->snowN; i++) {
        if (embers) {
            e->snowP[i].y -= (46.0f + (i % 5) * 14.0f) * dt;
            e->snowP[i].x += sinf(time * 1.1f + (f32)i) * 30.0f * dt;
        } else {
        e->snowP[i].y += (34.0f + (i % 5) * 12.0f) * dt;
        e->snowP[i].x += sinf(time * 0.7f + (f32)i) * 26.0f * dt;
        }
        if (e->snowP[i].y > screenH + 10.0f) {
            e->snowP[i].y = -10.0f;
            e->snowP[i].x = (f32)(nf_hash_u32((u32)i * 2246822519u) % (u32)screenW);
        }
        if (e->snowP[i].x < -10.0f) e->snowP[i].x = (f32)screenW + 10.0f;
        if (e->snowP[i].x > screenW + 10.0f) e->snowP[i].x = -10.0f;
    }

    // lightning
    if (e->lightning > 0.05f) {
        e->nextBolt -= dt;
        if (e->nextBolt <= 0.0f) {
            e->boltT = 1.0f;
            e->nextBolt = 2.0f + (f32)(nf_hash_u32((u32)(time * 1000.0f)) % 70) * 0.1f;
        }
    }
    if (e->boltT > 0.0f) e->boltT = nf_maxf(0.0f, e->boltT - dt * 3.4f);
}

void env_update(Env *e, const World *w, const CameraState *cam, int screenW, int screenH, f32 dt, f32 time) {
    (void)w; (void)cam;
    // auto-cycle the clock
    if (e->autoCycle) {
        // v10: TOD cycle speed from settings (0 = frozen auto cycle)
        f32 todSpd = nf_st_tod_speed();
        if (todSpd > 0.0f) e->todPhase += dt * todSpd / NF_TOD_CYCLE_SECONDS;
        if (e->todPhase >= 1.0f) e->todPhase -= 1.0f;
        e->todClock = e->todPhase * 24.0f;
    }

    // blend toward the (possibly continuously moving) target
    EnvBlend tgt;
    compute_target(e, &tgt);
    e->blend = nf_minf(1.0f, e->blend + dt / NF_ENV_FADE);
    f32 t = nf_smoothstep(e->blend);
    EnvBlend out;
    for (int i = 0; i < 3; i++)
        out.sky[i] = nf_lerp_color(e->from.sky[i], tgt.sky[i], t);
    out.neon = nf_lerpf(e->from.neon, tgt.neon, t);
    out.windows = nf_lerpf(e->from.windows, tgt.windows, t);
    out.tint = nf_lerp_color(e->from.tint, tgt.tint, t);
    out.rain = nf_lerpf(e->from.rain, tgt.rain, t);
    out.snow = nf_lerpf(e->from.snow, tgt.snow, t);
    out.fog = nf_lerpf(e->from.fog, tgt.fog, t);
    out.lightning = nf_lerpf(e->from.lightning, tgt.lightning, t);
    out.winter = tgt.winter;   // season flag, no lerp
    apply_params(e, &out);
    // once fully blended with a static target, resync `from` so the next
    // auto-cycle step continues smoothly
    if (e->blend >= 1.0f) snap_to(&e->from, e);

    update_blackout(e, dt, time);
    update_particles(e, screenW, screenH, dt, time);
}

void env_cycle_tod(Env *e) {
    e->autoCycle = true;
    snap_to(&e->from, e);
    e->blend = 0.0f;
}

// ---------------------------------------------------------------------------
// Screen-space overlays (drawn after the world, before the HUD).
void env_draw_overlays(const Env *e, int screenW, int screenH, f32 time) {
    // fog/smog: thin bands that concentrate toward the street (depth), NOT a
    // uniform grey wash — aerial perspective in the layers does the work now
    if (e->fog > 0.02f) {
        Color fc = nf_fade(e->tint, (u8)(58 * e->fog));
        for (int i = 0; i < 4; i++) {
            f32 bandY = screenH * (0.52f + i * 0.12f);
            DrawRectangle(0, (int)bandY, screenW, screenH / 9 + 1,
                          nf_fade(fc, (u8)(58 - i * 9)));
        }
        DrawRectangle(0, 0, screenW, screenH,
                      nf_fade(e->tint, (u8)(20 * e->fog)));
    } else if (e->tint.a > 0) {
        DrawRectangle(0, 0, screenW, screenH, e->tint);
    }

    // rain: bright slanted streaks; acid rain is green and sizzles on impact
    if (e->rainN > 0) {
        bool acid = e->weather == WX_ACID;
        Color rc = acid ? (Color){ 120, 255, 160, 190 } : (Color){ 175, 195, 225, 160 };
        for (int i = 0; i < e->rainN; i++) {
            DrawLineEx((Vector2){ e->rainP[i].x, e->rainP[i].y },
                       (Vector2){ e->rainP[i].x + 8.0f, e->rainP[i].y + 16.0f },
                       2.0f, rc);
        }
        // sizzle sparks where rain hits the street
        if (acid) {
            for (int i = 0; i < 24; i++) {
                u32 h = nf_hash_u32((u32)i * 31 + (u32)(time * 22.0f));
                if ((h & 3) == 0)
                    DrawRectangle((int)(e->rainP[h % (u32)e->rainN].x),
                                  (int)(e->rainP[h % (u32)e->rainN].y),
                                  2, 2, (Color){ 190, 255, 210, 220 });
            }
        }
    }

    // snow: opaque 2x2 flakes so they read at any window size
    // (in the TOXIC FOUNDRY the same pool renders as rising embers)
    if (e->snowN > 0) {
        if (scenery_active()->embers) {
            for (int i = 0; i < e->snowN; i++) {
                u32 hsh = nf_hash_u32((u32)i * 31u + (u32)(time * 9.0f));
                u8 a = 120 + (u8)(hsh & 127);
                DrawRectangle((int)e->snowP[i].x, (int)e->snowP[i].y, 2, 2,
                              (Color){ 255, 150 + (hsh >> 8) % 60, 40, a });
            }
        } else {
            Color sc = { 238, 242, 252, 255 };
            for (int i = 0; i < e->snowN; i++)
                DrawRectangle((int)e->snowP[i].x, (int)e->snowP[i].y, 2, 2, sc);
        }
    }

    // lightning flash (double-strike envelope) on top of everything
    if (e->boltT > 0.0f) {
        f32 a = e->boltT > 0.75f ? 1.0f
              : e->boltT > 0.55f ? 0.15f
              : e->boltT * 0.8f;
        DrawRectangle(0, 0, screenW, screenH,
                      (Color){ 235, 240, 255, (u8)(150 * a) });
    }
    (void)time;
}

const char *env_tod_name(Env *e) {
    return e->autoCycle ? "AUTO" : TODS[e->tod].name;
}
const char *env_weather_name(const Env *e) { return WEATHERS[e->weather].name; }
const char *env_season_name(const Env *e) { return SEASONS[e->season].name; }
