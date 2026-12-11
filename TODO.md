# Planned

> **Design rule:** keep the GUI as calm and clear as it is today. New features reuse existing
> controls, tabs or menus; no new panels, no crowded columns, nothing that floods the user.

Done in 0.6.0: HR Long for factory drums, HR "2 Frames", Shift fine adjustment, typed values in units, sequencer scrollbar and calm touchpad scrolling, host tempo sync, pulse/filter tables, GoatTracker/SID-Wizard instrument import.

## Next build

- **Version number in the GUI:** next to the outSIDer logo text in the main window and in the credits overlay (e.g. "v0.6.0"), smaller and darker than the name so it stays in the background. Taken from the CMake project version, so it updates by itself.

## Ideas (to evaluate first)

- **Instrument switching via MIDI Program Change** (next release after 0.6.0, agreed): the C64 groove of bass and snare alternating in one track.
  - Each plugin instance keeps its own **instrument list** (up to 128 slots, saved with the project), filled from the preset browser or by importing tracker instruments.
  - MIDI Program Change n selects slot n on the voice that receives it; the next note on that SID voice uses the new sound (knobs + WAVE/PULSE/FILTER tables), exactly like an instrument change in a tracker.
  - Not tied to the preset browser numbering, so a song keeps its sounds when presets are added or deleted. No bank select needed.
  - GUI: a compact list in an overlay (like the preset browser), opened from the header; the main view stays as it is.
- **SID instrument import** (own release later): analyse instruments from original C64 songs and rebuild them in outSIDer. Includes a simple player (play, jump, mute voices) as the way to find the sound; no separate stand-alone player.
  1. Load a .sid file; a built-in 6502 emulation runs the song's player silently and logs every SID register write per tick (works for PAL/NTSC, VBI and CIA-timer multispeed up to 4x).
  2. Detect instruments automatically: recurring note starts per voice with the same waveform sequence (as done by hand for Eliminator / Jeroen Tel and 8th Frame / Soeren Lund).
  3. The user picks the sound from a list ("voice 3, 47x, first at 0:16") with a preview button for each.
  4. Convert to a preset: sequencer steps (control byte + absolute/relative notes per tick), ADSR, pulse width, filter, hard restart, player speed.
  Limits: songs faster than 4x are not supported (8x is used only by a few Soeren Lund tunes, so it is not planned); instruments longer than 32 steps or spread over several voices only approximate; digi/volume tricks not transferable.
