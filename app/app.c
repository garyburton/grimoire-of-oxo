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
/* the browser's palette, on parchment */
#define C_PAPER   RGB(232, 214, 168)
#define C_PAPER_L RGB(248, 236, 206)
#define C_PAPER_D RGB(201, 165, 100)
#define C_WOOD    RGB(182, 138, 82)
#define C_WOOD_D  RGB(138, 103, 48)
#define C_INK     RGB(43, 26, 14)
#define C_RED     RGB(142, 31, 18)
#define C_RED_L   RGB(179, 58, 34)
#define C_OCHRE   RGB(197, 138, 28)
#define C_OCHRE_L RGB(227, 176, 74)
#define C_PLUM    RGB(92, 35, 80)
#define C_GREEN   RGB(63, 90, 34)
#define C_GOLD    RGB(217, 164, 65)
#define C_GRAIN   RGB(160, 120, 66)

#define NC_X0 14
#define NC_Y0 68
#define NC_CELL 18
#define C4_X0 149
#define C4_Y0 64
#define C4_CW 11
#define C4_CH 10

static void fill_tri_v(int32_t cx, int32_t top, int32_t base_y, int32_t half, uint16_t c)
{
    int32_t y, hgt = base_y - top;
    for (y = top; y <= base_y; y++) {
        int32_t h = hgt > 0 ? (half * (y - top) + hgt / 2) / hgt : 0;
        cv_rect(cx - h, y, 2 * h + 1, 1, c);
    }
}

static void fill_nose(int32_t base_x, int32_t tip_x, int32_t cy, int32_t half, uint16_t c)
{
    int32_t len = tip_x - base_x, ad = len < 0 ? -len : len, i;
    if (!ad)
        return;
    for (i = 0; i <= ad; i++) {
        int32_t x = base_x + (len < 0 ? -i : i);
        int32_t h = (half * (ad - i) + ad / 2) / ad;
        cv_rect(x, cy - h, 1, 2 * h + 1, c);
    }
}

static void fill_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy, w;
    for (dy = -r; dy <= r; dy++) {
        w = (int32_t)(fm_sqrtf((float)(r * r - dy * dy)) + 0.2f);
        cv_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

static void ring_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    for (dy = -r; dy <= r; dy++) {
        int32_t v = r * r - dy * dy;
        int32_t w = v > 0 ? (int32_t)(fm_sqrtf((float)v) + 0.3f) : 0;
        if (dy == -r || dy == r)
            cv_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
        else {
            cv_rect(cx - w, cy + dy, 1, 1, c);
            cv_rect(cx + w, cy + dy, 1, 1, c);
        }
    }
}

static void fill_trap(int32_t y0, int32_t y1, int32_t xl0, int32_t xr0, int32_t xl1, int32_t xr1, uint16_t c)
{
    int32_t y, h = y1 - y0;
    for (y = y0; y <= y1; y++) {
        int32_t t = y - y0;
        int32_t d = h > 0 ? h : 1;
        int32_t xl = xl0 + ((xl1 - xl0) * t) / d;
        int32_t xr = xr0 + ((xr1 - xr0) * t) / d;
        cv_rect(xl, y, xr - xl + 1 >= 1 ? xr - xl + 1 : 1, 1, c);
    }
}

static void star4(int32_t x, int32_t y, int32_t s, uint16_t c)
{
    cv_rect(x - s, y, 2 * s + 1, 1, c);
    cv_rect(x, y - s, 1, 2 * s + 1, c);
}

static void thick_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, int32_t w)
{
    int32_t i;
    for (i = 0; i < w; i++) {
        cv_line(x0 + i, y0, x1 + i, y1, c);
        cv_line(x0, y0 + i, x1, y1 + i, c);
    }
}

static int step_has_event(uint8_t s)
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

