// ---------------------------------------------------------------------------
// adcopy.c — 174 full ad messages (8 corporate voices + citywide independents)
// and 40 stacked-slogan banners. All copy original, fictional, satirical.
//
// Pool mechanics: per district, the lines of the district's corp plus the
// citywide independents are shuffled with a seed+district hash and served
// round-robin. A line repeats only after the whole pool cycled (the dedupe
// rule). Pickers that must fit a pixel width skip non-fitting entries without
// consuming them, so a narrow panel never burns the pool.
// ---------------------------------------------------------------------------
#include "adcopy.h"
#include "corps.h"
#include "font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// The copy. corp 8 = independent shops (brand inside the line, " // " style).
static const AdMessage MESSAGES[] = {
    // --- AEGIS DYNAMICS (defence/aero: calm, menacing confidence) ---------
    { 0, "Peace through superiority. Terms classified." },
    { 0, "Your taxes, our drones. You're welcome." },
    { 0, "Family bunkers 40% off this quarter only." },
    { 0, "SKYSHIELD v9: now with less leaking." },
    { 0, "Danger is a foreign concept. We keep it foreign." },
    { 0, "Trust the perimeter. The perimeter trusts no one." },
    { 0, "Safety is a subscription. Renew yours today." },
    { 0, "Lock in. Lock down. Sleep well, citizen." },
    { 0, "Our beacons watch you back. And front. And sides." },
    { 0, "Protecting this skyline since The Incident." },
    { 0, "Civilian-grade courage, now in stores." },
    { 0, "Two walls enter. One AEGIS wall leaves." },
    { 0, "Insurance-rated up to a Class-4 Tuesday." },
    { 0, "Deterrence in three designer finishes." },
    { 0, "Our missiles miss nothing except deadlines." },
    { 0, "Be the envy of your bunker block." },
    { 0, "Fences so good your neighbors stay curious." },
    { 0, "Preemptive comfort for the modern family." },
    { 0, "War never looked this well engineered." },
    { 0, "Home-defense drones with loyalty firmware." },
    // --- HEXASOLAR (fusion energy: sun-baked optimism) ---------------------
    { 1, "Sun in a can. Twelve million suns served." },
    { 1, "Fusion: almost safe for over a decade now." },
    { 1, "Power outage? That sounds like a you problem." },
    { 1, "Our star never calls in sick. Ever." },
    { 1, "Plasma, but friendly. Mostly friendly." },
    { 1, "Glow up your grid this season." },
    { 1, "Tan while you sleep. Results not typical." },
    { 1, "Free light. Terms, cords and fees apply." },
    { 1, "Twelve million megawatts of pure smug." },
    { 1, "The warm kind of danger, bottled since 2088." },
    { 1, "Cheaper than candles. Brighter than regret." },
    { 1, "Ask your landlord about the sun today." },
    { 1, "Zero emissions. Some exceptions. Few." },
    { 1, "We bottle noon so you can skip morning." },
    { 1, "Solar? Adorable. We do the adult version." },
    { 1, "Blackouts are a lifestyle. Not ours, though." },
    { 1, "One can of sun heats a block for a week." },
    { 1, "Our reactors only hum old classics." },
    { 1, "Sunlight now in bulk family packs." },
    { 1, "Refuel your home with a wink of plasma." },
    // --- KURINOWA HEAVY INDUSTRIES (construction: stoic, brutal) -----------
    { 2, "We pour. You endure. Everyone profits." },
    { 2, "Cranes that outlive your grandchildren." },
    { 2, "Megastructure or bust. Mostly megastructure." },
    { 2, "Concrete is honesty. Steel is a promise." },
    { 2, "Rebar in your heart since 2077." },
    { 2, "Built to outlast the lease. And you." },
    { 2, "We held up the sky again. You're welcome." },
    { 2, "Foundations deeper than your regrets." },
    { 2, "Safety meeting cancelled. Again. Forever." },
    { 2, "Big things. Few questions. Fewer refunds." },
    { 2, "If it stands, we poured it. Ask no more." },
    { 2, "Load-bearing opinions since the Collapse." },
    { 2, "Our bridges have moods. All of them: solid." },
    { 2, "Warranty: one geological epoch, standard." },
    { 2, "We build it twice as heavy, just in case." },
    { 2, "Rust is just our buildings blushing." },
    { 2, "Every crack tells a story. Ours: tenacity." },
    { 2, "Certified to hold. Sworn to never drop." },
    { 2, "The skyline was a group project. We graded it." },
    { 2, "Buy concrete. Buy peace. Buy Kurinowa." },
    // --- MERIDIAN FLUX (power grid: chirpy, passive-aggressive billing) ----
    { 3, "Watts happening? Your bill knows." },
    { 3, "Pay up, light up. Simple as that." },
    { 3, "Brownouts build character, citizen." },
    { 3, "The grid remembers who paid late." },
    { 3, "Volts before feelings. Always." },
    { 3, "Your appliances miss us. Pay them a visit." },
    { 3, "That's power, folks. Flux yeah!" },
    { 3, "Late fee? That's just static, friend." },
    { 3, "Cutting costs, never cables. Mostly." },
    { 3, "Shockingly reliable. Billing-wise." },
    { 3, "Nightly rates: our dreams, your problem." },
    { 3, "Energy freedom for only 89 CR a month." },
    { 3, "We put the charge in overcharge." },
    { 3, "Surge pricing? We prefer weather gifts." },
    { 3, "Your meter tweets now. It's chatty." },
    { 3, "One grid under Flux, divisible by fees." },
    { 3, "Reconnect fee waived if you smile." },
    { 3, "Power to the people with form 7-B." },
    { 3, "Our lines hum your favorite billing anthem." },
    { 3, "Try candlelight. Then call us. We'll wait." },
    // --- NYX BIOFORMS (gene-tailoring: seductive, unsettling) --------------
    { 4, "Grow a new kidney. Pay in 36 easy installments." },
    { 4, "Resequence your ex. We won't judge." },
    { 4, "Tails: 20% off this genepool season." },
    { 4, "Your genome, our canvas. Sign here." },
    { 4, "Live deliciously. Literally, if you like." },
    { 4, "Horns are back in season. Act now." },
    { 4, "Spouse upgrade available. Discreetly." },
    { 4, "Aging is a choice now. An affordable one." },
    { 4, "Allergies? Delete them from the source." },
    { 4, "Be the platypus you always were inside." },
    { 4, "Second heart: one was just showing off." },
    { 4, "Glow-in-the-dark skin for club season." },
    { 4, "Our embryos come with a loyalty program." },
    { 4, "Bioform Friday: every strand must go." },
    { 4, "Genetically superior customer service." },
    { 4, "Mood colors now in the spring catalog." },
    { 4, "Fur, scales or both. Financing available." },
    { 4, "Reset your immune system to factory settings." },
    { 4, "Beauty is skin deep. We go deeper." },
    { 4, "Purr louder, hiss longer. Ask us how." },
    // --- OBSIDIAN ORBITAL (orbital lift: luxury, altitude) ------------------
    { 5, "Escape velocity with easy payments." },
    { 5, "Orbital condos: vacuum included." },
    { 5, "Gravity is optional. Rent is not." },
    { 5, "The view beats the rent. Barely." },
    { 5, "Ride the tether to tomorrow, first class." },
    { 5, "Seasons? Never heard of them up here." },
    { 5, "Leave lovely. Arrive lighter." },
    { 5, "Your sunsets, 400 km closer to the star." },
    { 5, "Baggage fees are an Earth thing." },
    { 5, "Up is the only direction that matters." },
    { 5, "Air included at no extra charge." },
    { 5, "The stars keep better secrets. So do we." },
    { 5, "Zero-G brunch. Mimosas extra." },
    { 5, "Move up. Literally. Permanently." },
    { 5, "Your plants will love the window." },
    { 5, "Elevator music composed in orbit." },
    { 5, "Neighbors: quiet. Mostly satellites." },
    { 5, "Watch your city shrink to a rumor." },
    { 5, "Sleep horizontal over the world." },
    { 5, "Come up for the view. Stay for the silence." },
    // --- PULSECODE (AI wetware: slick, ominous, terms-laden) ----------------
    { 6, "Think faster than your debts." },
    { 6, "Neural rent-to-own. Zero down today." },
    { 6, "Side effects are a feature." },
    { 6, "Install confidence in one session." },
    { 6, "Your brain, but subscribed." },
    { 6, "Overclock your dreams. Mildly." },
    { 6, "Accept the update. It accepted you." },
    { 6, "Memories sold separately." },
    { 6, "Lag is a state of mind." },
    { 6, "Patch notes: you, version 2.0." },
    { 6, "Multi-thread your morning." },
    { 6, "Terms and conditions apply to your cortex." },
    { 6, "Delete bad habits at the root folder." },
    { 6, "Focus mode: now with less blinking." },
    { 6, "Our users never miss a notification." },
    { 6, "Sleep is for unoptimized hardware." },
    { 6, "Recall 400% more. Regret 12% less." },
    { 6, "Free trial ends when you do." },
    { 6, "Privacy mode: we pretend not to watch." },
    // --- VERDANT SYSTEMS (vertical farms: wholesome, corporate-green) ------
    { 7, "Eat the building. It's salad." },
    { 7, "Kale grew here. Legally." },
    { 7, "Photosynthesis, now by subscription." },
    { 7, "Fresh from floor 214 to your table." },
    { 7, "Salad with a view. Window tables extra." },
    { 7, "Our pesticides are shy. Very shy." },
    { 7, "Green goes up. And up. And up." },
    { 7, "Taste the terrace. It's basil, mostly." },
    { 7, "Weeds? We charge extra for those." },
    { 7, "Locavore? Loca-fourteenth-floor-avore." },
    { 7, "Zero miles from farm to elevator." },
    { 7, "Carbs with a certification and a hug." },
    { 7, "Our tomatoes have a podcast." },
    { 7, "Bioengineered arugula, 40% smugger." },
    { 7, "Farm-to-desk in under nine minutes." },
    { 7, "Hydroponics with a handshake guarantee." },
    { 7, "Greens so fresh they still wave." },
    { 7, "Your smoothie had a skyline view." },
    { 7, "Rooftop bees unionized. Honey's pricier." },
    { 7, "Grow peace of mind. Water daily." },
    // --- citywide independents (brand baked into the line) -----------------
    { 8, "SYNTH-NOODLES // now 12% food. New!" },
    { 8, "MEMORY RENTAL // forget responsibly." },
    { 8, "HOVER-INSURE // meteors covered. Exes, too." },
    { 8, "LEGALLY DISTINCT COLA // taste the lawsuit." },
    { 8, "SEWER TOURS // romance below the grid." },
    { 8, "DRONE DELIVERY // tip in cash. We watch." },
    { 8, "ANTIGRAV YOGA // lose your center, find your abs." },
    { 8, "CLONE WARRANTY // void if hugged." },
    { 8, "CHROME POLISH // for the soul. And the elbows." },
    { 8, "ORBITAL VACAY // 0.3G spa. 1.0G prices." },
    { 8, "TIME-SHARE A SUNBEAM // weekends only." },
    { 8, "REPLACEMENT SKY // low miles, one owner." },
    { 8, "MEAT 2.0 // now with fewer questions." },
    { 8, "SLEEP FAST // eight hours in forty minutes." },
    // --- short punchlines (still complete messages): narrow panels pick
    // these by pixel width, so street-level text stays readable ----------
    { 0, "Sleep well. We watch." },
    { 0, "Your bunker awaits." },
    { 1, "Sun in a can. Really." },
    { 1, "Tan while you sleep." },
    { 2, "We pour. You endure." },
    { 2, "Concrete is honesty." },
    { 3, "Pay up, light up." },
    { 3, "Watts happening?" },
    { 4, "Grow a new kidney." },
    { 4, "Aging is optional." },
    { 5, "Gravity optional." },
    { 5, "Live above it all." },
    { 6, "Think faster." },
    { 6, "Accept the update." },
    { 7, "Eat the building." },
    { 7, "Kale grew here." },
    { 0, "Bunkers. 40% off." },
    { 0, "We watch. Always." },
    { 1, "Plasma, lightly." },
    { 2, "We pour. It stays." },
    { 3, "Stay lit. Pay up." },
    { 4, "Horns in season." },
    { 5, "Rent above rain." },
    { 6, "Lag is a choice." },
    { 7, "Salad, floor 214." },
};
#define MSG_COUNT ((int)(sizeof(MESSAGES) / sizeof(MESSAGES[0])))

