# GRIMOIRE OF OXO-48K

**The Grimoire of OXO-48K was created by Kiko Schmellgurd.** This is a port of his original browser app to the M-VAVE FM-1.

The Grimoire of OXO-48K is a 1-bit drum and melody machine for the M-VAVE FM-1, drawn as a page
from an old witchcraft book. Two witches play board games at a candlelit table: noughts and
crosses writes drum hits into a 16-step loop (a win is a beep or a snare, a draw a kick), and
Connect Four writes the melody — the row is the note, the column the release in steps. All sound
is a single on/off beeper signal; the candle flares on every hit and the witches' hands reach for
every mark.

The page is split into two screens: **the table** (OCT-), with the witches and their games, and
**the pattern** (OCT+), which gives the 16-step sequencer grid and the 1-bit scope the whole page.
The keys' LEDs mirror the pattern as it plays.

![GRIMOIRE OF OXO-48K on the table screen: the two witches, the noughts and crosses board, the Connect Four board and the key](manual/img/screen-main.png "GRIMOIRE OF OXO-48K on the FM-1's screen")

![GRIMOIRE OF OXO-48K on the pattern screen: the four tracks across sixteen steps, the current step outlined, and the 1-bit scope](manual/img/screen-pattern.png "The pattern screen: the sequencer at full size")

This is version {{VERSION}}. You install it at your own risk, and the installer can put M-VAVE's own firmware back.

- [Try it in the browser](emu/). It runs the same code as the FM-1, so you don't need one.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains the screen, the controls, the games and the engine.
- [Download {{PKG}}](firmware/{{PKG}}) to use the command-line installer: `python3 tools/fm1_install.py {{PKG}}`.
- The [Source](https://github.com/garyburton/grimoire-of-oxo) is under MPL-2.0. It's built on fm1-base and
  felucca-bsp, which come from Felucca by Leo Kuroshita, Hügelton Instruments.

M-VAVE and FM-1 are trademarks of their owners. GRIMOIRE OF OXO-48K is not affiliated with M-VAVE.
