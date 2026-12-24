# outSIDer in the browser

A playable demo of outSIDer: the real engine (reSIDfp + the outSIDer player and sequencer)
compiled to WebAssembly and running in an AudioWorklet, with all 64 factory presets,
the main controls, an oscilloscope, the three sequencers and a keyboard (mouse / touch,
computer keys, Web MIDI where the page is allowed to use it).

- `site/` – the page: `index.html`, `outsider.wasm`, `presets.json`, `logo.png`.
  Any static web host can serve it (GitHub Pages, your own site).
- `src/` – the WebAssembly entry points (`outsider_wasm.cpp`), the shared patch field list
  (`PatchFields.h`) and the single-thread stand-ins for the build (`wasm_compat.h`).
- `build.sh` – builds `site/outsider.wasm` with the Zig toolchain (`pip install ziglang`).
- `presets.json` comes from the `web_presets` tool (built with `-DBK_BUILD_TESTS=ON`):
  `./web_presets ../web/site/presets.json`.
