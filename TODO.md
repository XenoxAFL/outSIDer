# Planned

> **Design rule:** keep the GUI as calm and clear as it is today. New features reuse existing
> controls, tabs or menus; no new panels, no crowded columns, nothing that floods the user.

Done in 0.6.0: HR Long for factory drums, HR "2 Frames", Shift fine adjustment, typed values in units, sequencer scrollbar and calm touchpad scrolling, host tempo sync, pulse/filter tables, GoatTracker/SID-Wizard instrument import.

Done in 0.7.0: version number next to the product name, program change list (MIDI Program Change switches all voices to a stored sound).

## Next build

- **Remove the PAL/NTSC switch** from the global strip: outSIDer always runs as PAL (50 Hz frames, matching tracker imports and Host sync at 125 BPM). Presets and projects saved with NTSC load as PAL; pitch stays correct (it is computed from the clock), only the sequencer tick timing changes from 60 to 50 Hz. The freed space gives the other groups in the top strip more room.

- **Linux build** in the GitHub workflow (x86_64): VST3, CLAP, Standalone, optionally LV2, as `outSIDer-…-Linux.zip` with an INSTALL text. Target: Maschine+ (firmware 2.4 "Maschine Plus Lab" loads third-party VST2/VST3 Linux plugins from the SD card; Intel Atom, x86). To check on the device: CPU load (reSIDfp per instance), how the plugin's parameters appear on the Maschine+ screen without a plugin GUI, and whether presets / the program change list are reachable there. Build on an older Ubuntu for compatible glibc.

## Ideas (to evaluate first)

- **SID instrument import** (own release later): analyse instruments from original C64 songs and rebuild them in outSIDer. Includes a simple player (play, jump, mute voices) as the way to find the sound; no separate stand-alone player.
  1. Load a .sid file; a built-in 6502 emulation runs the song's player silently and logs every SID register write per tick (works for PAL/NTSC, VBI and CIA-timer multispeed up to 4x).
  2. Detect instruments automatically: recurring note starts per voice with the same waveform sequence (as done by hand for Eliminator / Jeroen Tel and 8th Frame / Soeren Lund).
  3. The user picks the sound from a list ("voice 3, 47x, first at 0:16") with a preview button for each.
  4. Convert to a preset: sequencer steps (control byte + absolute/relative notes per tick), ADSR, pulse width, filter, hard restart, player speed.
  Limits: songs faster than 4x are not supported (8x is used only by a few Soeren Lund tunes, so it is not planned); instruments longer than 32 steps or spread over several voices only approximate; digi/volume tricks not transferable.
