// ---------------------------------------------------------------------------
// corps.c — corporation table + procedural logos.
// ---------------------------------------------------------------------------
#include "corps.h"

#include "raylib.h"

#include <stdio.h>
#include <string.h>

static const Corp CORP_TABLE[NF_CORP_COUNT] = {
    [CORP_AEGIS] = {
        "AEGIS DYNAMICS", "defence / aero",
        { 64, 224, 255, 255 }, { 120, 160, 190, 255 }, { 230, 245, 255, 255 },
        LOGO_SHIELD,
    },
    [CORP_HEXASOLAR] = {
        "HEXASOLAR", "fusion energy",
        { 255, 176, 32, 255 }, { 130, 120, 70, 255 }, { 255, 235, 180, 255 },
        LOGO_HEX,
    },
    [CORP_KURINOWA] = {
        "KURINOWA HEAVY IND.", "construction",
        { 255, 72, 72, 255 }, { 120, 80, 80, 255 }, { 255, 220, 210, 255 },
        LOGO_GATE,
    },
    [CORP_MERIDIAN] = {
        "MERIDIAN FLUX", "power grid",
        { 255, 238, 96, 255 }, { 140, 130, 60, 255 }, { 255, 250, 210, 255 },
        LOGO_PULSE,
    },
    [CORP_NYX] = {
        "NYX BIOFORMS", "gene-tailoring",
        { 214, 96, 255, 255 }, { 110, 90, 130, 255 }, { 245, 225, 255, 255 },
        LOGO_EYE,
    },
    [CORP_OBSIDIAN] = {
        "OBSIDIAN ORBITAL", "orbital lift",
        { 70, 130, 255, 255 }, { 90, 110, 150, 255 }, { 210, 230, 255, 255 },
        LOGO_ORBIT,
    },
    [CORP_PULSECODE] = {
        "PULSECODE", "AI wetware",
        { 110, 255, 176, 255 }, { 90, 130, 120, 255 }, { 225, 255, 240, 255 },
        LOGO_WAVE,
    },
    [CORP_VERDANT] = {
        "VERDANT SYSTEMS", "vertical farms",
        { 110, 255, 110, 255 }, { 100, 130, 95, 255 }, { 230, 255, 230, 255 },
        LOGO_LEAF,
    },
};

const Corp *corps_get(int id) {
    return &CORP_TABLE[id < 0 || id >= NF_CORP_COUNT ? 0 : id];
}

// ---------------------------------------------------------------------------
// Headline templates for the ambient news ticker. Fillers: {corp} {corp2}
// {product} {n} {updown}. The rivalry is narrative only.
static const char *HEADLINES[] = {
    "{corp} unveils next-gen {product} in {n}B credit launch",
    "PRICE WAR: {corp} undercuts {corp2} on {product} line",
    "{corp} stock {updown} after quarterly report",
    "MERGER TALKS: {corp} and {corp2} deny everything",
    "{corp2} recalls {product} fleet over firmware glitch",
    "{corp} announces {n}B credit vertical farm in {corp2} district",
    "ANALYSTS: {corp} {updown} as {corp2} gains market share",
    "{corp} tower wins neon design award, {corp2} fumes",
    "GRID FAILURE: {corp} restores power to {n}k residents",
    "{corp2} sues {corp} over patent on {product}",
    "{corp} CEO promises the {product} of tomorrow, today",
    "SHORTAGE: {product} supplies dwindle as {corp} hoards stock",
    "{corp} denies rumors of secret {product} lab in {corp2} ward",
    "{n}B credit contract: {corp} picked over {corp2} for city retrofit",
};
#define HEADLINE_COUNT ((int)(sizeof(HEADLINES) / sizeof(HEADLINES[0])))

static const char *PRODUCTS[] = {
    "cortical stack", "hover-fleet", "synth-liver", "neon coolant",
    "gene-tweaked rice", "civic drones", "memory plex", "orbital lift",
    "data-shrine", "rain filtration", "prosthetic spine", "holo-ads",
};
#define PRODUCT_COUNT ((int)(sizeof(PRODUCTS) / sizeof(PRODUCTS[0])))

