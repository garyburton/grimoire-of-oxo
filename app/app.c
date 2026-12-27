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
static uint8_t view;                     /* 0: the table (witches, games, key); 1: the pattern (OCT+ / OCT-) */
static uint8_t track_sel;                /* which track the key LEDs mirror: 0 Beep, 1 Snare, 2 Kick, 3 Tune */
static int8_t picked_sq = -1, picked_col = -1;   /* the square / column the player last chose with the keys */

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
        text_cat(t, view ? "SCREEN PATTERN. " : "SCREEN TABLE. ");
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

/* The keys mirror the pattern, read-only: the 16 white keys are the 16 steps, and the first four
 * black keys choose the track (Beep, Snare, Kick, Tune). The mirror shows on either screen. */
static const uint8_t KEY_WHITE[16] = PLAT_WHITE_KEYS;
static const uint8_t KEY_BLACK[11] = PLAT_BLACK_KEYS;

static uint32_t key_mirror(void)
{
    uint32_t steps = 0, m = 1u << KEY_BLACK[track_sel < 4u ? track_sel : 0u];
    uint8_t i;
    if (track_sel < 3u) {
        for (i = 0; i < set.nhits; i++)
            if (set.hits[i].type == track_sel)
                steps |= 1u << set.hits[i].step;
    } else {
        for (i = 0; i < set.nnotes; i++)
            steps |= 1u << set.notes[i].step;
    }
    for (i = 0; i < 16u; i++)
        if ((steps >> i) & 1u)
            m |= 1u << KEY_WHITE[i];
    return m;
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, kdown, bdown, j;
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
        for (j = 0; j < 4u; j++)                     /* the first four black keys choose the track mirrored */
            if (k == KEY_BLACK[j]) {
                track_sel = (uint8_t)j;
                ui.redraw = 1;
            }
        if (page == 0) {                             /* OXO: squares 1..9, row-major (keys 0..8) */
            if (k < 9u && !nover && !nb[k]) {
                force_sq = (int8_t)k;
                picked_sq = (int8_t)k;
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
                picked_col = (int8_t)k;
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
            picked_sq = picked_col = -1;
            new_four_c4();
            cmsg_kind = CM_INIT;
            set_dirty = 1;
            app_say("BANISHED", "");
            break;
        case B_SEQ:
            page ^= 1u;
            app_say("KEYS", page ? "TUNE" : "OXO");
            break;
        case B_OCTDN:                                /* the table: witches, games, key */
            view = 0;
            app_say("SCREEN", "TABLE");
            break;
        case B_OCTUP:                                /* the pattern: the sequencer grid and scope */
            view = 1;
            app_say("SCREEN", "PATTERN");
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
              key_mirror());
    plat_lights_mid(0u, running ? 1u << KEY_WHITE[cur_step & 15u] : 0u);   /* the step now playing */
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

#define GRID_X0 30
#define GRID_TOP 56
#define GRID_ROW 34
#define GRID_W 9
#define GRID_H 132
#define SCOPE_HI 201
#define SCOPE_LO 227
#define C_RULE   RGB(160, 130, 90)       /* faded ink: empty cells, rules, quiet labels */
#define C_MID    RGB(120, 102, 74)       /* the beat numerals when they are not the current beat */
#define C_VERM   RGB(170, 40, 20)        /* the pattern's playhead */
#define C_SELRED RGB(160, 28, 18)        /* the square / column the keys have chosen */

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

/* the bare parchment of the page: art.h's paper tone, its grain and its edge shading. Covers the
 * parts a screen does not need: the pattern's strip on the table screen, and the whole page but
 * the title on the pattern screen. x0..x1, y0..y1 inclusive, inside the page's frame. */
static void draw_paper(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    int32_t x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            int32_t dx = x < 237 - x ? x - 2 : 237 - x, dy = y < 237 - y ? y - 2 : 237 - y;
            int32_t d = dx < dy ? dx : dy, s, n, r, g, b;
            uint32_t h = (uint32_t)x * 2654435761u ^ (uint32_t)y * 2246822519u;
            uint16_t c;
            if (d < 0)
                d = 0;
            s = d >= 8 ? 256 : d * 32;               /* 0 at the frame, 256 from 8 px in */
            h ^= h >> 15;
            h *= 3266489917u;
            h ^= h >> 16;
            n = (int32_t)(h & 15u) - 7;              /* the grain, -7..+8 */
            r = (172 * (256 - s) + (228 + n) * s) >> 8;
            g = (143 * (256 - s) + (207 + n) * s) >> 8;
            b = (98 * (256 - s) + (160 + n) * s) >> 8;
            c = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            cv_px[(uint32_t)y * 240u + (uint32_t)x] = swap16(c);
        }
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
    if (picked_sq >= 0 && picked_sq < 9) {           /* the square the keys chose: a red inset border */
        int32_t cx = ART_CELL[picked_sq][0], cy = ART_CELL[picked_sq][1];
        cv_rect(cx - 9, cy - 9, 19, 2, C_SELRED);
        cv_rect(cx - 9, cy + 8, 19, 2, C_SELRED);
        cv_rect(cx - 9, cy - 9, 2, 19, C_SELRED);
        cv_rect(cx + 8, cy - 9, 2, 19, C_SELRED);
    }
    if (picked_col >= 0 && picked_col < 7) {         /* the column the keys chose: a red border round it */
        int32_t cx = ART_HOLE[picked_col][0];
        int32_t yt = ART_HOLE[5 * 7 + picked_col][1], yb = ART_HOLE[picked_col][1];
        int32_t x0 = cx - 5, y0 = yt - 5, w = 11, h = yb + 5 - y0 + 1;
        cv_rect(x0, y0, w, 2, C_SELRED);
        cv_rect(x0, y0 + h - 2, w, 2, C_SELRED);
        cv_rect(x0, y0, 2, h, C_SELRED);
        cv_rect(x0 + w - 2, y0, 2, h, C_SELRED);
    }
}

/* the parchment tag between the two boards: the step now playing, and the last note and its release */
static void draw_readout(void)
{
    static const char *const REL[7] = {"\xbd", "1", "2", "3", "4", "6", "8"};
    char t[16], a[16], b[16];
    int32_t w;
    draw_paper(88, 120, 127, 167);
    cv_rect(88, 120, 40, 1, C_INK);
    cv_rect(88, 167, 40, 1, C_INK);
    cv_rect(88, 120, 1, 48, C_INK);
    cv_rect(127, 120, 1, 48, C_INK);
    t[0] = 0;
    text_cat(t, "Step ");
    cat_int(t, (int32_t)(running ? cur_step : prep_step) + 1);
    w = fell_w(&FELL_SC, t);
    fell_text(108 - w / 2, 125, &FELL_SC, t, C_INK);
    a[0] = 0;
    b[0] = 0;
    if (cmsg_kind == CM_NOTE) {
        char c[2];
        c[0] = ROWNOTE_NAME[cmsg_row < 6u ? cmsg_row : 0u];
        c[1] = 0;
        text_cat(a, "Note ");
        text_cat(a, c);
        text_cat(b, "Rel ");
        text_cat(b, REL[cmsg_col < 7u ? cmsg_col : 0u]);
    } else {
        text_cat(a, "Note -");
        text_cat(b, "Rel -");
    }
    w = fell_w(&FELL_SC, a);
    fell_text(108 - w / 2, 137, &FELL_SC, a, C_INK);
    w = fell_w(&FELL_SC, b);
    fell_text(108 - w / 2, 149, &FELL_SC, b, C_INK);
}

static void centred(int32_t cx, int32_t y, const char *s, uint16_t c)
{
    fell_text(cx - fell_w(&FELL_IT, s) / 2, y, &FELL_IT, s, c);
}

/* The italic line. On the table one hint is centred: the turn, the result, or the last note; on the
 * pattern screen two lines are anchored to the grid (the turn at x=30, the last note ending at x=231).
 * A control's own message (red) replaces either for a moment. */
static void draw_msgs(int32_t y, int anchored)
{
    static const char *const REL[7] = {"\xbd", "1", "2", "3", "4", "6", "8"};
    char t[64], u[64];
    uint32_t i;
    t[0] = 0;
    u[0] = 0;
    if (plat_ms() < ui.msg_until) {                  /* what a control just did */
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
    } else if (running) {
        text_cat(t, np == 1u ? "Agatha ponders" : "Morwen ponders");
    } else {
        text_cat(t, "Press Play to wake");
    }
    switch (cmsg_kind) {
    case CM_NOTE: {
        char c[2];
        c[0] = ROWNOTE_NAME[cmsg_row < 6u ? cmsg_row : 0u];
        c[1] = 0;
        text_cat(u, "Note ");
        text_cat(u, c);
        text_cat(u, ", release ");
        text_cat(u, REL[cmsg_col < 7u ? cmsg_col : 0u]);
        if (cmsg_bound && !nover)
            text_cat(u, " (bound)");
        break;
    }
    case CM_JOINS:
        text_cat(u, cmsg_who == 1u ? "Agatha joins four" : "Morwen joins four");
        break;
    case CM_FULL:
        text_cat(u, "The board is full");
        break;
    default:
        text_cat(u, "Row is note, column release");
        break;
    }
    if (anchored) {
        int32_t w;
        fell_text(GRID_X0, y, &FELL_IT, t, C_INK);
        if (u[0]) {
            w = fell_w(&FELL_IT, u);
            fell_text(232 - w, y, &FELL_IT, u, C_INK);
        }
        return;
    }
    if (!nover && running) {
        if (cmsg_kind == CM_JOINS || cmsg_kind == CM_FULL) {
            t[0] = 0;
            text_cat(t, u);
        } else if (cmsg_kind == CM_NOTE && u[0]) {
            if (u[0] >= 'A' && u[0] <= 'Z')
                u[0] = (char)(u[0] + 32);
            text_cat(t, ", ");
            text_cat(t, u);
        }
    }
    centred(120, y, t, C_INK);
}

/* one stat of the key: name at the left of its column, the count right-aligned; the witch whose turn
 * it is gets a > before her name and an underline under it */
static void stat_row(int32_t x0, int32_t x1, int32_t y, const char *name, int32_t n, uint16_t col, int marker)
{
    char num[12];
    int32_t end, w;
    int_text(n, num);
    if (marker)
        fell_text(x0 - 8, y, &FELL_SC, ">", col);
    end = fell_text(x0, y, &FELL_SC, name, col);
    w = fell_w(&FELL_SC, num);
    fell_text(x1 - w, y, &FELL_SC, num, col);
    if (marker)
        cv_rect(x0, y + 12, end - x0, 1, col);
}

/* the key, two rows: who wins what and how often, and Tune's note count */
static void draw_key(void)
{
    int ag = !nover && np == 1u, mo = !nover && np == 2u;
    stat_row(13, 112, 193, "Agatha: beep", (int32_t)set.wins[0], C_RED, ag);
    stat_row(128, 230, 193, "Morwen: snare", (int32_t)set.wins[1], C_INK, mo);
    stat_row(13, 112, 210, "Draw: kick", (int32_t)set.wins[2], C_GREEN, 0);
    stat_row(128, 230, 210, "Tune: notes", (int32_t)set.nnotes, C_PLUM, 0);
}

/* the column's x on the pattern screen: 9 px cells, 3 px inside a beat's steps, 11 px between beats */
static int32_t grid_x(int s)
{
    return GRID_X0 + s * 12 + (s / 4) * 4;
}

/* the pattern screen's grid: four tracks (Beep, Snare, Kick, Tune) across sixteen steps, in four beats
 * marked I-IV. Empty cells are a faded outline, an event is a solid cell with a dark edge; the step
 * now playing has a 2 px vermilion frame and a triangle, and flashes an inset in its lit cells */
static void draw_grid(void)
{
    static const uint16_t COL[4] = {C_RED, C_INK, C_GREEN, C_PLUM};
    static const char *const NAME[4] = {"Beep", "Snare", "Kick", "Tune"};
    static const char *const BEAT[4] = {"I", "II", "III", "IV"};
    int t, s, i;
    for (t = 0; t < 4; t++) {
        int32_t cx = (grid_x(t * 4) + grid_x(t * 4 + 3) + GRID_W) / 2, w = fell_w(&FELL_SC, BEAT[t]);
        fell_text(cx - w / 2, 42, &FELL_SC, BEAT[t], (running && (cur_step >> 2) == t) ? C_INK : C_MID);
    }
    for (t = 0; t < 4; t++) {
        int32_t y = GRID_TOP + t * GRID_ROW, w = fell_w(&FELL_SC, NAME[t]);
        fell_text(25 - w, y + 7, &FELL_SC, NAME[t], C_INK);
        cv_rect(26, y + 1, 2, 24, COL[t]);
        for (s = 0; s < 16; s++) {
            int32_t x = grid_x(s);
            cv_rect(x, y, GRID_W, 1, C_RULE);
            cv_rect(x, y + 25, GRID_W, 1, C_RULE);
            cv_rect(x, y, 1, 26, C_RULE);
            cv_rect(x + GRID_W - 1, y, 1, 26, C_RULE);
        }
    }
    for (i = 0; i < set.nhits; i++) {
        int32_t x = grid_x(set.hits[i].step), y = GRID_TOP + set.hits[i].type * GRID_ROW;
        cv_rect(x, y, GRID_W, 26, COL[set.hits[i].type]);
    }
    for (i = 0; i < set.nnotes; i++) {
        int32_t x = grid_x(set.notes[i].step), y = GRID_TOP + 3 * GRID_ROW;
        cv_rect(x, y, GRID_W, 26, COL[3]);
    }
    if (!running)
        return;
    for (t = 0; t < 4; t++) {                        /* a lit cell on the step playing flashes an inset */
        int on = 0;
        if (t < 3) {
            for (i = 0; i < set.nhits; i++)
                if (set.hits[i].type == t && set.hits[i].step == cur_step)
                    on = 1;
        } else {
            for (i = 0; i < set.nnotes; i++)
                if (set.notes[i].step == cur_step)
                    on = 1;
        }
        if (on) {
            int32_t x = grid_x(cur_step), y = GRID_TOP + t * GRID_ROW;
            cv_rect(x + 1, y + 1, GRID_W - 2, 1, C_PAPER);
            cv_rect(x + 1, y + 24, GRID_W - 2, 1, C_PAPER);
            cv_rect(x + 1, y + 1, 1, 24, C_PAPER);
            cv_rect(x + GRID_W - 2, y + 1, 1, 24, C_PAPER);
        }
    }
    {
        int32_t x = grid_x(cur_step), y0 = GRID_TOP - 2;
        cv_rect(x - 2, y0, 13, 2, C_VERM);
        cv_rect(x - 2, y0 + GRID_H - 2, 13, 2, C_VERM);
        cv_rect(x - 2, y0, 2, GRID_H, C_VERM);
        cv_rect(x + GRID_W, y0, 2, GRID_H, C_VERM);
        cv_rect(x + 2, 49, 5, 1, C_VERM);
        cv_rect(x + 3, 50, 3, 1, C_VERM);
        cv_rect(x + 4, 51, 1, 1, C_VERM);
    }
}

/* the 1-bit scope on the pattern screen, framed to the grid's width: rules at y 194 and 234, a dotted
 * midline at 214, the trace 2 px thick between y 201 and 227 */
static void draw_scope(void)
{
    uint16_t n = trace_disp_n, i;
    int32_t prev_y = SCOPE_LO, xh;
    cv_rect(GRID_X0, 194, 205, 1, C_INK);
    cv_rect(GRID_X0, 234, 205, 1, C_INK);
    for (xh = GRID_X0; xh <= GRID_X0 + 200; xh += 4)
        cv_rect(xh, 214, 1, 1, C_RULE);
    for (i = 0; i < n; i++) {
        int32_t x = GRID_X0 + 2 + (int32_t)(((uint32_t)i * 201u) / n);
        int32_t y = trace_disp[i] ? SCOPE_HI : SCOPE_LO;
        if (y != prev_y) {
            int32_t y0 = y < prev_y ? y : prev_y, y1 = y < prev_y ? prev_y : y;
            cv_rect(x, y0, 1, y1 - y0 + 2, C_INK);
        } else {
            cv_rect(x, y, 1, 2, C_INK);
        }
        prev_y = y;
    }
}

static void draw(void)
{
    draw_background();
    if (view == 0u) {                                /* the table: witches, games, readout, hint, key */
        draw_pieces();
        draw_readout();
        draw_msgs(182, 0);
        draw_paper(2, 205, 237, 237);                /* the pattern has its own screen */
        draw_key();
        draw_arm(0);
        draw_arm(1);
    } else {                                         /* the pattern: status, beats, grid, scope */
        draw_paper(2, 14, 237, 237);                 /* the title band stays */
        draw_msgs(24, 1);
        cv_rect(GRID_X0, 41, 205, 1, C_RULE);        /* the rule under the status line, a 5x5 diamond */
        cv_rect(130, 39, 1, 1, C_RULE);
        cv_rect(129, 40, 3, 1, C_RULE);
        cv_rect(128, 41, 5, 1, C_RULE);
        cv_rect(129, 42, 3, 1, C_RULE);
        cv_rect(130, 43, 1, 1, C_RULE);
        draw_grid();
        draw_scope();
        fell_text(25 - fell_w(&FELL_SC, "Wave"), 208, &FELL_SC, "Wave", C_INK);
    }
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
    else if (!strcmp(what, "view"))
        *got = view;
    else if (!strcmp(what, "track"))
        *got = track_sel;
    else if (!strcmp(what, "keys"))
        *got = (int)key_mirror();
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