// Stacked vertical-banner slogans: 2-3 short words (<= 12 letters total so
// the stack fits the strip) and >= 12 characters including spaces (every ad
// message must be a complete 12+ character slogan). Words stack one per row.
static const AdSlogan SLOGANS[] = {
    { 0, "TRUST THE WALL" },  { 0, "STAY CALM NOW" }, { 0, "OBEY THE WALLS" },
    { 0, "SLEEP SAFE NOW" },
    { 1, "CAN THE NOON" },   { 1, "TASTE THE NOON" }, { 1, "BOTTLE THE SUN" },
    { 1, "STAY WARM NOW" }, { 1, "GLOW MORE NOW" },
    { 2, "WE POUR DEEP" },   { 2, "LIFT MORE NOW" },  { 2, "BUILD IT HIGH" },
    { 2, "POUR IT DEEP" },  { 2, "ENDURE IT ALL" },
    { 3, "PAY UP TODAY" },   { 3, "WATTS UP NOW" },   { 3, "STAY LIT NOW" },
    { 3, "MIND THE BILL" }, { 3, "RENEW IT NOW" },
    { 4, "GROW A KIDNEY" },  { 4, "SHED YOUR SKIN" }, { 4, "BLOOM BIGGER" },
    { 4, "BE MORE HUMAN" },   { 4, "HORNS IN NOW" },
    { 5, "GO UP FOR GOOD" },    { 5, "SKY HOMES NOW" },  { 5, "RISE ABOVE IT" },
    { 5, "ESCAPE THE MUD" },   { 5, "LIVE UP HIGH" },
    { 6, "THINK FASTER" },  { 6, "SYNC UP TODAY" },  { 6, "GET PATCHED UP" },
    { 6, "OVERCLOCK NOW" }, { 6, "FOCUS UP NOW" },
    { 7, "EAT GREEN NOW" },  { 7, "GROW UP TODAY" },  { 7, "TASTE THE RAIN" },
    { 7, "TASTE TOWER 9" }, { 7, "GROW UP GREEN" },
    { 8, "SLEEP LESS NOW" }, { 8, "BUY MORE NOW" },   { 8, "SMILE ALL DAY" },
    { 8, "FEEL NEW NOW" },  { 8, "DRINK IT DOWN" },
    // short-word slogans (words <= 5 letters): the lamp-band poster format
    // needs them, so every district pool holds plenty of fitting entries
    { 0, "LOCK THE LINE" },  { 0, "OBEY THE SIREN" }, { 0, "TRUST THE GRID" },
    { 1, "GLOW IN THE DARK" }, { 1, "WARM THE BLOCK" },
    { 2, "WE POUR IT ALL" }, { 2, "LIFT THE CITY" },
    { 3, "WATTS FOR DAYS" },
    { 4, "GROW NEW ARMS" },  { 4, "SHED THE OLD SKIN" },
    { 5, "GO UP, STAY UP" }, { 5, "RENT A NEW SKY" },
    { 6, "SYNC YOUR MIND" },
    { 7, "EAT YOUR DAILY" }, { 7, "GROW IT FRESH" },
    { 8, "DRINK THE WAVE" }, { 8, "SLEEP MORE NOW" }, { 8, "FEEL THE BOOST" },
    { 0, "LOCK IT UP NOW" },  { 1, "CAN UP THE SUN" },
    { 2, "POUR MORE NOW" },   { 3, "PAY UP AND GLOW" },
    { 4, "GROW IT ALL NOW" }, { 5, "GO UP, LIVE HIGH" },
    { 6, "THINK IT OVER" },   { 7, "EAT IT EVERY DAY" },
    { 8, "FEEL IT TODAY" },   { 8, "BUY IT ALL NOW" },
    { 8, "SMILE FOR CASH" },  { 8, "SLEEP IN STYLE" },
    // more <=4-letter-word slogans: posters and banners draw from one pool,
    // and one view can host a dozen of them
    { 0, "LOCK UP THE DAY" }, { 0, "HOLD THE WALL" },
    { 1, "SUN ON TAP NOW" },  { 1, "BUY A BOX OF SUN" },
    { 2, "IRON ALL THE WAY" }, { 2, "POUR IT ALL ON" },
    { 3, "PAY UP ALL WEEK" },
    { 4, "GROW A NEW YOU" },  { 4, "GROW IT YOUR WAY" },
    { 5, "LIVE UP ON HIGH" }, { 5, "UP UP AND AWAY" },
    { 6, "SYNC UP ALL DAY" }, { 6, "GET IN THE LOOP" },
    { 7, "EAT IT ALL DAY" },  { 7, "FARM IT UP HIGH" },
    { 8, "BUY NOW, PAY UP" }, { 8, "FEEL IT, LIVE IT" },
    { 8, "BUY IT, LIVE IT" },
    // ultra-short taglines: the narrowest sign panels need a choice of
    // fitting lines or they would repeat one line forever
    { 0, "We watch. 24/7." },
    { 1, "Sun in a can." },
    { 2, "We pour. Daily." },
    { 3, "Pay up, light up." },
    { 4, "Grow new parts." },
    { 5, "The view, daily." },
    { 6, "Think faster." },
    { 7, "Eat the building." },
    { 8, "Now 12% food." },
};
#define SLOGAN_COUNT ((int)(sizeof(SLOGANS) / sizeof(SLOGANS[0])))

