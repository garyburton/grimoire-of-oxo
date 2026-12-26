/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Gary Burton */
/* oxo_engine.c — the 1-bit beeper, the two board games and the 16-step pattern.
 * Included by app.c (unity style, before the UI): the browser app's engine and games tick-for-tick
 * (docs/PORT.md). Uses `set` (the live settings and pattern) from app.c. */

#define SR_HZ 44100.0f
#define TICK_RATE 109375.0f          /* 3500000 / 32: one tick of a 3.5 MHz Z80 */
#define NSTEPS 16u
#define MAXHITS 32u
#define MAXNOTES 16u
#define TRACE_LEN 1440u
#define TRACE_STEP (TRACE_LEN / 240u)

enum { T_BEEP = 0, T_SNARE, T_KICK, T_MEL, NTYPES };

/* the browser's pitches, row by row (bottom to top) and square by square (row-major) */
static const float NOTES[9] = {523.25f, 587.33f, 659.25f, 783.99f, 880.0f, 1046.5f, 1174.66f, 1318.5f, 1568.0f};
static const float ROWNOTES[6] = {220.0f, 261.63f, 293.66f, 329.63f, 392.0f, 440.0f};
static const char ROWNOTE_NAME[6] = {'A', 'C', 'D', 'E', 'G', 'A'};
static const uint8_t REL2[7] = {1, 2, 4, 6, 8, 12, 16};   /* release in steps x2: 0.5, 1, 2, 3, 4, 6, 8 */

/* ------------------------------------------------------------------ beeper --- */
typedef struct {
    uint8_t type;
    uint32_t n, len, hold;
    float freq, ph;
} bvoice_t;
typedef struct {
    bvoice_t v[4];
    uint32_t tick, acc, lfsr;
    uint8_t nv, last;
} beeper_t;

static void beep_reset(beeper_t *B)
{
    B->nv = 0;
    B->tick = 0;
    B->acc = 0;
    B->lfsr = 0xACE1u;
    B->last = 0;
}

/* the browser's default lengths: Math.round(secs * RATE) */
static uint32_t beep_default_len(uint8_t type)
{
    return type == T_KICK ? 24063u : type == T_SNARE ? 37188u : 9844u;
}

/* a melody note's release in ticks: round(RELEASE[col] * 15 / bpm * RATE), exact integer rounding */
static uint32_t mel_len_ticks(uint8_t col, uint16_t bpm)
{
    uint32_t b = bpm ? bpm : 112u;
    return (REL2[col] * 1640625u + b) / (2u * b);
}

/* a step's length in samples at 44.1 kHz: round(44100 * 15 / bpm) */
static uint32_t step_samples(uint16_t bpm)
{
    uint32_t b = bpm ? bpm : 112u;
    return (1323000u + b) / (2u * b);
}

/* a melody audition's length in samples: round(44100 * (RELEASE[col] * 15 / bpm + 0.05)) */
static uint32_t mel_aud_samples(uint8_t col, uint16_t bpm)
{
    uint32_t b = bpm ? bpm : 112u;
    return (2u * 330750u * REL2[col] + b) / (2u * b) + 2205u;
}

static void beep_trigger(beeper_t *B, uint8_t type, float freq, uint32_t len)
{
    uint8_t i, w = 0;
    for (i = 0; i < B->nv; i++)
        if (B->v[i].type != type) {
            if (w != i)
                B->v[w] = B->v[i];
            w++;
        }
    B->nv = w;
    if (B->nv < 4u) {
        bvoice_t *v = &B->v[B->nv++];
        v->type = type;
        v->n = 0;
        v->len = len;
        v->freq = freq;
        v->ph = 0.0f;
        v->hold = 0;
    }
}