/* the sky and the two witches, y 16..64; their bodies go behind the table */
static void draw_sky_witches(void)
{
    int32_t i;
    /* crescent moon, stars, bat */
    fill_disc(128, 30, 9, C_OCHRE);
    fill_disc(133, 27, 8, C_PAPER);
    star4(104, 22, 2, C_OCHRE);
    star4(150, 24, 2, C_OCHRE);
    star4(96, 42, 1, C_OCHRE);
    star4(154, 44, 1, C_OCHRE);
    star4(112, 18, 1, C_OCHRE);
    cv_line(140, 40, 135, 37, C_INK);
    cv_line(140, 40, 145, 37, C_INK);
    cv_rect(139, 39, 3, 2, C_INK);

    /* Agatha (left): black hat with a red band, ochre hair, cream face, black robe */
    fill_trap(38, 62, 14, 20, 6, 16, C_OCHRE);       /* hair */
    cv_line(10, 42, 8, 60, C_WOOD_D);
    cv_line(15, 44, 12, 60, C_WOOD_D);
    fill_tri_v(28, 16, 34, 22, C_INK);               /* hat */
    cv_rect(6, 33, 46, 4, C_INK);                    /* brim */
    cv_rect(14, 29, 28, 3, C_RED);                   /* band */
    cv_rect(22, 39, 22, 16, C_PAPER_L);              /* face */
    fill_trap(54, 61, 23, 42, 29, 36, C_PAPER_L);    /* chin */
    fill_nose(44, 57, 49, 3, C_PAPER_L);             /* nose, pointing right */
    cv_line(45, 53, 56, 50, C_INK);
    cv_rect(38, 45, 2, 2, C_INK);                    /* eye */
    cv_line(33, 56, 41, 55, C_INK);                  /* smile */
    fill_trap(56, 64, 16, 48, 4, 62, C_INK);         /* robe */
    for (i = 0; i < 5; i++)
        cv_line(12 + i * 10, 58, 6 + i * 10, 64, C_PAPER_D);   /* hatching */

    /* Morwen (right): tall hat with an ochre band, cream hair, plum robe */
    fill_trap(38, 62, 222, 230, 216, 236, C_PAPER_L);   /* hair */
    fill_tri_v(210, 16, 34, 22, C_INK);              /* hat */
    cv_rect(188, 33, 46, 4, C_INK);                  /* brim */
    cv_rect(196, 29, 28, 3, C_OCHRE);                /* band */
    cv_rect(192, 39, 22, 16, C_PAPER_L);             /* face */
    fill_trap(54, 61, 194, 213, 200, 207, C_PAPER_L);   /* chin */
    fill_nose(192, 179, 49, 3, C_PAPER_L);           /* nose, pointing left */
    cv_line(180, 50, 191, 53, C_INK);
    cv_rect(200, 45, 2, 2, C_INK);                   /* eye */
    cv_line(203, 56, 211, 55, C_INK);                /* smile */
    fill_trap(56, 64, 192, 224, 178, 236, C_PLUM);   /* robe */
    for (i = 0; i < 4; i++)
        cv_line(196 + i * 10, 58, 200 + i * 10, 64, C_PAPER_D);
}