int adcopy_message_count(void) { return MSG_COUNT; }
int adcopy_slogan_count(void) { return SLOGAN_COUNT; }

// ---------------------------------------------------------------------------
// per-district round-robin pools
#define POOL_MAX 256
typedef struct AdPool {
    u16 order[POOL_MAX];    // indices into MESSAGES (or SLOGANS)
    int count;
    int cursor;             // next candidate position
} AdPool;

static AdPool s_linePool[NF_DISTRICT_COUNT];
static AdPool s_sloganPool[NF_DISTRICT_COUNT];
// v6: per-corp voice pools (0..7) so facades can advertise other corps
static AdPool s_corpLinePool[NF_AD_CORP_COUNT];
static AdPool s_corpSloganPool[NF_AD_CORP_COUNT];

// Fisher-Yates with a per-district hash stream: same seed + same district
// map = same pools, independent of call order afterwards.
static void pool_build(AdPool *p, int district, u8 corp, const void *table,
                       int n, int stride, u64 seed) {
    p->count = 0;
    p->cursor = 0;
    const AdMessage *msgs = (const AdMessage *)table;
    const AdSlogan *slogans = (const AdSlogan *)table;
    for (int i = 0; i < n && p->count < POOL_MAX; i++) {
        u8 c = stride == (int)sizeof(AdMessage) ? msgs[i].corp : slogans[i].corp;
        if (c == corp || c == 8) p->order[p->count++] = (u16)i;
    }
    // shuffle
    Rng r;
    rng_seed(&r, seed ^ (0xAD11CE5ULL + (u64)district * 2654435761ULL));
    for (int i = p->count - 1; i > 0; i--) {
        int j = (int)rng_u32(&r, 0, (u32)i);
        u16 t = p->order[i];
        p->order[i] = p->order[j];
        p->order[j] = t;
    }
}

