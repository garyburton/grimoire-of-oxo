# grimoire-of-oxo

**The Grimoire of OXO-48K was created by Kiko Schmellgurd.** This is a port of his original browser app to the FM-1.

**The Grimoire of OXO-48K** for the [M-VAVE FM-1](https://www.m-vave.com), built on
[fm1-base](https://github.com/charlesvestal/fm1-base) — the same toolchain as
[cammy-fm1](https://github.com/garyburton/cammy-fm1) and
[gmachine-fm1](https://github.com/garyburton/gmachine-fm1). A port of the browser app
(`reference/grimoire-of-oxo-48k.html`); the assessment and mapping live in
[docs/PORT.md](docs/PORT.md).

## The idea

A 1-bit drum and melody machine drawn as a page from an old witchcraft book, where two witches
play board games at a candlelit table. **Agatha** (X / R, red, left) and **Morwen** (O / Y,
plum, right) play two games with each other, and their games make music:

- **Noughts and crosses** writes **drum hits** into a 16-step loop. When a game ends: Agatha
  wins → a **beep** at the winning square's pitch, Morwen wins → a **snare**, a draw → a **kick**.
- **Connect Four** writes the **melody**: the row is the note (A, C, D, E, G, A from the bottom
  up), the column is the release in steps (½, 1, 2, 3, 4, 6, 8).

Every step is a 16th note. At the candle in the middle, the flame flares when a hit or note
fires; the witches' hands reach for every mark and disc they place. All sound is synthesised as
a single on/off **beeper** signal (a Z80-style 3.5 MHz / 32 tick beeper, 109 375 ticks a second),
with four voices — kick, snare (LFSR noise), beep and tune — time-sliced into one bit.

```
Noughts & crosses (3×3) ──► wins ──► a hit at the step ─┐
                                                        ├──► 16-step pattern ──► 1-bit beeper
Connect Four (7×6) ──► note + release ──► a note ───────┘
```

Details: `docs/PORT.md`. The browser app's beeper engine and both games are reproduced
tick-for-tick and checked against the browser's own code (`app/tests/verify.sh`).

## Controls

| Control | Action |
|---|---|
| **SELECT** | Tempo, 60–200 BPM |
| **ALGO** | Cunning, 0–100% (the chance a bot plays a best move) |
| **K1 / K2** | Steps per mark (1–4, Noughts) · Steps per disc (1–8, Connect Four) |
| **K3 / K4** | Drum hits kept (2–32) · Notes kept (1–16) |
| **PLAY** | Play / Stop (restarts from step 0 and fires step 0 at once) |
| **GLO** | **Bind the Spell** — freeze the pattern (the games play on, nothing is written) |
| **HOME** | **Banish** — clear hits, notes and wins; a fresh Connect Four |
| **SEQ** | Which board the keys play on: OXO ↔ TUNE (a red rule marks it; the LED is lit for TUNE) |
| **keys 0–8 / 0–6** | OXO: choose square 1–9 (row-major). TUNE: choose column 1–7. Playing: force the next move; stopped: play it now (TUNE writes the next step) |
| **key LEDs** | Read-only mirror of the pattern on either screen: the 16 white keys are steps 1–16 lit when the chosen track has an event there (dim: the step playing); the first four black keys choose the track (Beep, Snare, Kick, Tune) |
| **OCT- / OCT+** | The screen: OCT- the table (witches and games), OCT+ the pattern (the sequencer grid and scope) |
| **FX / ENV / LFO / EDIT** | Audition Beep / Snare / Kick / Tune |
| **SAVE** | Store the settings and the pattern |

## Screens

The page's art at 240 × 240 is split over two screens: **the table** (witches, games, messages, key) and
**the pattern** (the sequencer grid at full size, with the 1-bit scope), chosen with OCT- / OCT+.

![OXO-48K playing: the witches at the table, the boards, the messages and the key](app/docs/img/screen-main.png)

![OXO-48K's pattern screen: the four tracks across sixteen steps and the 1-bit scope](app/docs/img/screen-pattern.png)

The browser app's own art at 240 × 240 (parchment, witches, IM Fell lettering), with its arm animation and
flaring candle. `tools/art/` regenerates `app/art.h` from the original HTML:

```bash
python3 tools/art/make_page.py            # page.html from reference/*.html
# tools/art/capture.py, run inside browser-harness: screenshots it at 4x
base/.venv/bin/python tools/art/pack.py   # -> app/art.h
```

IM Fell English is under the SIL Open Font License (`tools/art/fonts/OFL.txt`). Knob values show on the message
line when turned.

## Build & test

```bash
git submodule update --init --recursive   # base/ → fm1-base, bsp/ → felucca-bsp
base/tools/setup_toolchain.sh             # pinned JieLi + AC79 SDK (once)
source /opt/data/emsdk/emsdk_env.sh       # emscripten, for --web

./build.sh --host                         # host simulator   → app/build/host/oxo_host
./build.sh --web                          # browser emulator → app/build/emu/
./build.sh --release 0.2                  # device package   → app/build/oxo-0.2.fwsc
```

Tests:

```bash
./app/build/host/oxo_host app/tests/basic.txt app/build/host   # host script expects
./app/tests/verify.sh                                          # vs the browser app's engine (node)
```

`verify.sh` compares 400+ steps of firmware state (boards, pattern, wins, triggered notes/hits,
voice lengths) against the browser app's own engine and games — identical — and compares the
rendered beeper samples against the browser's `Beeper` (mean residual 1 LSB).

## Status

v0.3 — the page split into two screens (OCT- / OCT+: the table, and the pattern at full size) and the key LEDs mirroring the pattern. v0.2 added the
original art and arm animation; v0.1 was the port: the beeper engine, both games and their pattern, the panel mapping and the parchment page. Host tests and the browser-engine fidelity check pass; host, web and device
builds verified.

Built on fm1-base (Charles Vestal) and felucca-bsp. MPL-2.0.
