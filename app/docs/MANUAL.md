# GRIMOIRE OF OXO-48K

**The Grimoire of OXO-48K** is a 1-bit drum and melody machine for the M-VAVE FM-1, drawn as a
page from an old witchcraft book. Two witches — **Agatha** (X / R, red, on the left) and
**Morwen** (O / Y, plum, on the right) — play board games at a candlelit table, and their games
make music of a single bit:

- **Noughts and crosses** writes the **drum hits**. When a game ends: Agatha wins → a beep, Morwen
  wins → a snare, a draw → a kick.
- **Connect Four** writes the **melody**. The row a disc lands in is the note (A, C, D, E, G, A
  from the bottom up); the column is its release in steps (½, 1, 2, 3, 4, 6, 8).

Every step is a 16th note. The candle's flame flares when a hit or note fires, and the witches'
hands reach for each mark and disc they place. This is a port of the browser app; the
assessment and the mapping are in `docs/PORT.md` at the repository root.

![OXO-48K at rest: the witches, moon and candle above the table, the two boards, the step grid and the 1-bit scope](img/screen-ready.png "OXO-48K at rest")

---

## Contents

1. Install
2. The screen
3. Controls
4. The games and the pattern
5. The engine
6. Saving
7. The screen reader
8. Troubleshooting

---

## 1. Install

To try it first, open the emulator. It runs the same code in your browser, with sound.

To install it from the browser, use Chrome or Edge. Connect the FM-1 by USB, open the installer and
press Install. The browser asks once to allow MIDI, so allow it. Don't unplug the cable while it
writes.

To install it from a terminal, run `python3 tools/fm1_install.py oxo-VERSION.fwsc`.

To go back to the stock firmware, use the installer's last section, which writes M-VAVE's own
firmware back. For details, see felucca-bsp's `tools/fm1_rescue.sh`.

---

## 2. The screen

- **Title**: GRIMOIRE OF OXO-48K on parchment.
- **The witches** (top): Agatha in her black hat with a red band and ochre hair, Morwen in her tall
  hat with an ochre band, cream hair and plum robe, between them a crescent moon, stars, a bat and
  the candle. The candle's flame flares while the current step has a hit or a note.
- **The table**: the **Noughts and crosses board** on the left (3 × 3; X in red, O in ink; the
  winning cells turn gold) and the **Connect Four board** on the right (7 columns × 6 rows; Agatha
  drops red discs, Morwen ochre; the last disc is ringed). The board the keys play on has a red
  border. A witch's arm reaches for every new mark and disc.
- **The messages**: the left says whose turn it is ("AGATHA PONDERS"), a result ("AGATHA WINS:
  BEEP") or "PRESS PLAY TO WAKE"; the right describes the last Connect Four disc ("NOTE C, REL 3",
  "AGATHA JOINS FOUR") or "ROW=NOTE COL=RELEASE".
- **The step grid**: four rows — BEEP, SNARE, KICK, TUNE — and 16 steps. A filled cell is a hit (or a
  melody note on the TUNE row). Every fourth step is marked. The step being played is outlined in red.
- **The scope**: the beeper's last 1440 bits, only ever 0 or 1.
- **The footer**: `112 BPM  CUN 60%  KEYS OXO  A0 M0 D0` — tempo, Cunning, which board the keys
  play on, and the win counters (Agatha, Morwen, draws). The second line is the four K knobs:
  `K1 MRK 1  K2 DSC 2  K3 HIT 10  K4 NOT 8` — steps per mark, steps per disc, drum hits kept, notes
  kept.
- A control you move shows what it did for a moment in red on the messages line (e.g. "TEMPO 120",
  "BIND THE SPELL ON").

![OXO-48K playing: Agatha wins with a beep, the winning line gold, an arm reaching for a disc](img/screen-playing.png "Agatha wins a game of noughts and crosses: a beep")

---

## 3. Controls

| Control | What it does |
| --- | --- |
| SELECT | Tempo, 60–200 BPM (the step is a 16th note: `15 / bpm` seconds) |
| ALGO | Cunning, 0–100%: the chance a witch plays her best move |
| K1 | Steps per mark, 1–4: how often a nought or a cross is played |
| K2 | Steps per disc, 1–8: how often a disc is dropped |
| K3 | Drum hits kept, 2–32: the pattern keeps the last N hits |
| K4 | Notes kept, 1–16: the pattern keeps the last N notes |
| PLAY | Play / Stop. Starting resets to step 0 and fires step 0 at once (the first move and note sound immediately) |
| GLO | **Bind the Spell**: freezes the pattern (the LED is lit while bound). The games go on and the wins count, but no hits or notes are written |
| HOME | **Banish**: clears the hits, the notes and the win counters, and starts a fresh Connect Four game (the Noughts and Crosses game in progress is left alone) |
| SEQ | Which board the keys play on: OXO (Noughts and crosses squares) or TUNE (Connect Four columns). The board has a red border, and the SEQ LED is lit for TUNE |
| the keys | **OXO** (keys 0–8, F3 upward): square 1–9, row-major. **TUNE** (keys 0–6): column 1–7. While **playing**: the press chooses the next move (the witch plays that square or drops in that column at her next turn). While **stopped**: the move is played at once — in OXO the winner's hit is written at the next step, in TUNE the note is written at the next step (the entry cursor) and auditioned |
| FX / ENV / LFO / EDIT | Audition **Beep** / **Snare** / **Kick** / **Tune** (the last melody note, or row 0 / column 2 if there is none) |
| SAVE | Store the settings and the pattern (the LED is lit while something has changed since the last save) |
| OCT- / OCT+, ARP, REC, PRESET | unused |

A stopped audition sounds once (drums as on a hit, Tune for its release). Auditioning while
playing fires the voice into the live beeper at once, as the browser's row labels do.