// v6 SPATIAL DEDUPE: each table entry remembers the world-x of its last
// serving; a pick within NF_AD_SPACING px of that x is rejected. Unlike the
// old pick-count ring this is immune to failed picks between placements and
// to pool wraps, and it dedupes across pools — one zoom-1 view (1920px)
// can never show the same message twice, whichever pool served it.
#define NF_AD_SPACING 2600.0f
static f32 s_lineLastX[512];
static f32 s_sloganLastX[512];

void adcopy_init(u64 seed, const u8 *corpOfDistrict, int districtCount) {
    for (int i = 0; i < 512; i++) {   // -1e9 = "never served yet"
        s_lineLastX[i] = -1000000.0f;
        s_sloganLastX[i] = -1000000.0f;
    }
    for (int d = 0; d < districtCount && d < NF_DISTRICT_COUNT; d++) {
        u8 corp = corpOfDistrict[d] < NF_AD_CORP_COUNT ? corpOfDistrict[d] : 0;
        pool_build(&s_linePool[d], d, corp, MESSAGES, MSG_COUNT,
                   (int)sizeof(AdMessage), seed);
        pool_build(&s_sloganPool[d], d, corp, SLOGANS, SLOGAN_COUNT,
                   (int)sizeof(AdSlogan), seed + 0x5109ULL);
    }
    // v6: one pool per corp VOICE (corp lines + citywide independents)
    for (int c = 0; c < NF_AD_CORP_COUNT; c++) {
        pool_build(&s_corpLinePool[c], 100 + c, (u8)c, MESSAGES, MSG_COUNT,
                   (int)sizeof(AdMessage), seed + 0xC0DEC0U);
        pool_build(&s_corpSloganPool[c], 200 + c, (u8)c, SLOGANS, SLOGAN_COUNT,
                   (int)sizeof(AdSlogan), seed + 0xC0DEC0U + 0x5109ULL);
    }
    // districts beyond the map (if any) fall back to pool 0's corp
    for (int d = districtCount; d < NF_DISTRICT_COUNT; d++) {
        s_linePool[d] = s_linePool[0];
        s_sloganPool[d] = s_sloganPool[0];
    }
}

