# GRIMOIRE OF OXO-48K

The Grimoire of OXO-48K was created by **Kiko Schmellgurd**. This is a port of his original browser app.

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
2. The screens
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

## 2. The screens

The page is the browser app's own art, at 240 × 240: its witches, moon, candle and parchment, lettered in IM Fell.
It is split across two screens, chosen with **OCT- / OCT+** (the app's message line says which, and turning the
screen reader on reads the screen's name):

- **The table** (OCT-, the screen the FM-1 boots on): the witches, the boards, the messages and the key.
- **The pattern** (OCT+): the sequencer, given the whole page.

![OXO-48K's table screen at rest: the witches, moon and candle above the table, the two boards and the readout](img/screen-ready.png "OXO-48K at rest: the table screen")

**The table** shows the witches and their games:

- **The witches**: Agatha on the left, Morwen on the right. Their arms rest at the table edge and sweep out to
  each mark and disc they place. The candle's flame flares while the current step has a hit or a note.
- **The table**: Noughts and crosses on the left (winning cells turn gold), Connect Four on the right (the last
  disc is ringed). A red rule under a board shows that the keys play on it.
- **The readout**: a parchment tag between the boards with the step now playing and the last note and
  its release.
- **The hint**: one line: whose turn it is or who won, or the last note during play; a control you
  move shows its new value here, in red, for a moment.
- **The key**, in two rows: how often Agatha has won (beep), Morwen has won (snare) and the games were
  drawn (kick), and how many Tune notes the pattern holds. The witch whose turn it is is marked with
  a `>` and underlined. Choosing a square or column with the keys outlines it in red.

**The pattern** shows the sequencer:

- **The status line** is anchored to the grid: the turn on the left, the last note on the right, under a
  rule with a diamond. A control's message (red) replaces it for a moment.
- **The beats**: I, II, III, IV above the four groups of four steps; the current beat is in dark ink.
- **The pattern**: Beep, Snare, Kick and Tune across 16 steps. Each track has its name and a colour bar
  on the left; empty steps are a faded outline, a hit or note a solid cell in the track's colour. The
  step now playing has a vermilion frame and triangle, and a sounding cell flashes a light inset.
- **The wave**: the scope, framed to the grid's width with a dotted midline; the beeper bit is only
  ever 0 or 1, so the trace is a square wave.

![OXO-48K playing: Agatha wins with a beep, the winning line gold, an arm reaching for a disc](img/screen-playing.png "Agatha wins a game of noughts and crosses: a beep")

![OXO-48K's pattern screen while playing: the four tracks across sixteen steps, the step now playing outlined, the 1-bit scope below](img/screen-pattern.png "The pattern screen: the sequencer at full size")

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
| SEQ | Which board the keys play on: OXO (Noughts and crosses squares) or TUNE (Connect Four columns). The board has a red rule under it, and the SEQ LED is lit for TUNE |
| the keys | **OXO** (keys 0–8, F3 upward): square 1–9, row-major. **TUNE** (keys 0–6): column 1–7. While **playing**: the press chooses the next move (the witch plays that square or drops in that column at her next turn). While **stopped**: the move is played at once — in OXO the winner's hit is written at the next step, in TUNE the note is written at the next step (the entry cursor) and auditioned. The keys' LEDs mirror the pattern (see below) |
| the key LEDs | **Read-only mirror of the pattern**, shown on both screens: the 16 white keys are steps 1–16, lit when the chosen track has a hit or note there (dim: the step now playing). The **first four black keys** choose the track: Beep, Snare, Kick, Tune (the chosen track's black key is lit). The keys never edit the pattern |
| OCT- / OCT+ | The screen: **OCT-** the table (witches and games), **OCT+** the pattern (the sequencer grid and scope). The message line says SCREEN TABLE or SCREEN PATTERN |
| FX / ENV / LFO / EDIT | Audition **Beep** / **Snare** / **Kick** / **Tune** (the last melody note, or row 0 / column 2 if there is none) |
| SAVE | Store the settings and the pattern (the LED is lit while something has changed since the last save) |
| ARP, REC, PRESET | unused |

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
it hears the name, whether it is playing, the tempo, Cunning, Bind, the screen (TABLE or PATTERN) and which board the keys are
on; then each control reports what it did ("TEMPO 120", "KEYS TUNE", "SCREEN PATTERN", "SAVED"). The emulator does
the same, with your own screen reader or its built-in voice.

---

## 8. Troubleshooting

- **No sound.** Check the FM-1's volume and MASTER. Press PLAY: stopped, the app is silent apart
  from auditions (FX, ENV, LFO, EDIT). While playing, the candle flares on sounding steps and the
  scope shows the 1-bit signal.
- **Nothing is written to the pattern.** Bind the Spell (GLO) may be on: the message says "(bound)".
  Press GLO again. Or *hits kept* / *notes kept* are small and old hits were trimmed.
- **The keys do nothing.** They play on the board with the red rule under it (SEQ says which when you press it)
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