void corps_next_headline(Rng *r, char *out, int n) {
    if (n <= 0) return;
    const char *tpl = HEADLINES[rng_u32(r, 0, (u32)HEADLINE_COUNT - 1)];
    int a = (int)rng_u32(r, 0, NF_CORP_COUNT - 1);
    int b = (int)rng_u32(r, 0, NF_CORP_COUNT - 1);
    if (b == a) b = (a + 1) % NF_CORP_COUNT;
    const char *corp1 = CORP_TABLE[a].name;
    const char *corp2 = CORP_TABLE[b].name;
    const char *prod = PRODUCTS[rng_u32(r, 0, (u32)PRODUCT_COUNT - 1)];
    char nb[8];
    snprintf(nb, sizeof(nb), "%u", rng_u32(r, 2, 48));
    const char *ud = rng_chance(r, 0.5f) ? "up 3.2%" : "down 1.8%";

    int o = 0;
    for (const char *p = tpl; *p && o < n - 1; p++) {
        if (*p != '{') { out[o++] = *p; continue; }
        const char *end = strchr(p, '}');
        if (!end) break;
        size_t len = (size_t)(end - p - 1);
        const char *sub = "";
        if (len == 4 && strncmp(p + 1, "corp", 4) == 0) sub = corp1;
        else if (len == 5 && strncmp(p + 1, "corp2", 5) == 0) sub = corp2;
        else if (len == 7 && strncmp(p + 1, "product", 7) == 0) sub = prod;
        else if (len == 1 && p[1] == 'n') sub = nb;
        else if (len == 6 && strncmp(p + 1, "updown", 6) == 0) sub = ud;
        while (*sub && o < n - 1) out[o++] = *sub++;
        p = end;
    }
    out[o] = '\0';
}

