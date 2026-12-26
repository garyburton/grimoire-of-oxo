/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Gary Burton */
/* The Grimoire of OXO-48K: a 1-bit drum and melody machine where two witches play noughts and
 * crosses and Connect Four, ported from the browser app (docs/PORT.md). Part of the unity build
 * (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope. */
#include "fastmath.h"

#define SET_MAGIC 0x4F584F31u            /* "OXO1": the settings record; another magic loads defaults */

typedef struct {
    float freq;
    uint8_t step, type;
    uint8_t rsv[2];
} hit_t;
typedef struct {
    uint8_t step, row, col;
} note_t;

/* the live settings and pattern (SAVE stores this record; boot loads it) */
typedef struct {
    uint32_t magic;
    uint16_t bpm;                        /* 60..200 */
    uint8_t skill;                       /* 0..100: Cunning */
    uint8_t keep;                        /* 2..32: drum hits kept */
    uint8_t rate;                        /* 1..4: steps per mark */
    uint8_t keepm;                       /* 1..16: notes kept */
    uint8_t rate4;                       /* 1..8: steps per disc */
    uint8_t locked;                      /* Bind the Spell */
    uint8_t nhits, nnotes;
    uint16_t wins[3];                    /* Agatha (X), Morwen (O), draws */
    hit_t hits[32];
    note_t notes[16];
} settings_t;
static settings_t set;
static uint8_t set_dirty;
static uint8_t page;                     /* 0: keys choose OXO squares, 1: TUNE columns (SEQ) */

#include "oxo_engine.c"

/* ------------------------------------------------------------------ audio --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    if (imm_flag) {                                   /* an audition while playing */
        beep_trigger(&eng, imm_type, imm_freq, imm_len);
        imm_flag = 0;
    }
    for (i = 0; i < n; i++) {
        float s = 0.0f;
        if (running) {
            if (step_left == 0) {
                if (prepared) {
                    uint8_t k, cnt = armed_n;
                    for (k = 0; k < cnt; k++)
                        beep_trigger(&eng, armed_e[k].type, armed_e[k].freq, armed_e[k].len);
                    step_left = armed_len;
                    step_was = armed_len;
                    cur_step = armed_step;
                    trace_n = 0;
                    trace_has1 = 0;
                    prepared = 0;
                } else {
                    step_left = step_was ? step_was : step_samples(set.bpm);
                }
            }
            s = beep_next(&eng, trace_build, &trace_n, &trace_has1);
            step_left--;
            if (step_left == 0 && trace_has1)
                trace_publish();
        } else if (aud_left) {
            s = beep_next(&aud, trace_build, &trace_n, &trace_has1);
            aud_left--;
            if (aud_left == 0 && trace_has1)
                trace_publish();
        }
        lr[2u * i] = (int32_t)(s * gain);
        lr[2u * i + 1u] = lr[2u * i];
    }
}

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    memset(&set, 0, sizeof set);
    set.magic = SET_MAGIC;
    set.bpm = 112;
    set.skill = 60;
    set.keep = 10;
    set.rate = 1;
    set.keepm = 8;
    set.rate4 = 2;
    set.locked = 0;
    set.nhits = 0;
    set.nnotes = 0;
    set.wins[0] = set.wins[1] = set.wins[2] = 0;
}

static int settings_valid(void)
{
    uint8_t i;
    if (set.magic != SET_MAGIC || set.bpm < 60 || set.bpm > 200 || set.skill > 100 || set.keep < 2 || set.keep > 32
        || set.rate < 1 || set.rate > 4 || set.keepm < 1 || set.keepm > 16 || set.rate4 < 1 || set.rate4 > 8
        || set.locked > 1 || set.nhits > 32 || set.nnotes > 16)
        return 0;
    for (i = 0; i < set.nhits; i++)
        if (set.hits[i].step >= 16 || set.hits[i].type > T_KICK
            || !(set.hits[i].freq >= 100.0f && set.hits[i].freq <= 2000.0f))
            return 0;
    for (i = 0; i < set.nnotes; i++)
        if (set.notes[i].step >= 16 || set.notes[i].row >= 6 || set.notes[i].col >= 7)
            return 0;
    return 1;
}

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_valid())
        settings_defaults();
}