static uint8_t beep_voice_bit(beeper_t *B, bvoice_t *v)
{
    float p = (float)v->n / (float)v->len;
    uint8_t bit;
    if (v->type == T_SNARE) {
        uint32_t c = v->n % 11u;                    /* a new noise bit about 10 kHz */
        if (c == 0u) {
            uint32_t l = B->lfsr;
            B->lfsr = (l >> 1) ^ ((l & 1u) ? 0xB400u : 0u);
            if (B->lfsr & 1u) {                     /* pulse width stands in for volume */
                float hv = 11.0f * fm_powf(1.0f - p, 1.6f);
                uint32_t h = (uint32_t)hv;
                v->hold = (float)h < hv ? h + 1u : h;   /* ceil */
            } else {
                v->hold = 0;
            }
        }
        bit = c < v->hold ? 1u : 0u;
    } else {
        float f = v->type == T_KICK ? 45.0f + 160.0f * fm_expf(-(float)v->n / TICK_RATE / 0.03f) : v->freq;
        float duty;
        v->ph += f / TICK_RATE;
        if (v->ph >= 1.0f)
            v->ph -= 1.0f;
        duty = v->type == T_MEL ? 0.5f * (1.0f - p) * (1.0f - p)       /* release: pulse narrows to nothing */
             : 0.5f * (1.0f - (v->type == T_KICK ? 0.85f * p * p : 0.85f * p));
        bit = v->ph < duty ? 1u : 0u;
    }
    v->n++;
    return bit;
}

/* one tick: every voice advances, the output bit is one voice's, picked round-robin every 4 ticks */
static uint8_t beep_step(beeper_t *B)
{
    uint8_t n = B->nv, i, w = 0, out = 0, pick;
    if (!n)
        return 0;
    pick = (uint8_t)((B->tick++ >> 2) % n);
    for (i = 0; i < n; i++) {
        uint8_t b = beep_voice_bit(B, &B->v[i]);
        if (i == pick)
            out = b;
    }
    for (i = 0; i < n; i++)                         /* the finished voices go (order kept) */
        if (B->v[i].n < B->v[i].len) {
            if (w != i)
                B->v[w] = B->v[i];
            w++;
        }
    B->nv = w;
    return out;
}

/* one output sample: 109375/44100 ticks fall in it; their bits are averaged and halved */
static float beep_next(beeper_t *B, uint8_t *trace, uint16_t *tn, uint8_t *has1)
{
    uint32_t sum = 0, k = 0;
    B->acc += 109375u;
    while (B->acc >= 44100u) {
        B->acc -= 44100u;
        B->last = beep_step(B);
        sum += B->last;
        k++;
        if (trace && *tn < TRACE_LEN) {
            trace[*tn] = B->last;
            (*tn)++;
            if (B->last)
                *has1 = 1;
        }
    }
    return (k ? (float)sum / (float)k : (float)B->last) * 0.5f;
}

/* -------------------------------------------------------------- randomness --- */
static uint32_t oxo_rng = 0xACE1u;
static uint32_t rng_next(void)
{
    uint32_t x = oxo_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    oxo_rng = x;
    return x;
}
static float rng_f(void)                            /* [0,1), 24 bits */
{
    return (float)(rng_next() >> 8) * (1.0f / 16777216.0f);
}

/* ------------------------------------------------------------------- games --- */
static const uint8_t WIN_LINES[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6},
                                        {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};
static uint32_t POW3[9] = {1, 3, 9, 27, 81, 243, 729, 2187, 6561};
static uint8_t mmemo[39366] __attribute__((section(".pool")));   /* 3^9 x 2 minimax values (0 = unknown) */

static int win_line_i(const uint8_t *b)
{
    int k;
    for (k = 0; k < 8; k++)
        if (b[WIN_LINES[k][0]] && b[WIN_LINES[k][0]] == b[WIN_LINES[k][1]] && b[WIN_LINES[k][0]] == b[WIN_LINES[k][2]])
            return k;
    return -1;
}

/* noughts and crosses */
static uint8_t nb[9], np, nover, nstarter = 1;
static uint16_t nmask;                              /* the winning cells, for the highlight */

/* the sequencer's live bits the games use: prep_step is the next step to prepare (and while stopped the
 * step a forced Noughts win writes to, as the browser's `step`) */