/* the table, the candle, the cauldron and bottles, y 64..128 */
static void draw_table(void)
{
    int32_t i;
    cv_rect(0, 64, 240, 60, C_WOOD);
    cv_rect(0, 64, 240, 1, C_INK);
    for (i = 0; i < 6; i++)
        cv_line(0, 70 + i * 9, 240, 70 + i * 9 + (i & 1), C_GRAIN);   /* grain */
    cv_rect(0, 124, 240, 4, C_WOOD_D);               /* apron */
    cv_rect(0, 124, 240, 1, C_INK);
    cv_rect(0, 128, 240, 1, C_INK);
    cv_rect(3, 129, 6, 8, C_WOOD_D);                 /* legs */
    cv_rect(231, 129, 6, 8, C_WOOD_D);
    cv_rect(3, 129, 6, 1, C_INK);
    cv_rect(231, 129, 6, 1, C_INK);

    /* the candle, in the middle (its flame flares on a step with a hit or a note) */
    {
        int flare = running && step_has_event(cur_step);
        cv_rect(106, 108, 16, 5, C_OCHRE);           /* holder */
        cv_rect(109, 104, 10, 4, C_OCHRE);
        cv_rect(107, 84, 10, 22, C_PAPER_L);         /* candle */
        cv_rect(107, 84, 1, 22, C_INK);
        cv_rect(116, 84, 1, 22, C_INK);
        cv_rect(111, 80, 2, 5, C_INK);               /* wick */
        if (flare) {
            fill_tri_v(112, 68, 82, 7, C_OCHRE);
            fill_tri_v(112, 73, 82, 4, C_OCHRE_L);
        } else {
            fill_tri_v(112, 74, 82, 5, C_OCHRE);
            fill_tri_v(112, 77, 82, 2, C_OCHRE_L);
        }
    }
    /* the cauldron (left of the candle) */
    fill_disc(89, 108, 11, C_INK);
    cv_rect(77, 96, 25, 4, C_PAPER_D);
    cv_rect(77, 96, 25, 1, C_INK);
    cv_rect(81, 117, 4, 3, C_INK);
    cv_rect(93, 117, 4, 3, C_INK);
    cv_rect(86, 90, 2, 2, C_OCHRE_L);
    cv_rect(92, 86, 2, 2, C_OCHRE_L);
    cv_rect(88, 82, 2, 2, C_PAPER_L);
    /* the bottle and the jar (right of the candle) */
    cv_rect(127, 100, 9, 15, C_WOOD_D);
    cv_rect(130, 91, 3, 9, C_WOOD_D);
    cv_rect(127, 100, 9, 1, C_INK);
    cv_rect(127, 100, 1, 15, C_INK);
    cv_rect(135, 100, 1, 15, C_INK);
    fill_disc(142, 110, 5, C_PAPER_L);
    ring_disc(142, 110, 5, C_INK);
    cv_rect(140, 101, 5, 2, C_PAPER_D);
}

static void draw_nc_board(void)
{
    int32_t r, c, i;
    uint16_t frame = page == 0 ? C_RED : C_INK;
    cv_rect(NC_X0 - 3, NC_Y0 - 3, NC_CELL * 3 + 6, NC_CELL * 3 + 6, frame);
    cv_rect(NC_X0 - 2, NC_Y0 - 2, NC_CELL * 3 + 4, NC_CELL * 3 + 4, C_INK);
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++) {
            i = r * 3 + c;
            cv_rect(NC_X0 + c * NC_CELL, NC_Y0 + r * NC_CELL, NC_CELL, NC_CELL,
                    (nmask >> i) & 1u ? C_GOLD : C_PAPER_L);
        }
    for (i = 1; i < 3; i++) {
        cv_rect(NC_X0 + i * NC_CELL - 1, NC_Y0, 2, NC_CELL * 3, C_INK);
        cv_rect(NC_X0, NC_Y0 + i * NC_CELL - 1, NC_CELL * 3, 2, C_INK);
    }
    for (i = 0; i < 9; i++) {
        int32_t cx = NC_X0 + (i % 3) * NC_CELL + NC_CELL / 2;
        int32_t cy = NC_Y0 + (i / 3) * NC_CELL + NC_CELL / 2;
        if (nb[i] == 1u) {                           /* X, red */
            thick_line(cx - 5, cy - 5, cx + 5, cy + 5, C_RED, 2);
            thick_line(cx + 5, cy - 5, cx - 5, cy + 5, C_RED, 2);
        } else if (nb[i] == 2u) {                    /* O, ink */
            ring_disc(cx, cy, 5, C_INK);
            ring_disc(cx, cy, 4, C_INK);
        }
    }
}

