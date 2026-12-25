# Planned

> **Design rule:** keep the GUI as calm and clear as it is today. New features reuse existing
> controls, tabs or menus; no new panels, no crowded columns, nothing that floods the user.

## Next release (1.0.1) – wait a few days for user feedback first

- Panels in dark brushed metal (done on main, not released yet)
- Collect and fix bugs reported by testers
- Optional, only if a bug fix release comes anyway (no hurry): font Barlow Semi Condensed instead of
  Montserrat and no screws on the panels (screws on the logo frame stay), like eCLIPse and the
  Spectrum Analyzer. Orange, the arc knobs and the C64 strip stay: they are outSIDer's own look.
  Decided by Frank on 25 Dec 2026 after a preview (copper red + LED ring knobs were too much here).

## Idea to discuss with Frank (not planned yet)

- **Settings gear** with a few small settings, for example GUI size (scaling) and a switch for an
  optional **C64-style GUI** (some users asked for an even more C64-like look). Talk it over with
  Frank before building anything; keep the design rule above (calm GUI, no new crowded panels).
- Before tagging: new screenshots in the README (docs/screenshot.png) and in the manual (docs/manual/shots), version number in CMake and RELEASE_NOTES.md

Done in 0.6.0: HR Long for factory drums, HR "2 Frames", Shift fine adjustment, typed values in units, sequencer scrollbar and calm touchpad scrolling, host tempo sync, pulse/filter tables, GoatTracker/SID-Wizard instrument import.

Done in 0.7.0: version number next to the product name, program change list (MIDI Program Change switches all voices to a stored sound).

Done in 0.7.1/0.7.2: program change on/off switch and import in the list, ASIO for the Windows standalone.

Done in 0.8.0: PAL/NTSC switch removed (always PAL), Linux build (x86_64) for Linux DAWs and Maschine+. To check on the Maschine+: CPU load per instance, how parameters appear without the plugin GUI, presets / program change list.

Done in 0.8.1: main controls first in the parameter order, Maschine+ panel pictures and tool.

Done for 0.9.0 (not released yet): screws, panel depth, logo frame, C64 block strip, header oscilloscope.

Maschine+: outSIDer 0.9.0 loads and plays (2026-12-19). Open: PANEL page and CPU load per instance.

Done in 0.10.0: undo/redo, MIDI learn, import of sounds from .sid songs with player.

## 1.0 (done)

Factory bank (Frank's 34 incl. Init + 30 classics), manual PDF in the downloads, voice focus, slot rename.

## Plan for 1.0 (history)

- ~~Show the selected voice clearly~~ (done): "VOICE n" in the voice panel, a frame around its sequencer, the other sequencers slightly dimmed (they light up under the mouse).
- Frank's own "Init" preset becomes the fixed start sound (top of the browser, not one of the 64). (free and open source: no code signing, no installer)

- **Factory library: 64 presets** by Particular-Sound (Frank is working on them). Frank's `.outsider` files become the factory bank (embedded in the plug-in, categories as saved).
- ~~Instrument import from .sid songs with a small player~~ (done in 0.10.0).
- **Manual (PDF)** with the start picture as cover: all areas, hex values, tables, program change list, tracker import, Maschine+.
- ~~Undo/redo~~ and ~~MIDI learn~~ (done in 0.10.0).
- Not planned: copying whole voices; 2SID mode (several instances layer well in a DAW, and 4x speed covers fast parts).

## Ideas (to evaluate first)

- SID import, later: songs that play from a main loop (RSID without interrupt), sounds spread over two voices.