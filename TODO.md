# Planned

> **Design rule:** keep the GUI as calm and clear as it is today. New features reuse existing
> controls, tabs or menus; no new panels, no crowded columns, nothing that floods the user.

Done in 0.6.0: HR Long for factory drums, HR "2 Frames", Shift fine adjustment, typed values in units, sequencer scrollbar and calm touchpad scrolling, host tempo sync, pulse/filter tables, GoatTracker/SID-Wizard instrument import.

Done in 0.7.0: version number next to the product name, program change list (MIDI Program Change switches all voices to a stored sound).

Done in 0.7.1/0.7.2: program change on/off switch and import in the list, ASIO for the Windows standalone.

Done in 0.8.0: PAL/NTSC switch removed (always PAL), Linux build (x86_64) for Linux DAWs and Maschine+. To check on the Maschine+: CPU load per instance, how parameters appear without the plugin GUI, presets / program change list.

Done in 0.8.1: main controls first in the parameter order, Maschine+ panel pictures and tool.

Done for 0.9.0 (not released yet): screws, panel depth, logo frame, C64 block strip, header oscilloscope.

Maschine+: outSIDer 0.9.0 loads and plays (2026-12-19). Open: PANEL page and CPU load per instance.

## Plan for 1.0 (free and open source: no code signing, no installer)

- **Factory library: 64 presets** by Particular-Sound (Frank is working on them). Frank's `.outsider` files become the factory bank (embedded in the plug-in, categories as saved).
- **Instrument import from .sid songs** with a small player (see below).
- **Manual (PDF)** with the start picture as cover: all areas, hex values, tables, program change list, tracker import, Maschine+.
- **Undo/redo** for knobs and sequencer edits (no new panel: keyboard shortcuts plus two small header buttons or the ··· menu).
- **MIDI learn** for the knobs (right-click a knob: Learn / Forget, saved with the project).
- Not planned: copying whole voices; 2SID mode (several instances layer well in a DAW, and 4x speed covers fast parts).

## Ideas (to evaluate first)

- **SID instrument import** (own release later): analyse instruments from original C64 songs and rebuild them in outSIDer. Includes a simple player (play, jump, mute voices) as the way to find the sound; no separate stand-alone player.
  1. Load a .sid file; a built-in 6502 emulation runs the song's player silently and logs every SID register write per tick (works for PAL/NTSC, VBI and CIA-timer multispeed up to 4x).
  2. Detect instruments automatically: recurring note starts per voice with the same waveform sequence (as done by hand for Eliminator / Jeroen Tel and 8th Frame / Soeren Lund).
  3. The user picks the sound from a list ("voice 3, 47x, first at 0:16") with a preview button for each.
  4. Convert to a preset: sequencer steps (control byte + absolute/relative notes per tick), ADSR, pulse width, filter, hard restart, player speed.
  Limits: songs faster than 4x are not supported (8x is used only by a few Soeren Lund tunes, so it is not planned); instruments longer than 32 steps or spread over several voices only approximate; digi/volume tricks not transferable.