static void draw_c4_board(void)
{
    int32_t d, c, r, idx;
    uint16_t frame = page == 1 ? C_RED : C_INK;
    cv_rect(C4_X0 - 3, C4_Y0 - 3, 7 * C4_CW + 6, 6 * C4_CH + 6, frame);
    cv_rect(C4_X0 - 2, C4_Y0 - 2, 7 * C4_CW + 4, 6 * C4_CH + 4, C_PAPER_D);
    for (d = 0; d < 6; d++)
        for (c = 0; c < 7; c++) {
            int32_t cx = C4_X0 + c * C4_CW + C4_CW / 2;
            int32_t cy = C4_Y0 + d * C4_CH + C4_CH / 2;
            r = 5 - d;
            idx = r * 7 + c;
            if (!cg[idx]) {
                fill_disc(cx, cy, 4, C_PAPER);
                ring_disc(cx, cy, 4, C_INK);
            } else if (cg[idx] == 1u) {
                fill_disc(cx, cy, 4, C_RED);
                cv_line(cx - 2, cy + 2, cx + 2, cy - 2, C_RED_L);
            } else {
                fill_disc(cx, cy, 4, C_OCHRE);
                cv_line(cx - 2, cy + 2, cx + 2, cy - 2, C_OCHRE_L);
            }
            if (clast == idx)
                ring_disc(cx, cy, 5, C_INK);
        }
}

/* the witches' arms reaching for a newly placed mark or disc (320 ms, as the browser) */
static void draw_arms(void)
{
    int w;
    uint32_t now = plat_ms();
    for (w = 0; w < 2; w++) {
        int32_t tx, ty;
        uint16_t col;
        if (arm_where[w] < 0 || (int32_t)(arm_until[w] - now) <= 0)
            continue;
        if (arm_where[w] < 100) {
            int i = arm_where[w];
            tx = NC_X0 + (i % 3) * NC_CELL + NC_CELL / 2;
            ty = NC_Y0 + (i / 3) * NC_CELL + NC_CELL / 2;
        } else {
            int idx = arm_where[w] - 100;
            tx = C4_X0 + (idx % 7) * C4_CW + C4_CW / 2;
            ty = C4_Y0 + (5 - idx / 7) * C4_CH + C4_CH / 2;
        }
        col = w == 0 ? C_INK : C_PLUM;
        thick_line(w == 0 ? 48 : 192, 62, tx, ty, col, 2);
        fill_disc(tx, ty, 2, C_PAPER_L);
        ring_disc(tx, ty, 2, C_INK);
    }
}

static void draw_msgs(void)
{
    char t[48];
    uint32_t now = plat_ms();
    if (now < ui.msg_until) {                        /* a transient say message */
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        cv_text(6, 130, &FONT_T, t, C_RED);
        return;
    }
    t[0] = 0;
    if (nover) {
        text_cat(t, nmask ? (np == 1u ? "AGATHA WINS: BEEP" : "MORWEN WINS: SNARE") : "A DRAW: A KICK");
        if (set.locked)
            text_cat(t, " BOUND");
    } else {
        int any = 0, i;
        for (i = 0; i < 9; i++)
            if (nb[i])
                any = 1;
        text_cat(t, any || running ? (np == 1u ? "AGATHA PONDERS" : "MORWEN PONDERS") : "PRESS PLAY TO WAKE");
    }
    cv_text(12, 130, &FONT_T, t, C_INK);

    t[0] = 0;
    switch (cmsg_kind) {
    case CM_NOTE: {
        char c[2];
        c[0] = ROWNOTE_NAME[cmsg_row < 6u ? cmsg_row : 0u];
        c[1] = 0;
        text_cat(t, "NOTE ");
        text_cat(t, c);
        text_cat(t, ", REL ");
        text_cat(t, cmsg_col == 0u ? "0.5" : cmsg_col == 1u ? "1" : cmsg_col == 2u ? "2" : cmsg_col == 3u ? "3"
                      : cmsg_col == 4u ? "4" : cmsg_col == 5u ? "6" : "8");
        if (cmsg_bound)
            text_cat(t, " BOUND");
        break;
    }
    case CM_JOINS:
        text_cat(t, cmsg_who == 1u ? "AGATHA JOINS FOUR" : "MORWEN JOINS FOUR");
        break;
    case CM_FULL:
        text_cat(t, "THE BOARD IS FULL");
        break;
    default:
        text_cat(t, "ROW=NOTE COL=RELEASE");
        break;
    }
    cv_text(228 - text_w(&FONT_T, t), 130, &FONT_T, t, C_PLUM);
}