void app_init(void)
{
    oxo_rng = 0xACE1u ^ (uint32_t)plat_ms();
    games_init();
    settings_defaults();
    settings_load();
    set_dirty = 0;
}

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    int32_t turns[NE];
    uint32_t turned_at[NE];
    uint8_t redraw;
} ui;

static const char *const BTN_NAME[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                         "PLAY", "REC", "OCT-", "OCT+"};

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void cat_int(char *d, int32_t v)
{
    char t[12];
    int_text(v, t);
    text_cat(d, t);
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

/* a screen reader that has just started listening hears the whole screen */
static void speak(void)
{
    char t[128], n[12];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, running ? "PLAYING. " : "STOPPED. ");
        text_cat(t, "TEMPO ");
        int_text(set.bpm, n);
        text_cat(t, n);
        text_cat(t, ". CUNNING ");
        int_text(set.skill, n);
        text_cat(t, n);
        text_cat(t, " PERCENT. ");
        text_cat(t, set.locked ? "BOUND. " : "FREE. ");
        text_cat(t, "KEYS ");
        text_cat(t, page ? "TUNE." : "OXO.");
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* auditions: a drum, or Tune (the last melody note, else row 0 / column 2) */
static void audition(uint8_t type, int row, int col)
{
    if (type == T_MEL && row < 0) {
        if (set.nnotes) {
            row = set.notes[set.nnotes - 1u].row;
            col = set.notes[set.nnotes - 1u].col;
        } else {
            row = 0;
            col = 2;
        }
    }
    if (running) {
        imm_type = type;
        imm_len = type == T_MEL ? mel_len_ticks((uint8_t)col, set.bpm) : beep_default_len(type);
        imm_freq = type == T_MEL ? ROWNOTES[row] : 880.0f;
        imm_flag = 1;
    } else if (type == T_MEL) {
        audition_stopped(T_MEL, ROWNOTES[row], mel_len_ticks((uint8_t)col, set.bpm), mel_aud_samples((uint8_t)col, set.bpm));
    } else {
        audition_stopped(type, 880.0f, beep_default_len(type), 17640u);   /* 0.4 s, as the browser */
    }
    ui.redraw = 1;
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, kdown, bdown;
    int32_t e;
    uint32_t now = plat_ms();
    touch_poll();
    keys = touch_keys();
    kdown = keys & ~ui.keys;
    bdown = btn & ~ui.btn;

    for (k = 0; k < NKEYS; k++) {                    /* the keys choose the next move / column */
        uint32_t bit = 1u << k;
        if (!(kdown & bit))
            continue;
        if (page == 0) {                             /* OXO: squares 1..9, row-major (keys 0..8) */
            if (k < 9u && !nover && !nb[k]) {
                force_sq = (int8_t)k;
                app_say("NEXT MARK", "SQUARE");
                if (!running)
                    nc_move(-1);
                ui.redraw = 1;
            }
        } else {                                     /* TUNE: columns 1..7 (keys 0..6) */
            if (k < 7u) {
                if (cover && running)
                    continue;
                if (!cover && drop_col((int)k) < 0)
                    continue;
                if (running) {
                    force_col = (int8_t)k;
                    app_say("NEXT DISC", "COLUMN");
                } else {
                    if (cover)
                        new_four_c4();
                    force_col = (int8_t)k;
                    c4_move((int)entry);
                    entry = (uint8_t)((entry + 1u) % 16u);
                    audition(T_MEL, cmsg_row, cmsg_col);
                }
                ui.redraw = 1;
            }
        }
    }

    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(bdown & bit))
            continue;
        switch (k) {
        case B_PLAY:
            if (running) {
                seq_stop();
                aud_left = 0;
                app_say("STOP", "");
            } else {
                aud_left = 0;
                seq_start();
            }
            break;
        case B_GLO:
            set.locked ^= 1u;
            set_dirty = 1;
            app_say("BIND THE SPELL", set.locked ? "ON" : "OFF");
            break;
        case B_HOME:                                 /* Banish */
            set.nhits = 0;
            set.nnotes = 0;
            set.wins[0] = set.wins[1] = set.wins[2] = 0;
            entry = 0;
            new_four_c4();
            cmsg_kind = CM_INIT;
            set_dirty = 1;
            app_say("BANISHED", "");
            break;
        case B_SEQ:
            page ^= 1u;
            app_say("KEYS", page ? "TUNE" : "OXO");
            break;
        case B_FX:
            audition(T_BEEP, -1, 0);
            break;
        case B_ENV:
            audition(T_SNARE, -1, 0);
            break;
        case B_LFO:
            audition(T_KICK, -1, 0);
            break;
        case B_EDIT:
            audition(T_MEL, -1, 0);
            break;
        case B_SAVE:
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
                set_dirty = 0;
                app_say("SAVED", "");
            } else {
                app_say("SAVE", "FAILED");
            }
            break;
        default:
            app_say("BUTTON", BTN_NAME[k]);
            break;
        }
        ui.redraw = 1;
    }

    for (k = 0; k < NE; k++) {                       /* the encoders: Tempo, Cunning, and the four knobs */
        char t[12];
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.turns[k] += e;
        ui.turned_at[k] = now;
        ui.redraw = 1;
        switch (k) {
        case EN_SELECT: {                            /* Tempo 60..200 */
            int32_t v = (int32_t)set.bpm + e;
            if (v < 60)
                v = 60;
            if (v > 200)
                v = 200;
            set.bpm = (uint16_t)v;
            set_dirty = 1;
            int_text(set.bpm, t);
            app_say("TEMPO", t);
            break;
        }
        case EN_ALGO: {                              /* Cunning 0..100 */
            int32_t v = (int32_t)set.skill + e;
            if (v < 0)
                v = 0;
            if (v > 100)
                v = 100;
            set.skill = (uint8_t)v;
            set_dirty = 1;
            int_text(set.skill, t);
            text_cat(t, "%");
            app_say("CUNNING", t);
            break;
        }
        case EN_K1: {                                /* Steps per mark 1..4 */
            int32_t v = (int32_t)set.rate + e;
            if (v < 1)
                v = 1;
            if (v > 4)
                v = 4;
            set.rate = (uint8_t)v;
            set_dirty = 1;
            int_text(set.rate, t);
            app_say("STEPS PER MARK", t);
            break;
        }
        case EN_K2: {                                /* Steps per disc 1..8 */
            int32_t v = (int32_t)set.rate4 + e;
            if (v < 1)
                v = 1;
            if (v > 8)
                v = 8;
            set.rate4 = (uint8_t)v;
            set_dirty = 1;
            int_text(set.rate4, t);
            app_say("STEPS PER DISC", t);
            break;
        }
        case EN_K3: {                                /* Drum hits kept 2..32 */
            int32_t v = (int32_t)set.keep + e;
            if (v < 2)
                v = 2;
            if (v > 32)
                v = 32;
            set.keep = (uint8_t)v;
            trim_hits();
            set_dirty = 1;
            int_text(set.keep, t);
            app_say("HITS KEPT", t);
            break;
        }
        case EN_K4: {                                /* Notes kept 1..16 */
            int32_t v = (int32_t)set.keepm + e;
            if (v < 1)
                v = 1;
            if (v > 16)
                v = 16;
            set.keepm = (uint8_t)v;
            trim_notes();
            set_dirty = 1;
            int_text(set.keepm, t);
            app_say("NOTES KEPT", t);
            break;
        }
        default:                                     /* PRESET: free */
            break;
        }
    }
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    if (running && !prepared)
        prepare_next();
    plat_glow(1);
    plat_leds((running ? 1u << B_PLAY : 0u) | (set.locked ? 1u << B_GLO : 0u) | (set_dirty ? 1u << B_SAVE : 0u)
                  | (page ? 1u << B_SEQ : 0u),
              keys);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ screen --- */
