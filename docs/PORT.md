# The Grimoire of OXO-48K — assessment and port

Source: `reference/grimoire-of-oxo-48k.html` (single-file browser app, Web Audio API).
Port: this firmware. The browser app's beeper engine and both board games are
reproduced tick-for-tick; the panel, screen and sound are adapted to the FM-1.

## What the browser app does

**The game.** Two witches play at a candlelit table. **Agatha** (X / R, red, left)
and **Morwen** (O / Y, ochre/plum, right) each play two games with each other:

- **Noughts and crosses** (3×3). Every `rate` steps ("Steps per mark", 1–4) one
  mark is played. When a game ends, a **drum hit** is written at the current step:
  **Agatha wins → beep** at the winning square's pitch, **Morwen wins → snare**,
  **a draw → kick**. The winning line is highlighted; the finished board stays up
  for one move, then a fresh game starts with the other witch moving first.
- **Connect Four** (7 columns × 6 rows, row 0 at the bottom). Every `rate4` steps
  ("Steps per disc", 1–8) one disc drops. Each disc writes a **melody note** at
  the current step: the **row is the note** (A 220, C 261.63, D 293.66, E 329.63,
  G 392, A 440 Hz from bottom to top), the **column is the release** in steps
  (½, 1, 2, 3, 4, 6, 8). One note per step (the latest replaces it).

**Bots.** Cunning (0–100%) is the chance a move is *considered*: Noughts uses
memoised minimax (play a best move); Connect Four uses the win-else-block
heuristic. Otherwise the move is random. A player may force the next move by
picking a square or a column (on the FM-1: the keys).

**The loop.** 16 steps; one step is `15 / bpm` seconds (a 16th note, tempo
60–200). At each step, if the wait counter has run out the Noughts move is
played (then wait = Steps per mark); likewise Connect Four (wait = Steps per
disc). Then every note due on the step and every drum hit on the step is
fired. Keep counters trim the pattern to the **last N** hits (2–32) and the
last N notes (1–16); a note is unique per step. **Bind the Spell** freezes the
pattern (the games keep playing, wins keep counting, nothing is written).
**Banish** clears hits, notes and wins, resets the "write the next step by
hand" cursor and starts a fresh Connect Four game.

**Sound.** All sound is one **1-bit beeper** at a Z80-ish tick rate of
3.5 MHz / 32 = **109 375 ticks/s**. Up to four voices — `beep`, `snare`, `kick`,
`mel` — each advancing every tick; the output bit picks voices round-robin
every 4 ticks (`(tick++ >> 2) % n`). A voice is a pulse wave whose duty cycle
narrows over its life:

| Voice | Frequency | Length | Duty | Extra |
|---|---|---|---|---|
| kick | 45 + 160·e^(−n/109375/0.03) Hz | 0.22 s | 0.5·(1 − 0.85p²) | pitch drops |
| snare | LFSR noise (~10 kHz) | 0.34 s | pulse width = hold, 0..11 ticks | 15-bit LFSR, taps 0xB400; hold = ⌈11·(1−p)^1.6⌉ when the new bit is 1 |
| beep | 523.25…1568 Hz (square) | 0.09 s | 0.5·(1 − 0.85p) | Agatha's win |
| mel | 220…440 Hz (row) | release step count · 15/bpm s | 0.5·(1 − p)² | Connect Four |

where `p = n / len`. Rendering at 44.1 kHz accumulates ticks at 109 375/44 100
per sample, averages the bits falling in a sample and scales by ½. Triggering
a voice of a type replaces the previous one. Auditioning plays one voice
standalone; a row label plays a drum, a note plays the last melody note.

**Screen.** A parchment page: title; the two witches at a table with crescent
moon, stars and a candle that flares on hits; the two boards (arms reach for
newly placed marks and discs); a line of messages; a 4 × 16 step grid
(Beep, Snare, Kick, Tune); a scope of the last 1440 beeper bits; Play, Bind the
Spell, Banish; six sliders; a key (wins counters).

## The port

**Engine** (`app/oxo_engine.c`, included by `app.c`): the same four voices, same
LFSR, same time-sliced bit, same tick rate. The tick accumulator is exact
integer arithmetic (`acc += 109375`, while `acc >= 44100` step) so the bit
stream is sample-accurate; Voice maths is single-precision (`fastmath.h`).
Lengths are `round(secs · 109375)` ticks as in the browser. Master gain and
scale are the platform's.

**Sequencer**: one step is `round(44100 · 15 / bpm)` samples. Moves and note/hit
triggering are **prepared in the main loop** before each step begins (the
minimax never runs in the audio interrupt); the interrupt copies the prepared
triggers into the beeper at the step boundary and renders the step. The first
step fires immediately at Play (as the browser does). Steps, waits, starters,
trimming, Bind and Banish are the browser's rules exactly.

**Games**: same minimax (memoised over the 3⁹ × 2 states in `.pool`), same
win-else-block heuristic, same forced-move handling, same alternation of who
starts, same messages. Randomness is a deterministic xorshift32 (`seed` host
command) in place of `Math.random`.

**Panel** (the browser's mouse, 6 sliders, 3 buttons onto the FM-1):

| Control | Action |
|---|---|
| SELECT | Tempo 60–200 BPM ("Tempo") |
| ALGO | Cunning 0–100% ("Cunning") |
| K1 / K2 | Steps per mark 1–4 · Steps per disc 1–8 |
| K3 / K4 | Drum hits kept 2–32 · Notes kept 1–16 |
| PLAY | Play / Stop (restarts from step 0, as the browser) |
| GLO | Bind the Spell (freeze pattern; LED lit) |
| HOME | Banish (clear hits, notes, wins; new Connect Four) |
| SEQ | Keys choose the next move on: OXO ↔ TUNE (LED = TUNE; the active board is outlined) |
| keys 0–8 | OXO: choose square 1–9 (row-major). TUNE: keys 0–6 choose column 1–7. Playing: forces the next move; stopped: plays it at once (TUNE uses the write cursor, as the browser) |
| FX / ENV / LFO / EDIT | Audition Beep / Snare / Kick / Tune |
| SAVE | Store settings and the pattern (hits, notes, wins, locked, sliders) |
| OCT±, ARP, REC, PRESET | unused |

**Screen** (240 × 240, parchment, the browser's palette): title; the witches,
moon, candle and table; both boards side by side with arms that reach for new
marks; the messages line; the 4 × 16 step grid; the 1-bit scope; the six
values and the win counters in the footer.

**Persistence**: the browser's sliders and `S` (hits, notes, wins, locked) live
in the settings object (SAVE stores; boot loads; companion file works).