static void draw_grid(void)
{
    static const char *const LABEL[4] = {"BEEP", "SNARE", "KICK", "TUNE"};
    static const uint16_t COL[4] = {C_RED, C_INK, C_GREEN, C_PLUM};
    int t, s;
    int8_t cur = running ? (int8_t)cur_step : -1;
    for (t = 0; t < 4; t++) {
        int32_t y = 142 + t * 12;
        cv_text(6, y, &FONT_T, LABEL[t], COL[t]);
        for (s = 0; s < 16; s++) {
            int32_t x = 44 + s * 12, i;
            int on = 0;
            if (t < 3) {
                for (i = 0; i < set.nhits; i++)
                    if (set.hits[i].step == s && set.hits[i].type == t)
                        on = 1;
            } else {
                for (i = 0; i < set.nnotes; i++)
                    if (set.notes[i].step == s)
                        on = 1;
            }
            if (on) {
                cv_rect(x, y + 1, 11, 9, COL[t]);
            } else {
                cv_rect(x, y + 1, 11, 1, C_INK);
                cv_rect(x, y + 9, 11, 1, C_INK);
                cv_rect(x, y + 1, 1, 9, C_INK);
                cv_rect(x + 10, y + 1, 1, 9, C_INK);
            }
            if (s == cur) {
                cv_rect(x - 1, y, 13, 1, C_RED);
                cv_rect(x - 1, y + 10, 13, 1, C_RED);
                cv_rect(x - 1, y, 1, 11, C_RED);
                cv_rect(x + 11, y, 1, 11, C_RED);
            }
            if (s % 4 == 0 && s > 0)
                cv_rect(x - 2, y, 1, 11, C_INK);
        }
    }
}

static void draw_scope(void)
{
    uint16_t n = trace_disp_n, i;
    int32_t prev_y = 209;
    cv_rect(0, 191, 240, 1, C_INK);
    cv_rect(0, 212, 240, 1, C_INK);
    if (!n) {
        cv_rect(0, 209, 240, 1, C_INK);
        return;
    }
    for (i = 0; i < n; i++) {
        int32_t x = (int32_t)((uint32_t)i / TRACE_STEP);
        int32_t y = trace_disp[i] ? 195 : 209;
        if (y != prev_y)
            cv_line(x, prev_y, x, y, C_INK);
        cv_pset(x, y, C_INK);
        prev_y = y;
    }
}

static void draw_footer(void)
{
    char t[48];
    t[0] = 0;
    cat_int(t, set.bpm);
    text_cat(t, " BPM  CUN ");
    cat_int(t, set.skill);
    text_cat(t, "%  KEYS ");
    text_cat(t, page ? "TUNE" : "OXO");
    text_cat(t, "  A");
    cat_int(t, set.wins[0]);
    text_cat(t, " M");
    cat_int(t, set.wins[1]);
    text_cat(t, " D");
    cat_int(t, set.wins[2]);
    cv_text(6, 215, &FONT_T, t, C_INK);

    t[0] = 0;
    text_cat(t, "K1 MRK ");
    cat_int(t, set.rate);
    text_cat(t, "  K2 DSC ");
    cat_int(t, set.rate4);
    text_cat(t, "  K3 HIT ");
    cat_int(t, set.keep);
    text_cat(t, "  K4 NOT ");
    cat_int(t, set.keepm);
    cv_text(6, 227, &FONT_T, t, C_INK);
}

static void draw(void)
{
    const char *title = "GRIMOIRE OF OXO-48K";
    cv_begin(240, 240, C_PAPER);
    cv_text((240 - text_w(&FONT_B, title)) / 2, 0, &FONT_B, title, C_RED);
    draw_sky_witches();
    draw_table();
    draw_nc_board();
    draw_c4_board();
    draw_arms();
    draw_msgs();
    draw_grid();
    draw_scope();
    draw_footer();
    cv_blit(0, 0);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_PAPER);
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
    if ((running || (int32_t)(arm_until[0] - now) > 0 || (int32_t)(arm_until[1] - now) > 0) && now - last_draw >= 33u) {
        last_draw = now;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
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
