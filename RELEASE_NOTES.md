**outSIDer** – a C64 SID synthesizer by [Particular-Sound](https://www.particular-sound.de).
Idea and concept by Frank "Xenox" Neumann · built with Claude.

Cycle-exact 6581 / 8580 emulation (reSIDfp) with a tracker-style waveform sequencer for all three voices, filter envelope, Poly / Mono / Arp modes and a preset browser with your own presets.

### New in 1.0

The first full release – thank you to everyone who tested along the way.

- **64 factory presets:** 34 by Frank "Xenox" Neumann (starting with "FN -"), among them sound sets that load a whole program change list made from 20CC tunes and his own song "A Sign Of Life", plus 30 classic C64 sounds – 12 of them new: Wah Bass, Funk Pulse Bass, Triangle Sub Bass, Vibrato Lead, Arp 7th, Strings 8580, Ring Mod Gong, Open Hi-Hat, Explosion, Siren, Coin, Power Up. Frank's **Init** is the start sound.
- **Manual (PDF)** in every download: installation (including Maschine+), every control, the sequencer, presets, program change list, .sid import, MIDI export and MIDI learn.
- **The selected voice is easy to see:** "VOICE 1/2/3" in the voice panel, a thin frame around its sequencer, the other sequencers slightly dimmed (they light up under the mouse).
- **Rename program change slots:** right-click a slot, type, Return (Esc cancels).
- Long preset names in the browser get a smaller font instead of being cut off.
- Fix: the browser, save, program and .sid windows now cover the voice frame.

### New in 0.10.4

- **The selected voice is easy to see:** the voice panel says "VOICE 1/2/3" in orange, its sequencer has a frame, and the other two sequencers are slightly dimmed – they stay fully usable and light up as soon as the mouse is over them.

### New in 0.10.3

- **Fix: pulse width modulation with the waveform sequencer.** A step with a value in the PULSE table set the pulse width again on every tick while it was held (a one-step loop, or the last step without loop) and on every pass of a loop, so the PW modulation (Ping-Pong, Rising) seemed switched off. A held step no longer sets its table values again, and with PW modulation switched on the pulse table only shapes the first pass; after that the modulation runs freely. With PW modulation on Static, pulse tables work as before (set on every pass, like in a tracker).

### New in 0.10.2

- **Ring modulation and sync from .sid songs:** a sound that uses ring modulation or sync needs the voice before it running (voice 1 is modulated by voice 3, voice 2 by 1, voice 3 by 2). The .sid import now measures the usual distance of that voice to the played note in the song and sets it up silently (no waveform, oscillator running, transposed to that distance). The hint line says which voice was used. In the song the modulating voice may play its own melody; outSIDer keeps the most common distance.

### New in 0.10.1

- **.sid songs to MIDI:** *Export MIDI…* in the .sid window saves the song's notes as a MIDI file: one track per SID voice (channels 1–3), the tempo guessed from the note grid (notes sit on the DAW grid, one bar lead-in), and a Program Change before each note whose sound changes. Sounds you imported into program change slots in that window use their slot number; the others use their number in the list (import sounds 01–N into slots 1–N). Arpeggios stay in the sounds, so only the base note is written. Tip: duplicate the outSIDer track for voices 2 and 3, the slot list is copied with it.
- **Presets keep the instrument bank:** a preset saved while program change slots are in use now stores the whole slot list (and the Program Change switch) too. Loading it brings the bank back. Presets without a bank (older ones, or saved with an empty list) leave the current bank alone.

### New in 0.10.0

- **Import sounds from .sid songs:** choose a `.sid` file in *Import instrument…* (··· menu of a voice, preset browser or program change list). outSIDer runs the song's own player, finds the sounds used in it (waveform/arpeggio program, ADSR, pulse width, filter, vibrato, player speed) and lists them with voice, how often they are used and when they are first heard. A small player plays the song: click a sound to hear it in the song, mute voices 1–3, jump with the progress bar, switch between the songs of a file. Double-click or *Import* puts the sound into voice 1, 2 or 3 (from the program change list: straight into the selected slot). **Several at once:** Cmd-click (Windows/Linux: Ctrl-click) or Shift-click marks several sounds; *Import N to slots* puts them into the next free program change slots from the selected slot on (used slots are skipped, never overwritten). Drum steps keep their fixed pitch, melodic steps follow the keyboard. Songs that run their music outside an interrupt (some RSID files) and digi/volume tricks cannot be imported; songs faster than 4x are imported at 4x.
- **Undo / redo** for knobs, switches and sequencer edits: Cmd+Z / Ctrl+Z, Cmd+Shift+Z / Ctrl+Shift+Z or Ctrl+Y, also in the ··· menu of each sequencer.
- **MIDI learn:** right-click a knob → *MIDI Learn…*, then move a controller on your keyboard. *Forget MIDI CC* removes it again. The assignments are saved with your project; Esc cancels learning.

### New in 0.9.1

- **Much less CPU while silent:** when no note sounds (all voices released, Orig. noise off), outSIDer stops clocking the SID emulation after a quarter of a second. On Maschine+ and with many instances in a DAW this saves almost all CPU of idle instances. The sound does not change.
- Maschine+ panel picture without a fixed version number.
- Linux build optimised for x86-64-v2 CPUs (SSE4.2, 2009 or newer, incl. the Maschine+ Atom): about 10 % less CPU with the 6581.

### New in 0.9.0

- **Refined look:** screws in the panel corners, more depth (soft light from the top, a fine grain, recessed tracker and value windows), a thin frame around the Particular-Sound logo and a strip of C64 colour blocks under the header.
- **Live oscilloscope** in the header shows the SID output.
- **Linux: portable build** — the C++ runtime and FreeType are linked in and fontconfig is no longer used, so the plugin only needs libc and libm. Fixes "Create VST3 modules failed" on Maschine+.

### New in 0.8.1

- **Parameter order:** the eight main sound controls come first (Cutoff, Resonance, Attack, Decay, Sustain, Release, Pulse Width, Volume), so hosts that show "the first page" of a plug-in — like the Maschine+ — put them on their knobs. Automation in existing projects is not affected.
- **Maschine+ panel:** pictures and instructions for an outSIDer PANEL page on Maschine+ in `tools/maschine` (needs Native Instruments' "Add a plug-in panel" example).

### New in 0.8.0

- **Linux version** (x86_64): VST3, CLAP and Standalone, built on Ubuntu 22.04. Also meant for the **Maschine+** with firmware 2.4 (Maschine Plus Lab), which loads third-party VST3 plugins for Linux.
- **PAL/NTSC switch removed:** outSIDer always uses PAL timing (50 Hz), like the tracker imports and Host sync. Presets and projects saved with NTSC load as PAL; pitch stays the same, the sequencer ticks run at 50 instead of 60 Hz.

### New in 0.7.2

- **Windows standalone: ASIO support.** In *Options → Audio/MIDI Settings* choose *ASIO* as the audio device type and select your interface's ASIO driver. (ASIO is a trademark of Steinberg Media Technologies GmbH; the ASIO SDK is used under the GPLv3.)

### New in 0.7.1

- Program change list: **MIDI Program Change On/Off** switch, so you can try other presets while a song with program changes plays.
- Program change list: **Import instrument…** loads a GoatTracker / SID-Wizard instrument straight into the selected slot.

### New in 0.7.0

- **Program change list:** 32 slots per project (list button next to save). MIDI Program Change switches all voices to the sound in a slot, so bass and snare can alternate in one track like in a tracker. Saved with the DAW project.
- **Version number** next to the outSIDer name in the main window and the credits.

### New in 0.6.0

- **Pulse and filter tables:** tabs WAVE | PULSE | FILTER above each sequencer, per-step pulse width and filter cutoff like in SID-Wizard and GoatTracker.
- **Import tracker instruments:** GoatTracker 2 (.ins) and SID-Wizard (.swi), via ··· → *Import instrument…* or the preset browser.
- **Host tempo sync:** new player speed *Host*, the sequencer follows the DAW tempo (125 BPM = one PAL frame per tick).
- **Hard restart *2 Frames*** (like SID-Wizard's HR type 2); factory drums now use *Long*.
- **Shift + drag** for fine knob adjustment; knob values can be typed in their unit (120 ms, 1.5 s, 25 %, +12 ct, 8 Ticks).
- Sequencer **scrollbar** and calm touchpad scrolling.
- **Orig. noise** switch: optional authentic SID background hiss and oscillator bleed (off by default).

### Downloads

| System | File | Formats |
|---|---|---|
| Windows 10/11 (64 bit) | `outSIDer-…-Windows.zip` | VST3, CLAP, Standalone |
| macOS 12+ (Apple Silicon and Intel) | `outSIDer-…-macOS.zip` | AU, VST3, CLAP, Standalone |
| Linux x86_64 (Ubuntu 22.04 or newer, Maschine+) | `outSIDer-…-Linux.tar.gz` | VST3, CLAP, Standalone |

Each package contains an `INSTALL` text file with step-by-step instructions.

**Note:** the plugins are not signed. On macOS, run the `xattr` command from `INSTALL-macOS.txt` after copying. On Windows, the standalone app may show "Windows protected your PC": click *More info → Run anyway*.

outSIDer is free software under the GNU GPL v3. Source code: this repository.
