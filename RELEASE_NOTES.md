**outSIDer** – a C64 SID synthesizer by [Particular-Sound](https://www.particular-sound.de).
Idea and concept by Frank "Xenox" Neumann · built with Claude.

Cycle-exact 6581 / 8580 emulation (reSIDfp) with a tracker-style waveform sequencer for all three voices, filter envelope, Poly / Mono / Arp modes and a preset browser with your own presets.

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

Each package contains an `INSTALL` text file with step-by-step instructions.

**Note:** the plugins are not signed. On macOS, run the `xattr` command from `INSTALL-macOS.txt` after copying. On Windows, the standalone app may show "Windows protected your PC": click *More info → Run anyway*.

outSIDer is free software under the GNU GPL v3. Source code: this repository.