/* The page is the browser app's own art (art.h, made by tools/art): a static background, and on it the marks,
 * discs, flame, text, pattern, scope and the two witches' arms. */
#include "art.h"

#define C_PAPER   RGB(232, 214, 168)
#define C_INK     RGB(43, 26, 14)
#define C_RED     RGB(142, 31, 18)
#define C_GREEN   RGB(63, 90, 34)
#define C_PLUM    RGB(92, 35, 80)
#define C_HAND    RGB(232, 214, 168)

#define GRID_X 27
#define GRID_Y 205
#define SCOPE_HI 233
#define SCOPE_LO 236

/* a (0..255) of colour c over the canvas pixel */
static void blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint32_t i, d, r, g, b;
    if ((uint32_t)x >= 240u || (uint32_t)y >= 240u || !a)
        return;
    i = (uint32_t)y * 240u + (uint32_t)x;
    if (a < 252u) {
        d = swap16(cv_px[i]);
        r = (((c >> 11) & 31u) * a + ((d >> 11) & 31u) * (255u - a) + 127u) / 255u;
        g = (((c >> 5) & 63u) * a + ((d >> 5) & 63u) * (255u - a) + 127u) / 255u;
        b = ((c & 31u) * a + (d & 31u) * (255u - a) + 127u) / 255u;
        c = (uint16_t)((r << 11) | (g << 5) | b);
    }
    cv_px[i] = swap16(c);
}