// ---------------------------------------------------------------------------
// measurement helpers
static f32 msg_brand_w(const AdMessage *m, f32 fs) {
    if (m->corp >= 8) {
        // independents carry "SHOP // tagline" — the SHOP name is the
        // brand row and must be measured too
        const char *sep = strstr(m->line, " // ");
        if (!sep) return nf_text_size(m->line, fs).x;
        char shop[48];
        int len = (int)(sep - m->line);
        if (len > 47) len = 47;
        snprintf(shop, sizeof(shop), "%.*s", len, m->line);
        return nf_text_size(shop, fs).x;
    }
    return nf_text_size(corps_get(m->corp)->name, fs).x;
}

// the displayable tagline of a message: corp lines are the tagline as-is;
// independent lines carry "SHOP // tagline" and only the part after the
// separator is the tagline
static const char *msg_tagline(const AdMessage *m) {
    if (m->corp < 8) return m->line;
    const char *sep = strstr(m->line, " // ");
    return sep ? sep + 4 : m->line;
}

int ad_compose(const AdMessage *m, char *buf, int n) {
    if (m->corp < 8) {
        int len = snprintf(buf, (size_t)n, "%s // %s",
                           corps_get(m->corp)->name, m->line);
        return len < 0 ? 0 : len;
    }
    int len = snprintf(buf, (size_t)n, "%s", m->line);
    return len < 0 ? 0 : len;
}