void corps_draw_logo(int id, f32 x, f32 y, f32 size, Color tint, f32 glow,
                     f32 z) {
    (void)glow;
    const Corp *c = corps_get(id);
    Color col = tint.a > 0 ? tint : c->primary;
    f32 s = size * 0.5f;   // half-size
    // v9: line thickness scales with zoom (was a constant 2 screen px — the
    // logo's outline weight changed relative to its panel across zooms)
    f32 lw = nf_maxf(1.0f, 2.0f * z);

    switch (c->logoKind) {
    case LOGO_SHIELD: {
        // shield outline + chevron
        Vector2 pts[6] = {
            { x - s, y - s * 0.8f }, { x, y - s }, { x + s, y - s * 0.8f },
            { x + s, y - s * 0.1f }, { x, y + s }, { x - s, y - s * 0.1f },
        };
        DrawLineStrip(pts, 6, col);
        DrawLineEx((Vector2){ x - s * 0.4f, y + s * 0.45f },
                   (Vector2){ x, y - s * 0.35f }, lw, col);
        DrawLineEx((Vector2){ x, y - s * 0.35f },
                   (Vector2){ x + s * 0.4f, y + s * 0.45f }, lw, col);
        DrawLineEx((Vector2){ x - s * 0.4f, y + s * 0.1f },
                   (Vector2){ x + s * 0.4f, y + s * 0.1f }, lw, col);
        break;
    }
    case LOGO_HEX: {
        // hexagon + inner sun disc
        Vector2 pts[6];
        for (int i = 0; i < 6; i++) {
            f32 a = i * (PI / 3.0f) - PI / 6.0f;
            pts[i] = (Vector2){ x + cosf(a) * s, y + sinf(a) * s };
        }
        DrawLineStrip(pts, 6, col);
        DrawLineEx(pts[0], pts[5], lw, col);
        DrawCircleLines((int)x, (int)y, s * 0.35f, col);
        DrawPixel((int)x, (int)y, col);
        break;
    }
    case LOGO_GATE: {
        // torii-style gate + rising bar
        DrawLineEx((Vector2){ x - s, y - s * 0.7f }, (Vector2){ x + s, y - s * 0.7f }, 3.0f, col);
        DrawLineEx((Vector2){ x - s * 0.75f, y - s }, (Vector2){ x - s * 0.75f, y + s }, lw, col);
        DrawLineEx((Vector2){ x + s * 0.75f, y - s }, (Vector2){ x + s * 0.75f, y + s }, lw, col);
        DrawLineEx((Vector2){ x - s * 0.55f, y - s * 0.25f }, (Vector2){ x + s * 0.55f, y - s * 0.25f }, lw, col);
        DrawLineEx((Vector2){ x - s * 0.2f, y + s * 0.9f }, (Vector2){ x + s * 0.2f, y + s * 0.9f }, 3.0f, col);
        break;
    }
    case LOGO_PULSE: {
        // pulse / power line
        DrawCircleLines((int)x, (int)y, s, col);
        Vector2 pts[7] = {
            { x - s, y }, { x - s * 0.45f, y }, { x - s * 0.25f, y - s * 0.75f },
            { x, y + s * 0.75f }, { x + s * 0.25f, y - s * 0.4f },
            { x + s * 0.45f, y }, { x + s, y },
        };
        DrawLineStrip(pts, 7, col);
        break;
    }
    case LOGO_EYE: {
        // eye with a slit pupil
        Vector2 pts[9];
        for (int i = 0; i <= 8; i++) {
            f32 t = (f32)i / 8.0f;
            pts[i] = (Vector2){ x + (t * 2 - 1) * s, y - sinf(t * PI) * s * 0.6f };
        }
        DrawLineStrip(pts, 9, col);
        for (int i = 0; i <= 8; i++) {
            f32 t = (f32)i / 8.0f;
            Vector2 p = { x + (t * 2 - 1) * s, y + sinf(t * PI) * s * 0.6f };
            DrawLineEx(pts[i], p, 1.0f, nf_fade(col, 90));
        }
        DrawLineEx((Vector2){ x, y - s * 0.35f }, (Vector2){ x, y + s * 0.35f }, 2.5f, col);
        break;
    }
    case LOGO_ORBIT: {
        // planet + orbit ellipse
        DrawCircleLines((int)x, (int)y, s * 0.4f, col);
        DrawPixel((int)x, (int)y, col);
        Vector2 pts[25];
        for (int i = 0; i < 25; i++) {
            f32 a = (f32)i / 24.0f * PI * 2.0f;
            pts[i] = (Vector2){ x + cosf(a) * s, y + sinf(a) * s * 0.38f };
        }
        DrawLineStrip(pts, 25, col);
        DrawPixel((int)(x + s * 0.86f), (int)(y - s * 0.31f), col);
        break;
    }
    case LOGO_WAVE: {
        // square wave
        Vector2 pts[9] = {
            { x - s, y + s * 0.5f }, { x - s * 0.7f, y + s * 0.5f }, { x - s * 0.7f, y - s * 0.5f },
            { x - s * 0.25f, y - s * 0.5f }, { x - s * 0.25f, y + s * 0.5f },
            { x + s * 0.25f, y + s * 0.5f }, { x + s * 0.25f, y - s * 0.5f },
            { x + s * 0.7f, y - s * 0.5f }, { x + s, y - s * 0.5f },
        };
        DrawLineStrip(pts, 9, col);
        break;
    }
    case LOGO_LEAF: {
        // leaf outline + circuit vein
        Vector2 pts[13];
        for (int i = 0; i <= 12; i++) {
            f32 t = (f32)i / 12.0f * PI;
            pts[i] = (Vector2){ x + cosf(t) * s, y - sinf(t) * s };
        }
        DrawLineStrip(pts, 13, col);
        DrawLineEx((Vector2){ x, y + s }, (Vector2){ x, y - s * 0.6f }, lw, col);
        for (int i = 1; i <= 3; i++) {
            f32 yy = y + s - (s * 1.6f) * (f32)i / 4.0f;
            DrawLineEx((Vector2){ x - s * 0.35f, yy }, (Vector2){ x + s * 0.35f, yy }, 1.0f, nf_fade(col, 160));
        }
        break;
    }
    }
}