static void sprite(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *c, const uint8_t *a)
{
    int32_t i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            blend(x + i, y + j, c[j * w + i], a[j * w + i]);
}
#define SPRITE_AT(n, cx, cy) sprite((cx) - SPR_##n##_W / 2, (cy) - SPR_##n##_H / 2, SPR_##n##_W, SPR_##n##_H, \
                                    SPR_##n##_C, SPR_##n##_A)

/* ---- the lettering: IM Fell, italic for the messages, small capitals for the counts */
typedef struct {
    const uint8_t *w, *a;
    const uint16_t *o;
    uint8_t h;
} fell_t;
static const fell_t FELL_IT = {FELL_IT_W, FELL_IT_A, FELL_IT_O, FELL_IT_H};
static const fell_t FELL_SC = {FELL_SC_W, FELL_SC_A, FELL_SC_O, FELL_SC_H};

static uint32_t fell_index(char ch)
{
    uint8_t c = (uint8_t)ch;
    if (c == 0xBDu)
        return 95u;
    return c >= 32u && c < 127u ? c - 32u : 0u;
}

static int32_t fell_w(const fell_t *f, const char *s)
{
    int32_t n = 0;
    for (; *s; s++)
        n += f->w[fell_index(*s)];
    return n;
}

static int32_t fell_text(int32_t x, int32_t y, const fell_t *f, const char *s, uint16_t col)
{
    for (; *s; s++) {
        uint32_t g = fell_index(*s);
        int32_t gw = f->w[g] + 2, i, j;
        const uint8_t *a = f->a + f->o[g];
        for (j = 0; j < f->h; j++)
            for (i = 0; i < gw; i++)
                blend(x + i - 1, y + j, col, a[j * gw + i]);
        x += f->w[g];
    }
    return x;
}

/* ---- anti-aliased polygons, for the arms: 4 sub-rows a pixel row, exact ends along x */
#define POLY_MAX 40
typedef struct {
    float x[POLY_MAX], y[POLY_MAX];
    int n;
} poly_t;

static void poly_add(poly_t *p, float x, float y)
{
    if (p->n < POLY_MAX) {
        p->x[p->n] = x;
        p->y[p->n] = y;
        p->n++;
    }
}

static void poly_fill(const poly_t *p, uint16_t col, uint32_t opacity)
{
    float ymin = p->y[0], ymax = p->y[0], cov[240];
    int y, i, sub;
    for (i = 1; i < p->n; i++) {
        ymin = p->y[i] < ymin ? p->y[i] : ymin;
        ymax = p->y[i] > ymax ? p->y[i] : ymax;
    }
    for (y = (int)fm_floorf(ymin); y <= (int)ymax; y++) {
        int lo = 240, hi = -1;
        if (y < 0 || y >= 240)
            continue;
        memset(cov, 0, sizeof cov);
        for (sub = 0; sub < 4; sub++) {
            float sy = (float)y + ((float)sub + 0.5f) * 0.25f, xs[POLY_MAX];
            int n = 0, j;
            for (i = 0; i < p->n; i++) {
                int k = i + 1 == p->n ? 0 : i + 1;
                float y0 = p->y[i], y1 = p->y[k];
                if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy)) {
                    float v = p->x[i] + (sy - y0) / (y1 - y0) * (p->x[k] - p->x[i]);
                    for (j = n; j > 0 && xs[j - 1] > v; j--)
                        xs[j] = xs[j - 1];
                    xs[j] = v;
                    n++;
                }
            }
            for (i = 0; i + 1 < n; i += 2) {
                float a = fm_clampf(xs[i], 0.0f, 239.99f), b = fm_clampf(xs[i + 1], 0.0f, 239.99f);
                int x0 = (int)a, x1 = (int)b, x;
                if (b <= a)
                    continue;
                if (x0 == x1)
                    cov[x0] += (b - a) * 0.25f;
                else {
                    cov[x0] += ((float)(x0 + 1) - a) * 0.25f;
                    for (x = x0 + 1; x < x1; x++)
                        cov[x] += 0.25f;
                    cov[x1] += (b - (float)x1) * 0.25f;
                }
                lo = x0 < lo ? x0 : lo;
                hi = x1 > hi ? x1 : hi;
            }
        }
        for (i = lo; i <= hi; i++)
            blend(i, y, col, (uint32_t)(fm_clampf(cov[i], 0.0f, 1.0f) * (float)opacity));
    }
}