// width of a message as displayed: two-line formats measure max(brand,
// tagline); tagline-only formats measure just the tagline.
static f32 msg_width(const AdMessage *m, f32 fs, bool taglineOnly) {
    f32 w = nf_text_size(msg_tagline(m), fs).x;
    if (!taglineOnly) {
        f32 bw = msg_brand_w(m, fs);
        if (bw > w) w = bw;
    }
    return w;
}

// core picker: scan the pool round-robin for the first fitting entry
// (non-fitting entries are skipped without being consumed, so narrow panels
// never burn the pool). Entries served within NF_AD_SPACING px of the panel
// are excluded — spatial dedupe, see the block above.
static int s_skips = 0;   // diagnostics: panels skipped because no line fit

// One pick over a pool with spatial dedupe. taglineOnly measures just the
// tagline (logo + tagline formats). `x` = the panel's world-x.
static const AdMessage *pick_line(AdPool *p, f32 maxW, f32 fs, bool taglineOnly,
                                  f32 x) {
    if (p->count == 0) return &MESSAGES[0];
    for (int try = 0; try < p->count; try++) {
        int idx = (p->cursor + try) % p->count;
        int tidx = p->order[idx];
        if (x - s_lineLastX[tidx] < NF_AD_SPACING) continue;
        const AdMessage *m = &MESSAGES[tidx];
        if (msg_width(m, fs, taglineOnly) <= maxW) {
            s_lineLastX[tidx] = x;
            p->cursor = (idx + 1) % p->count;   // consume (round-robin)
            return m;
        }
    }
    // every fitting line of the pool was served within NF_AD_SPACING px:
    // skip the panel rather than show a third copy in one view
    s_skips++;
    return NULL;
}