![OXO-48K bound: Bind the Spell is on, the messages say (BOUND), the pattern is held](img/screen-bound.png "Bind the Spell on: the pattern is held")

---

## 4. The games and the pattern

**Noughts and crosses.** Agatha plays X, Morwen O; the first player alternates with each game.
Every *steps per mark* steps one mark is played. A finished board stays up for one move, then a
fresh game starts with the other witch first. When a game ends, a hit is written at that step at
the **winning square's pitch**: `523.25, 587.33, 659.25, 783.99, 880, 1046.5, 1174.66, 1318.5,
1568` Hz for squares 1–9 (row-major). The same pitch is the beep's frequency (Agatha's win) or
the snare's voice identity (Morwen's win); a draw is the kick.

**Connect Four.** 7 columns × 6 rows, row 0 at the bottom. Agatha drops red, Morwen ochre; the
first player alternates with each game. Every *steps per disc* steps a disc is dropped. Each disc
writes one melody note at the current step: **the row is the note** — A 220, C 261.63, D 293.66,
E 329.63, G 392, A 440 Hz from the bottom up — and **the column is the release** in steps:
½, 1, 2, 3, 4, 6, 8. One note per step: a newer disc in the same step replaces the note. The
board clears after a win or a full board on the next move.

**Cunning** is how often a witch consults her skill: play a best move (Noughts: memoised minimax;
Connect Four: win if you can, else block) instead of a random move. 0% is pure chance, 100% is
perfect play.

**Keeping.** *Drum hits kept* trims the pattern to the last N hits; *notes kept* to the last N
notes. Turning either knob trims at once. A hit is one (step, type). A note is one (step, row,
column).

**The step loop.** At each step, if its wait has run out, a Noughts move is played (then the wait
reloads with *steps per mark*); likewise a Connect Four disc (wait = *steps per disc*). Then every
note due on the step and every hit due on the step are fired, notes first.

![OXO-48K with the keys on TUNE: the Connect Four board outlined, the melody written](img/screen-tune.png "TUNE: the keys choose Connect Four columns")

---

## 5. The engine

All sound is a single bit. One tick is 32 T-states of a 3.5 MHz Z80: **109 375 ticks/s**. Four
voices can be alive at once — **beep**, **snare**, **kick**, **tune** — each advancing on every
tick; the output bit is one voice's, picked round-robin every 4 ticks. Each voice is a pulse wave
whose duty cycle narrows to nothing over its life:

| Voice | Frequency | Length | Duty | Extra |
| --- | --- | --- | --- | --- |
| Kick | 45 + 160·e^(−n/109375/0.03) Hz | 0.22 s | 0.5·(1 − 0.85p²) | pitch drops |
| Snare | LFSR noise about 10 kHz | 0.34 s | hold 0–11 ticks | 15-bit LFSR (taps 0xB400); hold = ⌈11·(1−p)^1.6⌉ when the new bit is 1 |
| Beep | the winning square's note | 0.09 s | 0.5·(1 − 0.85p) | Agatha's win |
| Tune | the row's note (220–440 Hz) | release × 15/bpm s | 0.5·(1 − p)² | Connect Four |

where `p = n / len` is the voice's life. Triggering a voice of a type replaces the previous one.
44.1 kHz output accumulates 109 375/44 100 ticks per sample, averages the bits in the sample and
halves the result. Ticks are exact integer arithmetic. The browser's 30 Hz high-pass and 9 kHz
low-pass clean-up filters are not reproduced.

---

## 6. Saving

SAVE stores the settings and the pattern: all six sliders, Bind the Spell, the hits, the notes and
the win counters. They come back at the next power-on. The games and the sequencer always boot
stopped with the witches' tables fresh (the browser does not save the boards either). When
`companion` is built in (it is), the saved settings are also a file a computer can read and write
over USB.

---

## 7. The screen reader

GRIMOIRE OF OXO-48K tells a screen reader what is on its screen, through the
[FM-1 Screen Reader](https://charlesvestal.github.io/fm1-reader/). When the reader starts listening
it hears the name, whether it is playing, the tempo, Cunning, Bind, and which board the keys are
on; then each control reports what it did ("TEMPO 120", "KEYS TUNE", "SAVED"). The emulator does
the same, with your own screen reader or its built-in voice.

---

## 8. Troubleshooting

- **No sound.** Check the FM-1's volume and MASTER. Press PLAY: stopped, the app is silent apart
  from auditions (FX, ENV, LFO, EDIT). While playing, the candle flares on sounding steps and the
  scope shows the 1-bit signal.
- **Nothing is written to the pattern.** Bind the Spell (GLO) may be on: the message says "BOUND".
  Press GLO again. Or *hits kept* / *notes kept* are small and old hits were trimmed.
- **The keys do nothing.** They play on the board named in the footer (`KEYS OXO` or `KEYS TUNE`)
  and only on free squares (OXO) or columns that are not full (TUNE). Press SEQ to switch boards.
- **The pattern is frozen but the game continues.** That is Bind the Spell: the witches keep
  playing and the win counters keep counting while the pattern is held.
- **If the installer doesn't find the FM-1**, use Chrome or Edge, and allow MIDI when the browser
  asks. Close any other programs that use the FM-1's USB port.
- **If the FM-1 doesn't start after an install**, it starts in SAFE MODE after two failed starts.
  USB works there, so the web installer can reach it: install again, or put the stock firmware
  back from the same page. For details, see felucca-bsp's `tools/fm1_rescue.sh`.

---

MPL-2.0. Built on fm1-base (Charles Vestal) and felucca-bsp; ported from the browser app *The
Grimoire of OXO-48K*. M-VAVE and FM-1 are trademarks of their owners; this firmware is not
affiliated with M-VAVE.