static void line_aa(float x0, float y0, float x1, float y1, float w, uint16_t col, uint32_t opacity)
{
    float dx = x1 - x0, dy = y1 - y0, len = fm_sqrtf(dx * dx + dy * dy), nx, ny;
    poly_t p;
    if (len < 0.01f)
        return;
    nx = -dy / len * w * 0.5f;
    ny = dx / len * w * 0.5f;
    p.n = 0;
    poly_add(&p, x0 + nx, y0 + ny);
    poly_add(&p, x1 + nx, y1 + ny);
    poly_add(&p, x1 - nx, y1 - ny);
    poly_add(&p, x0 - nx, y0 - ny);
    poly_fill(&p, col, opacity);
}

static void poly_stroke(const poly_t *p, float w, uint16_t col, uint32_t opacity)
{
    int i;
    for (i = 0; i < p->n; i++) {
        int k = i + 1 == p->n ? 0 : i + 1;
        line_aa(p->x[i], p->y[i], p->x[k], p->y[k], w, col, opacity);
    }
}

static void poly_quad(poly_t *p, float cx, float cy, float x1, float y1)
{
    float x0 = p->x[p->n - 1], y0 = p->y[p->n - 1];
    int i;
    for (i = 1; i <= 12; i++) {
        float t = (float)i / 12.0f, u = 1.0f - t;
        poly_add(p, u * u * x0 + 2.0f * u * t * cx + t * t * x1, u * u * y0 + 2.0f * u * t * cy + t * t * y1);
    }
}

/* ---- the arms: the browser's moveArms(), in screen pixels (0.3 a unit of its 800 x 300 scene, top at y 13) */
#define ARM_K 0.3f
static struct {
    float x, y;
} hand[2];
static uint32_t hand_at;                  /* when they last moved */
static uint8_t hand_init, hand_busy;

static void arms_move(void)
{
    uint32_t now = plat_ms(), dt = now - hand_at;
    float ease;
    int w;
    hand_at = now;
    dt = dt > 100u ? 100u : dt;
    ease = 1.0f - fm_exp2f(-0.5146f * (float)dt / 16.667f);       /* 0.3 of the way each 60 Hz frame */
    hand_busy = 0;
    for (w = 0; w < 2; w++) {
        float tx = (w ? 565.0f : 235.0f) * ARM_K, ty = 13.0f + 296.0f * ARM_K;      /* at rest on the table edge */
        if (arm_where[w] >= 0 && (int32_t)(arm_until[w] - now) > 0) {
            const uint8_t *t = arm_where[w] < 100 ? ART_CELL[arm_where[w]] : ART_HOLE[arm_where[w] - 100];
            tx = (float)t[0];
            ty = (float)t[1];
            hand_busy = 1;
        }
        if (!hand_init) {
            hand[w].x = tx;
            hand[w].y = ty;
        }
        hand[w].x += (tx - hand[w].x) * ease;
        hand[w].y += (ty - hand[w].y) * ease;
        if (fm_fabsf(tx - hand[w].x) + fm_fabsf(ty - hand[w].y) > 0.4f)
            hand_busy = 1;
    }
    hand_init = 1;
}