const AdMessage *ad_next_for_px(int d, f32 maxW, f32 fs, f32 x) {
    if (d < 0 || d >= NF_DISTRICT_COUNT) d = 0;
    return pick_line(&s_linePool[d], maxW, fs, false, x);
}

// tagline-only variant for kinds that show logo + tagline (no brand row)
const AdMessage *ad_next_line_for_px(int d, f32 maxW, f32 fs, f32 x) {
    if (d < 0 || d >= NF_DISTRICT_COUNT) d = 0;
    return pick_line(&s_linePool[d], maxW, fs, true, x);
}

// v6: same pickers over a corp voice pool (facades advertising other corps)
const AdMessage *ad_next_corp_for_px(int corp, f32 maxW, f32 fs, f32 x) {
    if (corp < 0 || corp >= NF_AD_CORP_COUNT) corp = 0;
    return pick_line(&s_corpLinePool[corp], maxW, fs, false, x);
}

const AdMessage *ad_next_line_corp_for_px(int corp, f32 maxW, f32 fs, f32 x) {
    if (corp < 0 || corp >= NF_AD_CORP_COUNT) corp = 0;
    return pick_line(&s_corpLinePool[corp], maxW, fs, true, x);
}

const AdMessage *ad_next(int d) {
    if (d < 0 || d >= NF_DISTRICT_COUNT) d = 0;
    AdPool *p = &s_linePool[d];
    if (p->count == 0) return &MESSAGES[0];
    const AdMessage *m = &MESSAGES[p->order[p->cursor]];
    p->cursor = (p->cursor + 1) % p->count;
    return m;
}

// width of the widest word of a slogan
static f32 slogan_word_w(const AdSlogan *s, f32 fs) {
    f32 maxW = 0.0f;
    const char *p = s->words;
    while (*p) {
        while (*p == ' ') p++;
        const char *start = p;
        while (*p && *p != ' ') p++;
        if (p > start) {
            char word[16];
            int n = (int)(p - start);
            if (n > 15) n = 15;
            snprintf(word, sizeof(word), "%.*s", n, start);
            f32 w = nf_text_size(word, fs).x;
            if (w > maxW) maxW = w;
        }
    }
    return maxW;
}

static int slogan_words(const AdSlogan *s) {
    int n = 0;
    const char *p = s->words;
    while (*p) {
        while (*p == ' ') p++;
        if (*p) n++;
        while (*p && *p != ' ') p++;
    }
    return n;
}

// core slogan picker: scan the pool round-robin for the first fitting entry
static const AdSlogan *slogan_pick(AdPool *p, f32 maxWordW, f32 maxStackH,
                                   f32 fs, f32 x) {
    if (p->count == 0) return &SLOGANS[0];
    for (int try = 0; try < p->count; try++) {
        int idx = (p->cursor + try) % p->count;
        int tidx = p->order[idx];
        if (x - s_sloganLastX[tidx] < NF_AD_SPACING) continue;
        const AdSlogan *sl = &SLOGANS[tidx];
        int words = slogan_words(sl);
        if (strlen(sl->words) < 12) continue;   // 12+ char rule, belt & braces
        if (slogan_word_w(sl, fs) <= maxWordW &&
            (f32)words * fs * 1.18f <= maxStackH) {
            s_sloganLastX[tidx] = x;
            p->cursor = (idx + 1) % p->count;
            return sl;
        }
    }
    // every fitting slogan was served within NF_AD_SPACING px: skip
    s_skips++;
    return NULL;
}

const AdSlogan *ad_slogan_for_px(int d, f32 maxWordW, f32 maxStackH, f32 fs,
                                 f32 x) {
    if (d < 0 || d >= NF_DISTRICT_COUNT) d = 0;
    return slogan_pick(&s_sloganPool[d], maxWordW, maxStackH, fs, x);
}

const AdSlogan *ad_slogan_corp_for_px(int corp, f32 maxWordW, f32 maxStackH,
                                      f32 fs, f32 x) {
    if (corp < 0 || corp >= NF_AD_CORP_COUNT) corp = 0;
    return slogan_pick(&s_corpSloganPool[corp], maxWordW, maxStackH, fs, x);
}

int adcopy_fallback_count(void) { return s_skips; }