static volatile uint8_t prep_step;                  /* defined below: the sequencer */

/* connect four: 7 columns x 6 rows, row 0 is the bottom */
static uint8_t cg[42], cp, cover, cstarter = 1, cwin;
static int8_t clast = -1;
static uint8_t entry;                               /* stopped: the next step a forced column writes */
static int8_t force_sq = -1, force_col = -1;        /* the forced next move (from the keys) */

/* the messages of the two games (the app formats them on the screen) */
enum { CM_INIT = 0, CM_NOTE, CM_JOINS, CM_FULL };
static uint8_t cmsg_kind = CM_INIT, cmsg_who, cmsg_row, cmsg_col, cmsg_bound;

/* the witches' reaching hands: who (0 Agatha, 1 Morwen), where (0..8 square, 100+idx disc), until ms */
static int16_t arm_where[2] = {-1, -1};
static uint32_t arm_until[2];
static void arm_reach(uint8_t who, int where)
{
    arm_where[who & 1u] = (int16_t)where;
    arm_until[who & 1u] = plat_ms() + 320u;
}

static void new_game_nc(void)
{
    memset(nb, 0, sizeof nb);
    np = nstarter;
    nover = 0;
    nmask = 0;
    nstarter = nstarter == 1u ? 2u : 1u;
}

static void new_four_c4(void)
{
    memset(cg, 0, sizeof cg);
    cp = cstarter;
    cover = 0;
    clast = -1;
    cwin = 0;
    cstarter = cstarter == 1u ? 2u : 1u;
}

/* minimax: the value for the player p about to move, memoised (as the browser's score) */
static int8_t mm_score(uint8_t *b, uint8_t p)
{
    int k = win_line_i(b), i;
    int32_t idx;
    int8_t best = -2;
    if (k >= 0)
        return -1;
    for (i = 0; i < 9; i++)
        if (!b[i])
            break;
    if (i == 9)
        return 0;
    idx = 0;
    for (i = 0; i < 9; i++)
        idx += (int32_t)b[i] * (int32_t)POW3[i];
    idx = idx * 2 + (int32_t)(p - 1u);
    if (mmemo[idx])
        return (int8_t)(mmemo[idx] - 2);
    for (i = 0; i < 9; i++)
        if (!b[i]) {
            int8_t v;
            b[i] = p;
            v = (int8_t)(-mm_score(b, p == 1u ? 2u : 1u));
            b[i] = 0;
            if (v > best)
                best = v;
        }
    mmemo[idx] = (uint8_t)(best + 2);
    return best;
}

static uint8_t choose_move(uint8_t p)
{
    uint8_t moves[9], nm = 0, i, j;
    for (i = 0; i < 9u; i++)
        if (!nb[i])
            moves[nm++] = i;
    if (rng_f() < (float)set.skill / 100.0f) {      /* cunning: consider only the best moves */
        int8_t vals[9], top = -2;
        for (j = 0; j < nm; j++) {
            nb[moves[j]] = p;
            vals[j] = (int8_t)(-mm_score(nb, p == 1u ? 2u : 1u));
            nb[moves[j]] = 0;
            if (vals[j] > top)
                top = vals[j];
        }
        for (i = 0, j = 0; j < nm; j++)
            if (vals[j] == top)
                moves[i++] = moves[j];
        nm = (uint8_t)i;
    }
    i = (uint8_t)(rng_f() * (float)nm);
    if (i >= nm)
        i = (uint8_t)(nm - 1u);
    return moves[i];
}

static int drop_col(int c)
{
    int r;
    for (r = 0; r < 6; r++)
        if (!cg[r * 7 + c])
            return r;
    return -1;
}

static int four_at(int r, int c, uint8_t p)
{
    static const int8_t D[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};
    int d, s, k, n;
    for (d = 0; d < 4; d++) {
        n = 1;
        for (s = 1; s >= -1; s -= 2)
            for (k = 1; k < 4; k++) {
                int y = r + D[d][0] * k * s, x = c + D[d][1] * k * s;
                if (y < 0 || y > 5 || x < 0 || x > 6 || cg[y * 7 + x] != p)
                    break;
                n++;
            }
        if (n >= 4)
            return 1;
    }
    return 0;
}