static void draw_arm(int w)
{
    float k = ARM_K, dir = w ? -1.0f : 1.0f, sx = (w ? 645.0f : 155.0f) * k, sy = 13.0f + 262.0f * k;
    float hx = hand[w].x, hy = hand[w].y;
    float ex = (sx + hx) * 0.5f, ey = (hy < sy ? hy : sy) - 30.0f * k;           /* the raised elbow */
    float ux = hx - ex, uy = hy - ey, len = fm_sqrtf(ux * ux + uy * uy), px, py;
    static const float HAND[10][2] = {{-44, -6}, {-24, -8}, {-2, -9}, {-18, -3}, {2, 0},
                                      {-18, 3}, {-4, 10}, {-24, 7}, {-28, 16}, {-44, 6}};
    uint16_t sleeve = w ? C_PLUM : C_INK;
    poly_t p;
    int i;
    ux = len > 0.01f ? ux / len : 1.0f;
    uy = len > 0.01f ? uy / len : 0.0f;
    px = -uy;
    py = ux;
#define ARM_X(along, side) (hx + ux * (along) * k + px * (side) * k)
#define ARM_Y(along, side) (hy + uy * (along) * k + py * (side) * k)
    p.n = 0;
    poly_add(&p, sx, sy - 16.0f * k);
    poly_quad(&p, ex, ey - 20.0f * k, ARM_X(-44.0f, -9.0f * dir), ARM_Y(-44.0f, -9.0f * dir));
    poly_add(&p, ARM_X(-50.0f, 11.0f * dir), ARM_Y(-50.0f, 11.0f * dir));
    poly_quad(&p, ex, ey + 22.0f * k, sx, sy + 16.0f * k);
    poly_fill(&p, sleeve, 209u);                                   /* opacity .82 */
    poly_stroke(&p, 2.5f * k, C_INK, 209u);
    p.n = 0;
    for (i = 0; i < 10; i++)
        poly_add(&p, ARM_X(HAND[i][0], HAND[i][1]), ARM_Y(HAND[i][0], HAND[i][1]));
    poly_fill(&p, C_HAND, 255u);
    poly_stroke(&p, 2.6f * k, C_INK, 255u);
#undef ARM_X
#undef ARM_Y
}

static int step_has_hit(uint8_t s)        /* the browser flares on a drum or a note on the step */
{
    uint8_t i;
    for (i = 0; i < set.nhits; i++)
        if (set.hits[i].step == s)
            return 1;
    for (i = 0; i < set.nnotes; i++)
        if (set.notes[i].step == s)
            return 1;
    return 0;
}

static void draw_background(void)
{
    uint16_t pal16[256];
    uint32_t i;
    for (i = 0; i < 256u; i++)
        pal16[i] = swap16(ART_PAL[i]);
    cv_begin(240, 240, C_PAPER);
    for (i = 0; i < 240u * 240u; i++)
        cv_px[i] = pal16[ART_BG[i]];
}

static void draw_pieces(void)
{
    int i;
    int flare = running && step_has_hit(cur_step);
    sprite(111, 53, SPR_FLAME_W, SPR_FLAME_H, flare ? SPR_FLARE_C : SPR_FLAME_C, flare ? SPR_FLARE_A : SPR_FLAME_A);
    for (i = 0; i < 9; i++) {
        int32_t cx = ART_CELL[i][0], cy = ART_CELL[i][1];
        if ((nmask >> i) & 1u)
            SPRITE_AT(GOLD, cx, cy);
        if (nb[i] == 1u)
            SPRITE_AT(X, cx, cy);
        else if (nb[i] == 2u)
            SPRITE_AT(O, cx, cy);
    }
    for (i = 0; i < 42; i++) {
        int32_t cx = ART_HOLE[i][0], cy = ART_HOLE[i][1];
        if (cg[i] == 1u)
            SPRITE_AT(DISC_R, cx, cy);
        else if (cg[i])
            SPRITE_AT(DISC_Y, cx, cy);
        if (clast == i)
            SPRITE_AT(LAST, cx, cy);
    }
    /* which board the keys play on (SEQ) */
    cv_rect(page ? 139 : 24, 177, page ? 74 : 46, 1, C_RED);
}

static void centred(int32_t cx, int32_t y, const char *s, uint16_t c)
{
    fell_text(cx - fell_w(&FELL_IT, s) / 2, y, &FELL_IT, s, c);
}

