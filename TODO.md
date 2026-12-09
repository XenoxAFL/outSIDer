# Planned for the next build

> **Design rule:** keep the GUI as calm and clear as it is today. New features reuse existing
> controls, tabs or menus; no new panels, no crowded columns, nothing that floods the user.

- Factory drum presets (Kick, Snare, Hi-Hat, Tom) default to Hard Restart **Long** instead of Short.
- New Hard Restart option **2 Frames**, matching SID-Wizard's HR type 2 (HR-ADSR for two frames before the note).
- Fine adjustment for all knobs: holding **Shift** while dragging turns the knob slower and in finer steps.
- Typed knob values in the displayed unit: "120" or "120 ms" picks the nearest SID ADSR step (attack table, decay/release x3), also "1.5 s"; pulse width in %, detune in cents, vibrato/glide in ticks, etc. (today "120" is read as step 120 and clamped).
- Sequencer scrolling: a real, draggable scrollbar to the right of each of the three sequencers, and calmer touchpad scrolling (accumulate small wheel deltas instead of jumping 2 rows per event).
- **Host tempo sync:** the PLAYER selector gets a fifth option "Host"; sequencer and arp ticks follow the DAW tempo instead of 50 Hz.
- **Pulse and filter tables:** each voice's sequencer gets small tabs WAVE | PULSE | FILTER that show the respective table in the same space (per-step pulse width / filter values like SID-Wizard and GoatTracker). Without clicking a tab the GUI looks as today.
- **Import tracker instruments:** "Import instrument..." in the voice's ... menu and in the preset browser, reading SID-Wizard (.swi) and GoatTracker (.ins) instruments.

## Ideas (to evaluate first)

- **SID instrument import** (own release later): analyse instruments from original C64 songs and rebuild them in outSIDer. Includes a simple player (play, jump, mute voices) as the way to find the sound; no separate stand-alone player.
  1. Load a .sid file; a built-in 6502 emulation runs the song's player silently and logs every SID register write per tick (works for PAL/NTSC, VBI and CIA-timer multispeed up to 4x).
  2. Detect instruments automatically: recurring note starts per voice with the same waveform sequence (as done by hand for Eliminator / Jeroen Tel and 8th Frame / Soeren Lund).
  3. The user picks the sound from a list ("voice 3, 47x, first at 0:16") with a preview button for each.
  4. Convert to a preset: sequencer steps (control byte + absolute/relative notes per tick), ADSR, pulse width, filter, hard restart, player speed.
  Limits: songs faster than 4x are not supported (8x is used only by a few Soeren Lund tunes, so it is not planned); instruments longer than 32 steps or spread over several voices only approximate; digi/volume tricks not transferable.