static uint8_t choose_col(uint8_t p)
{
    uint8_t open[7], no = 0, i;
    int c;
    for (c = 0; c < 7; c++)
        if (drop_col(c) >= 0)
            open[no++] = (uint8_t)c;
    if (rng_f() < (float)set.skill / 100.0f) {      /* win, else block */
        for (i = 0; i < 2u; i++) {
            uint8_t who = i == 0u ? p : (p == 1u ? 2u : 1u);
            for (c = 0; c < (int)no; c++)
                if (four_at(drop_col(open[c]), open[c], who))
                    return open[c];
        }
    }
    i = (uint8_t)(rng_f() * (float)no);
    if (i >= no)
        i = (uint8_t)(no - 1u);
    return open[i];
}

/* the pattern: hits (last N kept) and notes (one per step, last N kept) */
static void trim_hits(void)
{
    if (set.nhits > set.keep) {
        uint8_t drop = (uint8_t)(set.nhits - set.keep), i;
        for (i = 0; i < set.keep; i++)
            set.hits[i] = set.hits[i + drop];
        set.nhits = set.keep;
    }
}
static void trim_notes(void)
{
    if (set.nnotes > set.keepm) {
        uint8_t drop = (uint8_t)(set.nnotes - set.keepm), i;
        for (i = 0; i < set.keepm; i++)
            set.notes[i] = set.notes[i + drop];
        set.nnotes = set.keepm;
    }
}

static void add_hit(int slot, uint8_t type, float freq)
{
    uint8_t i, w = 0;
    if (set.locked)
        return;
    for (i = 0; i < set.nhits; i++)
        if (!(set.hits[i].step == (uint8_t)slot && set.hits[i].type == type)) {
            if (w != i)
                set.hits[w] = set.hits[i];
            w++;
        }
    set.nhits = w;
    if (set.nhits < MAXHITS) {
        hit_t *h = &set.hits[set.nhits++];
        h->step = (uint8_t)slot;
        h->type = type;
        h->freq = freq;
    }
    trim_hits();
}

static void nc_move(int at)
{
    int i, k;
    if (nover) {
        new_game_nc();
        return;
    }
    i = (force_sq >= 0 && !nb[force_sq]) ? force_sq : (int)choose_move(np);
    force_sq = -1;
    nb[i] = np;
    k = win_line_i(nb);
    if (k >= 0)
        nmask = (uint16_t)((1u << WIN_LINES[k][0]) | (1u << WIN_LINES[k][1]) | (1u << WIN_LINES[k][2]));
    else
        nmask = 0;
    arm_reach(np == 1u ? 0u : 1u, i);
    for (k = 0; k < 9 && nb[k]; k++)
        ;
    if (nmask || k == 9) {
        uint8_t res = nmask ? (np == 1u ? 0u : 1u) : 2u;   /* X, O, draw */
        nover = 1;
        set.wins[res]++;
        add_hit(at < 0 ? (int)prep_step : at, res == 0u ? T_BEEP : res == 1u ? T_SNARE : T_KICK, NOTES[i]);
    } else {
        np = np == 1u ? 2u : 1u;
    }
}