/* the browser's two lines under the table: the noughts on the left, the Connect Four on the right */
static void draw_msgs(void)
{
    static const char *const REL[7] = {"\xbd", "1", "2", "3", "4", "6", "8"};
    char t[48];
    const int32_t y = 182;
    t[0] = 0;
    if (plat_ms() < ui.msg_until) {                  /* what a control just did */
        uint32_t i;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        for (i = 1; t[i]; i++)
            if (t[i] >= 'A' && t[i] <= 'Z')
                t[i] = (char)(t[i] + 32);
        centred(120, y, t, C_RED);
        return;
    }
    if (nover) {
        text_cat(t, nmask ? (np == 1u ? "Agatha wins: a beep" : "Morwen wins: a snare") : "A draw: a kick");
        if (set.locked)
            text_cat(t, " (bound)");
    } else {
        int any = 0, i;
        for (i = 0; i < 9; i++)
            if (nb[i])
                any = 1;
        text_cat(t, any || running ? (np == 1u ? "Agatha ponders" : "Morwen ponders") : "Press Play to wake");
    }
    centred(72, y, t, C_INK);

    t[0] = 0;
    switch (cmsg_kind) {
    case CM_NOTE: {
        char c[2];
        c[0] = ROWNOTE_NAME[cmsg_row < 6u ? cmsg_row : 0u];
        c[1] = 0;
        text_cat(t, "Note ");
        text_cat(t, c);
        text_cat(t, ", release ");
        text_cat(t, REL[cmsg_col < 7u ? cmsg_col : 0u]);
        if (cmsg_bound && !nover)
            text_cat(t, " (bound)");
        break;
    }
    case CM_JOINS:
        text_cat(t, cmsg_who == 1u ? "Agatha joins four" : "Morwen joins four");
        break;
    case CM_FULL:
        text_cat(t, "The board is full");
        break;
    default:
        text_cat(t, "Row is note, column release");
        break;
    }
    centred(170, y, t, C_INK);
}

/* the browser's key: who wins what, and how often */
static void draw_key(void)
{
    static const char *const NAME[3] = {"Agatha: beep ", "Morwen: snare ", "Draw: kick "};
    static const uint16_t COL[4] = {C_RED, C_INK, C_GREEN, C_PLUM};
    char t[4][24];
    int32_t i, total = 0, gap, x;
    for (i = 0; i < 3; i++) {
        t[i][0] = 0;
        text_cat(t[i], NAME[i]);
        cat_int(t[i], set.wins[i]);
    }
    t[3][0] = 0;
    text_cat(t[3], "Tune");
    for (i = 0; i < 4; i++)
        total += fell_w(&FELL_SC, t[i]);
    gap = (228 - total) / 3;
    gap = gap > 14 ? 14 : gap < 3 ? 3 : gap;
    x = 120 - (total + 3 * gap) / 2;
    for (i = 0; i < 4; i++)
        x = fell_text(x, 193, &FELL_SC, t[i], COL[i]) + gap;
}

static void draw_grid(void)
{
    static const uint16_t COL[4] = {C_RED, C_INK, C_GREEN, C_PLUM};
    int t, s, i;
    for (i = 0; i < set.nhits; i++)
        cv_rect(GRID_X + set.hits[i].step * 13 + 1, GRID_Y + set.hits[i].type * 7 + 1, 10, 4, COL[set.hits[i].type]);
    for (i = 0; i < set.nnotes; i++)
        cv_rect(GRID_X + set.notes[i].step * 13 + 1, GRID_Y + 3 * 7 + 1, 10, 4, COL[3]);
    if (!running)
        return;
    s = cur_step;
    for (t = 0; t < 4; t++) {                         /* the step now playing: an ink outline */
        int32_t x = GRID_X + s * 13, y = GRID_Y + t * 7;
        cv_rect(x - 1, y - 1, 14, 1, C_INK);
        cv_rect(x - 1, y + 6, 14, 1, C_INK);
        cv_rect(x - 1, y - 1, 1, 8, C_INK);
        cv_rect(x + 12, y - 1, 1, 8, C_INK);
    }
}

static void draw_scope(void)
{
    uint16_t n = trace_disp_n, i;
    int32_t prev_y = SCOPE_LO;
    for (i = 0; i < n; i++) {
        int32_t x = 4 + (int32_t)(((uint32_t)i * 232u) / n);
        int32_t y = trace_disp[i] ? SCOPE_HI : SCOPE_LO;
        if (y != prev_y)
            cv_line(x, prev_y, x, y, C_INK);
        cv_pset(x, y, C_INK);
        prev_y = y;
    }
}

static void draw(void)
{
    draw_background();
    draw_pieces();
    draw_msgs();
    draw_key();
    draw_grid();
    draw_scope();
    draw_arm(0);
    draw_arm(1);
    cv_blit(0, 0);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_PAPER);
    hand_init = 0;
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_draw;
    uint32_t now = plat_ms();
    input();
    speak();
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if ((running || hand_busy || !hand_init || (int32_t)(arm_until[0] - now) > 0 || (int32_t)(arm_until[1] - now) > 0)
        && now - last_draw >= 33u) {
        last_draw = now;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        arms_move();
        draw();
    }
}

