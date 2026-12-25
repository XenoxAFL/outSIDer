# outSIDer – SID Synthesizer

**Idea and concept by Frank "Xenox" Neumann / [Particular-Sound](https://www.particular-sound.de)** · built with Claude

A synthesizer plugin that emulates the Commodore 64 SID chip (6581 and 8580) cycle-exactly, using **reSIDfp**, the same engine that powers VICE and sidplayfp. At its heart is a **tracker-style waveform sequencer** for all three voices, so the classic C64 sounds are just a few clicks away.

**Try it in your browser:** [xenoxafl.github.io/outSIDer](https://xenoxafl.github.io/outSIDer/) – the real engine and all 64 presets, no install.

Formats: **AU** (Logic), **VST3** (Ableton and others), **CLAP**, **Standalone**.

If you like my work, buy me a coffee: https://buymeacoffee.com/xenox_particularsound

A website version of this plugin is available here: https://xenoxafl.github.io/outSIDer/

<img width="1382" height="1083" alt="Bildschirmfoto 2026-12-19 um 16 34 15" src="https://github.com/user-attachments/assets/2a7e80bd-544d-41a2-a2ff-23ae95d2d184" />

<img width="1387" height="1084" alt="Bildschirmfoto 2026-12-19 um 16 34 30" src="https://github.com/user-attachments/assets/a35eb3d6-5cb3-43f6-a9fa-4e7d3b3b11ff" />

<img width="1391" height="1088" alt="Bildschirmfoto 2026-12-19 um 16 34 51" src="https://github.com/user-attachments/assets/06a9d942-e550-4808-9e9a-66b7ac6a7370" />

**Download:** ready-to-use packages for Windows, macOS and Linux are on the [Releases page](https://github.com/XenoxAFL/outSIDer/releases/latest).

---

## Building on macOS

Requirements: Xcode (run it once after installing) and CMake (`brew install cmake`, or the CMake app from cmake.org).

```bash
cd outSIDer
cmake -B ~/Builds/outSIDer -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build ~/Builds/outSIDer --config Release
```

CMake downloads JUCE and the CLAP extensions on the first run, so you need an internet connection. Use a build folder outside iCloud-synced folders such as Documents or Desktop. For a universal binary (Apple Silicon and Intel), leave out `-DCMAKE_OSX_ARCHITECTURES=arm64`.

When the build finishes, AU and VST3 are copied into `~/Library/Audio/Plug-Ins/` automatically. To install CLAP, copy it by hand:

```bash
mkdir -p ~/Library/Audio/Plug-Ins/CLAP
cp -R ~/Builds/outSIDer/OutSIDer_artefacts/Release/CLAP/outSIDer.clap ~/Library/Audio/Plug-Ins/CLAP/
```

**Troubleshooting**

- *CMake reports "No CMAKE_C_COMPILER could be found" or Xcode plug-in errors:* run `sudo xcodebuild -runFirstLaunch`, then delete the build folder and try again.
- *`cmake: command not found` although the CMake app is installed:* run `echo 'export PATH="/Applications/CMake.app/Contents/bin:$PATH"' >> ~/.zshrc && source ~/.zshrc`
- *Logic doesn't show the plugin:* restart Logic, or validate it by hand with `auval -v aumu Otsd Ptsd`.
- *macOS blocks the unsigned plugin:* `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/outSIDer.component`

### Windows builds and release packages (GitHub Actions)

The repository contains a workflow (`.github/workflows/build.yml`) that builds outSIDer on GitHub's own machines whenever you push to GitHub:

- **Windows:** VST3, CLAP and Standalone (64 bit, built with Visual Studio)
- **macOS:** AU, VST3, CLAP and Standalone as a universal binary (Apple Silicon and Intel)
- **Linux:** VST3, CLAP and Standalone (x86_64, built on Ubuntu 22.04; also for the Maschine+)

After a push, open the repository on GitHub → **Actions** → the latest run → **Artifacts**, and download `outSIDer-Windows`, `outSIDer-macOS` or `outSIDer-Linux`. Each package contains an installation guide (`INSTALL-Windows.txt` / `INSTALL-macOS.txt` / `INSTALL-Linux.txt`) and can be passed on as it is.

---

## Quick guide

**Top:** play mode (Poly / Mono / Arp), chip model (6581 / 8580, always PAL timing), player speed (multispeed 1x–4x, or **Host**: the sequencer follows the DAW tempo, at 125 BPM one tick is exactly one PAL frame and a 16th note is 6 ticks), hard restart (Off, Short = test bit, Long = 1 frame, 2 Frames) and legato.

**Middle:** the sound of the selected voice (envelope, pitch, pulse width, vibrato), the SID filter with its own envelope (attack, decay, sustain, release and a positive or negative amount), and global settings. Pick the voice with **1 / 2 / 3**, or just click into its sequence. Double-click any knob to reset it. Hold **Shift** while dragging for fine adjustment. Knob values can be typed in their unit: "120" on Attack picks the nearest SID step (100 ms), "1.5 s", "25 %", "+12 ct" and "8 Ticks" work as well.

**Bottom:** the waveform sequencer, three voices side by side, one row per step. Scroll with the mouse wheel, the touchpad or the scrollbar on the right.

| Column | How to use it |
|---|---|
| **#** | Click: the sequence ends here |
| **L** | Click: set or remove the loop start |
| **WAVE** | Click to choose a waveform; drag vertically or use the mouse wheel to step through them |
| **NOTE** | Drag vertically or use the mouse wheel to set semitones; double-click resets |
| **G** | Gate. Turning it off releases the note within the sequence. |
| **R / S** | Ring modulation / hard sync by the source voice (voice 1 ← 3, 2 ← 1, 3 ← 2) |
| **A** | Absolute note: fixed pitch regardless of the key played (for drums) |

**Hex view:** the *Hex view* switch below the sequencer shows the WAVE column as the SID control byte ($D404), the way trackers do: waveform in the first digit (1 = triangle, 2 = saw, 4 = pulse, 8 = noise, 3/5/6/7 = combined waveforms, 0 = off), ring, sync and gate in the second (4, 2, 1). So `41` is pulse with gate, `81` noise with gate, `15` triangle with ring modulation. Click a value to type a new one. Hovering over a waveform immediately shows its hex value (and in hex view the waveform name) next to the mouse pointer.

Dragging over several rows in the flag columns (G, R, S, A) paints them. **Length** and **Speed** in the column header respond to dragging or the mouse wheel. **···** opens templates (arps, sounds, drums) as well as copy, paste and clear.

**Pulse and filter tables:** the tabs **WAVE | PULSE | FILTER** above each sequencer switch the step list to the pulse width or filter cutoff per step, like the tables in SID-Wizard and GoatTracker. Click or drag to draw values (dragging across rows draws a curve), use the mouse wheel for fine steps, double-click to type a value, right-click to clear it ("--" = no change). A pulse value sets the pulse width when the step starts; pulse modulation continues from there. With pulse modulation switched on, the values only apply on the first pass through the sequence; when it loops, the modulation runs freely. A filter value replaces the Cutoff knob until the next note; the SID has one filter, so it affects every filtered voice. In hex view the values show as SID register values ($800 = 50 %).

**Import tracker instruments:** **···** → *Import instrument…* (or the button in the preset browser) loads a GoatTracker 2 (`.ins`) or SID-Wizard (`.swi`) instrument into the voice: ADSR, waveform/arpeggio table as steps (one step per frame), pulse and filter programs as pulse modulation or per-step tables, vibrato and transpose. Filtered instruments also set the (shared) filter type, resonance and cutoff. Tracker instruments are timed for player 1x. Chord tables, pattern commands in wave tables and detune columns are not part of an instrument file and are left out.

**Import from .sid songs:** pick a `.sid` file in *Import instrument…*. outSIDer plays the song's own player routine in the background and lists every sound it finds (voice, how often it is used, first use). Click a sound to hear it in the song (the player starts just before its first use), mute song voices with 1 / 2 / 3, click the progress bar to jump, Space plays or stops. Double-click a sound or press *Import* to put it into the chosen voice; the player speed (multispeed songs) is set too. Cmd-click (Ctrl-click) or Shift-click marks several sounds; *Import N to slots* stores them in the next free program change slots from the selected slot on, skipping used slots. Steps whose pitch never changes in the song (drums, noise hits) are absolute notes, the others follow the keyboard.

**.sid to MIDI:** *Export MIDI…* in the .sid window writes the song's notes as a MIDI file with one track per SID voice and Program Changes that switch to the matching slots (the slots you imported to in that window, otherwise slot = sound number). The tempo is taken from the note grid.

**Undo / redo:** Cmd+Z / Ctrl+Z undoes knob, switch and sequencer changes, Cmd+Shift+Z / Ctrl+Shift+Z (or Ctrl+Y) redoes them. Loading a preset starts a fresh history.

**MIDI learn:** right-click a knob → *MIDI Learn…* and move a controller (CC 0–119). Right-click again → *Forget MIDI CC* to remove it. Saved with the project.

**Program change list:** the list button next to the save button opens 32 slots that belong to your project. Select a slot and press *Store current sound* (or double-click an empty slot) to put the sound you are editing there. MIDI Program Change 1–32 then switches all voices to that sound on the next note — like an instrument change in a tracker, e.g. bass and snare alternating in one track. Chip, Orig. noise and output stay as they are; empty slots are ignored. *Load* brings a slot's sound into the editor. The list is saved with the DAW project, and with a preset you save while slots are in use (loading such a preset brings the list back; presets without a list leave it alone). *Import instrument…* in the list loads a GoatTracker or SID-Wizard instrument straight into the selected slot. The switch *MIDI Program Change On/Off* lets you ignore program changes while you try other presets during playback. Higher program numbers are ignored. Use one plugin instance per track for more parts or more sounds. Right-click a slot to rename it.

**Orig. noise** (Global panel): off by default for a calm sound in the DAW. Off stops the oscillators of notes that have fully died away (a real SID keeps leaking a faint tone), turns the emulated analog background hiss down to digital silence and lets the chip settle quietly on load. Switch it on for the authentic chip behaviour. The setting is saved with your project but not with presets.

Resize the window from the bottom-right corner; the size is saved with your project.

**Manual:** [docs/manual/outSIDer-Manual.pdf](docs/manual/outSIDer-Manual.pdf) (also in every download).

**Presets:** outSIDer comes with 64 factory presets – 34 by Frank "Xenox" Neumann ("FN - …", some of them sound sets that load a whole program change list) and 30 classic C64 sounds. Click the preset name to open the preset browser: categories on the left, All / Factory / User and search on top. A click loads a preset, a double-click loads it and closes the browser. To save your own sound, click the disk icon, enter a name, pick a category and press Save. Your presets show up in the browser with a USER tag (hover one to delete it), and the ‹ › buttons step through them too. They are stored as files in `~/Library/Audio/Presets/Particular-Sound/outSIDer/`, so you can back them up or share them with other outSIDer users. **Show folder** in the save dialog opens that folder.

---

## Project layout

```
source/engine/    sound engine without JUCE (player, sequencer, presets)
source/plugin/    JUCE plugin: parameters, user interface, sequencer
resources/        Montserrat (SIL OFL 1.1), Particular-Sound logo
external/residfp  reSIDfp (libresidfp, GPL v2+), version in UPSTREAM_COMMIT
tests/            render_presets: renders every preset to a WAV file
```

## Credits and license

- reSIDfp: Dag Lem, Antti S. Lankila, Ken Händel, Leandro Nini (GPL v2+)
- JUCE 8: Raw Material Software (AGPLv3)
- clap-juce-extensions: Paul Walker and the free-audio team (MIT)
- Montserrat: Julieta Ulanovsky and contributors (SIL Open Font License 1.1)

outSIDer is released under the GPL v3 or later. The Particular-Sound logo is excluded from this license and remains the property of Particular-Sound.