static void c4_move(int at)
{
    uint8_t who, c, r, i, w;
    if (cover) {
        new_four_c4();
        return;
    }
    if (force_col >= 0 && drop_col(force_col) >= 0)
        c = (uint8_t)force_col;
    else
        c = choose_col(cp);
    force_col = -1;
    who = cp;
    r = (uint8_t)drop_col(c);
    cg[r * 7u + c] = cp;
    clast = (int8_t)(r * 7u + c);
    if (!set.locked) {                              /* one note a step: the latest replaces it */
        for (i = 0, w = 0; i < set.nnotes; i++)
            if (set.notes[i].step != (uint8_t)at) {
                if (w != i)
                    set.notes[w] = set.notes[i];
                w++;
            }
        set.nnotes = w;
        if (set.nnotes < MAXNOTES) {
            note_t *n = &set.notes[set.nnotes++];
            n->step = (uint8_t)at;
            n->row = r;
            n->col = c;
        }
        trim_notes();
    }
    arm_reach(who == 1u ? 0u : 1u, 100 + (int)(r * 7u + c));
    cmsg_kind = CM_NOTE;
    cmsg_row = r;
    cmsg_col = c;
    cmsg_bound = set.locked;
    for (i = 0; i < 42u && cg[i]; i++)
        ;
    if (four_at((int)r, (int)c, who)) {
        cover = 1;
        cwin = who;
        cmsg_kind = CM_JOINS;
        cmsg_who = who;
    } else if (i == 42u) {
        cover = 1;
        cwin = 0;
        cmsg_kind = CM_FULL;
    } else {
        cp = cp == 1u ? 2u : 1u;
    }
}

/* the games' fresh state at boot */
static void games_init(void)
{
    memset(mmemo, 0, sizeof mmemo);
    nstarter = 1;
    cstarter = 1;
    new_game_nc();
    new_four_c4();
    cmsg_kind = CM_INIT;
    entry = 0;
    force_sq = -1;
    force_col = -1;
    arm_where[0] = arm_where[1] = -1;
    arm_until[0] = arm_until[1] = 0;
}

/* -------------------------------------------------------------- sequencer --- */
static beeper_t eng;                                 /* the live beeper (audio interrupt) */
static beeper_t aud;                                 /* a stopped audition's own beeper */
static volatile uint8_t running;                    /* Play: the audio interrupt renders the steps */
static volatile uint8_t cur_step;                   /* the step the audio is on */
static int wait_cnt, wait4_cnt;                      /* prep_step: declared above */
static volatile uint32_t step_left, step_was;
static volatile uint8_t prepared;

typedef struct {
    uint8_t type;
    float freq;
    uint32_t len;
} trig_t;
static volatile trig_t armed_e[8];
static volatile uint8_t armed_n, armed_step;
static volatile uint32_t armed_len;

/* trace: filled by the audio interrupt, published when a step ends with a 1 in it */
static uint8_t trace_build[TRACE_LEN];
static uint16_t trace_n;
static uint8_t trace_has1;
static uint8_t trace_disp[TRACE_LEN];
static volatile uint16_t trace_disp_n;

static void trace_publish(void)
{
    memcpy(trace_disp, trace_build, trace_n);
    trace_disp_n = trace_n;
}

/* the main loop prepares the next step's moves and triggers before the interrupt starts it */
#ifdef PLAT_HOST
static void evlog_step(uint8_t s);
#endif
static void prepare_next(void)
{
    uint8_t s = prep_step, i, n = 0;
    if (wait_cnt <= 0) {
        nc_move((int)s);
        wait_cnt = (int)set.rate;
    }
    wait_cnt--;
    if (wait4_cnt <= 0) {
        c4_move((int)s);
        wait4_cnt = (int)set.rate4;
    }
    wait4_cnt--;
    for (i = 0; i < set.nnotes && n < 8u; i++)
        if (set.notes[i].step == s) {               /* notes first, then hits (the browser's order) */
            armed_e[n].type = T_MEL;
            armed_e[n].freq = ROWNOTES[set.notes[i].row < 6u ? set.notes[i].row : 5u];
            armed_e[n].len = mel_len_ticks(set.notes[i].col < 7u ? set.notes[i].col : 0u, set.bpm);
            n++;
        }
    for (i = 0; i < set.nhits && n < 8u; i++)
        if (set.hits[i].step == s) {
            armed_e[n].type = set.hits[i].type;
            armed_e[n].freq = set.hits[i].freq;
            armed_e[n].len = beep_default_len(set.hits[i].type);
            n++;
        }
    armed_n = n;
    armed_len = step_samples(set.bpm);
    armed_step = s;
    prepared = 1;
    prep_step = (uint8_t)((s + 1u) % NSTEPS);
#ifdef PLAT_HOST
    evlog_step(s);
#endif
}

