# Planned

> **Design rule:** keep the GUI as calm and clear as it is today. New features reuse existing
> controls, tabs or menus; no new panels, no crowded columns, nothing that floods the user.

Done in 0.6.0: HR Long for factory drums, HR "2 Frames", Shift fine adjustment, typed values in units, sequencer scrollbar and calm touchpad scrolling, host tempo sync, pulse/filter tables, GoatTracker/SID-Wizard instrument import.

## Ideas (to evaluate first)

- **Instrument switching within one voice** (the C64 groove: bass and snare alternating in the same track). Possible ways, to be decided together:
  1. *Key zones:* each voice holds a few instruments (e.g. up to 4), each assigned to a key range; a note in the snare zone plays the snare on the same SID voice and cuts the bass, exactly like a tracker channel.
  2. *MIDI channel or velocity* selects the instrument slot instead of the key range.
  3. A small slot selector (A B C D) next to VOICE 1/2/3 so the GUI stays as calm as today; each slot is a full sound (knobs + WAVE/PULSE/FILTER tables), presets store all slots.

- **SID instrument import** (own release later): analyse instruments from original C64 songs and rebuild them in outSIDer. Includes a simple player (play, jump, mute voices) as the way to find the sound; no separate stand-alone player.
  1. Load a .sid file; a built-in 6502 emulation runs the song's player silently and logs every SID register write per tick (works for PAL/NTSC, VBI and CIA-timer multispeed up to 4x).
  2. Detect instruments automatically: recurring note starts per voice with the same waveform sequence (as done by hand for Eliminator / Jeroen Tel and 8th Frame / Soeren Lund).
  3. The user picks the sound from a list ("voice 3, 47x, first at 0:16") with a preview button for each.
  4. Convert to a preset: sequencer steps (control byte + absolute/relative notes per tick), ADSR, pulse width, filter, hard restart, player speed.
  Limits: songs faster than 4x are not supported (8x is used only by a few Soeren Lund tunes, so it is not planned); instruments longer than 32 steps or spread over several voices only approximate; digi/volume tricks not transferable.