/* ------------------------------------------------------------ companion --- */
int app_file_busy(void) { return 0; }
void app_file_changed(uint32_t obj)
{
    if (obj != OBJ_SETTINGS)
        return;
    settings_load();
    set_dirty = 0;
    ui.redraw = 1;
}

/* ----------------------------------------------------------------- host --- */
#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "run"))
        *got = running;
    else if (!strcmp(what, "step"))
        *got = running ? cur_step : prep_step;
    else if (!strcmp(what, "page"))
        *got = page;
    else if (!strcmp(what, "bpm"))
        *got = set.bpm;
    else if (!strcmp(what, "skill"))
        *got = set.skill;
    else if (!strcmp(what, "keep"))
        *got = set.keep;
    else if (!strcmp(what, "rate"))
        *got = set.rate;
    else if (!strcmp(what, "keepm"))
        *got = set.keepm;
    else if (!strcmp(what, "rate4"))
        *got = set.rate4;
    else if (!strcmp(what, "locked"))
        *got = set.locked;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "winsx"))
        *got = set.wins[0];
    else if (!strcmp(what, "winso"))
        *got = set.wins[1];
    else if (!strcmp(what, "winsd"))
        *got = set.wins[2];
    else if (!strcmp(what, "nhits"))
        *got = set.nhits;
    else if (!strcmp(what, "nnotes"))
        *got = set.nnotes;
    else if (!strcmp(what, "nover"))
        *got = nover;
    else if (!strcmp(what, "nmask"))
        *got = (int)nmask;
    else if (!strcmp(what, "np"))
        *got = np;
    else if (!strcmp(what, "cover"))
        *got = cover;
    else if (!strcmp(what, "c4p"))
        *got = cp;
    else if (!strcmp(what, "c4win"))
        *got = cwin;
    else if (!strcmp(what, "entry"))
        *got = entry;
    else if (!strcmp(what, "aud"))
        *got = (int)aud_left;
    else if (!strncmp(what, "sq", 2) && what[2] >= '0' && what[2] <= '8' && !what[3])
        *got = nb[what[2] - '0'];
    else if (!strncmp(what, "c4col", 5)) {           /* c4colN: how many in column N */
        int c = atoi(what + 5), r, n = 0;
        if (c >= 0 && c < 7)
            for (r = 0; r < 6; r++)
                if (cg[r * 7 + c])
                    n++;
        *got = n;
    } else if (!strncmp(what, "hit", 3) && what[3] >= '0' && what[3] <= '9') {
        int i = atoi(what + 3), off = 0;
        if (i >= 0 && i < (int)set.nhits) {
            const char *f = what + 3;
            while (*f >= '0' && *f <= '9')
                f++;
            off = 0;
            if (!strcmp(f, "step"))
                *got = set.hits[i].step;
            else if (!strcmp(f, "type"))
                *got = set.hits[i].type;
            else
                return 0;
        } else
            *got = -1;
        (void)off;
    } else if (!strncmp(what, "note", 4) && what[4] >= '0' && what[4] <= '9') {
        int i = atoi(what + 4);
        if (i >= 0 && i < (int)set.nnotes) {
            const char *f = what + 4;
            while (*f >= '0' && *f <= '9')
                f++;
            if (!strcmp(f, "step"))
                *got = set.notes[i].step;
            else if (!strcmp(f, "row"))
                *got = set.notes[i].row;
            else if (!strcmp(f, "col"))
                *got = set.notes[i].col;
            else
                return 0;
        } else
            *got = -1;
    } else
        return 0;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b;
    (void)c;
    (void)d;
    if (!strcmp(cmd, "seed")) {
        uint32_t s = (uint32_t)strtoul(a, 0, 0);
        oxo_rng = s ? s : 0xACE1u;
        return 1;
    }
    if (!strcmp(cmd, "logreset")) {
        evlog_len = 0;
        return 1;
    }
    if (!strcmp(cmd, "dumplog")) {
        FILE *f = fopen(a, "w");
        if (f) {
            fwrite(evlog_buf, 1, (size_t)evlog_len, f);
            fclose(f);
            printf("evlog %d bytes\n", evlog_len);
        } else
            printf("evlog: cannot open %s\n", a);
        return 1;
    }
    return 0;
}
#endif