/* Play pressed: the browser's toggle (a fresh beeper, step 0, waits 0, first step at once) */
static void seq_start(void)
{
    wait_cnt = 0;
    wait4_cnt = 0;
    prep_step = 0;
    cur_step = 0;
    step_left = 0;
    step_was = step_samples(set.bpm);
    prepared = 0;
    beep_reset(&eng);
    trace_n = 0;
    trace_has1 = 0;
    prepare_next();
    running = 1;
}

static void seq_stop(void)
{
    running = 0;
    prepared = 0;
    step_left = 0;
}

/* an immediate trigger for the live engine (audition while playing) */
static volatile uint8_t imm_flag, imm_type;
static volatile float imm_freq;
static volatile uint32_t imm_len;

/* an audition while stopped: its own beeper and length in samples */
static uint32_t aud_left;
static void audition_stopped(uint8_t type, float freq, uint32_t len_ticks, uint32_t samples)
{
    beep_reset(&aud);
    aud_left = 0;
    beep_trigger(&aud, type, freq, len_ticks);
    aud_left = samples;
    trace_n = 0;
    trace_has1 = 0;
}

void app_panic(void)
{
    running = 0;
    prepared = 0;
    step_left = 0;
    aud_left = 0;
    eng.nv = 0;
    aud.nv = 0;
    imm_flag = 0;
}

#ifdef PLAT_HOST
/* the event log: one line per prepared step, the whole state (the fidelity check against the browser
 * engine, tests/browser-engine.mjs compares the same lines) */
static char evlog_buf[262144];
static int evlog_len;
static void evlog_step(uint8_t s)
{
    char line[640];
    int p = 0;
    uint8_t i;
    p += snprintf(line + p, sizeof line - (size_t)p, "step=%02u b=", s);
    for (i = 0; i < 9u; i++)
        line[p++] = (char)('0' + nb[i]);
    p += snprintf(line + p, sizeof line - (size_t)p, " g=");
    for (i = 0; i < 42u; i++)
        line[p++] = (char)('0' + cg[i]);
    p += snprintf(line + p, sizeof line - (size_t)p, " np=%u nover=%u nmask=%u cp=%u cover=%u c4win=%u wins=%u/%u/%u nh=%u nn=%u",
                  np, nover, nmask, cp, cover, cwin, set.wins[0], set.wins[1], set.wins[2], set.nhits, set.nnotes);
    p += snprintf(line + p, sizeof line - (size_t)p, " trig=");
    for (i = 0; i < armed_n; i++) {
        static const char TC[4] = {'b', 's', 'k', 'm'};
        p += snprintf(line + p, sizeof line - (size_t)p, "%s%c:%d:%u", i ? "," : "", TC[armed_e[i].type],
                      (int)(armed_e[i].freq * 100.0f + 0.5f), armed_e[i].len);
    }
    p += snprintf(line + p, sizeof line - (size_t)p, " hits=");
    for (i = 0; i < set.nhits; i++)
        p += snprintf(line + p, sizeof line - (size_t)p, "%s%u:%u:%d", i ? ";" : "", set.hits[i].step, set.hits[i].type,
                      (int)(set.hits[i].freq * 100.0f + 0.5f));
    p += snprintf(line + p, sizeof line - (size_t)p, " notes=");
    for (i = 0; i < set.nnotes; i++)
        p += snprintf(line + p, sizeof line - (size_t)p, "%s%u:%u:%u", i ? ";" : "", set.notes[i].step, set.notes[i].row,
                      set.notes[i].col);
    p += snprintf(line + p, sizeof line - (size_t)p, "\n");
    if (p > (int)sizeof line - 1)
        p = (int)sizeof line - 1;
    if (evlog_len + p < (int)sizeof evlog_buf) {
        memcpy(evlog_buf + evlog_len, line, (size_t)p);
        evlog_len += p;
    }
}
#endif
