# outSIDer panel for Maschine+

Maschine+ (firmware 2.4, Maschine Plus Lab) never opens a plug-in's editor. With the
"Add a plug-in panel" example from Native Instruments, a plug-in can get a PANEL page:
two backgrounds (480 × 237, one per display) and eight knobs that follow the plug-in's
first eight parameters. outSIDer puts its main controls first:

Cutoff · Resonance · V1 Attack · V1 Decay · V1 Sustain · V1 Release · V1 Pulse Width · Volume

## Files

- `outsider_panel.py` draws the pictures (needs cairocffi and Montserrat):
  `python3 outsider_panel.py pictures`
- `pictures/` the finished pictures: `outsider-background-left.png`,
  `outsider-background-right.png`, `outsider-knob.png` (64 frames of 66 × 66)

## Build the overlay

1. Get `panel-overlay.tar.gz` from the page "Add a plug-in panel" of the Maschine Plus Lab
   portal and unpack it. (Its three changed Maschine files belong to inMusic NI and are not
   part of this repository.)
2. Copy the three PNGs from `pictures/` into its `pictures/` folder.
3. In `make_overlay.py`, add to `PANELS`:

   ```python
   "outsider": {"background": "outsider-background", "knobs": ["outsider-knob"] * 8, "text": "rgb(232, 149, 74)"},
   ```

4. `python3 make_overlay.py Custom/3.7.3 Custom/3.7.3`
5. Copy `Custom/3.7.3` to `Native Instruments/Maschine Resources/Custom/3.7.3` on the SD card,
   then on the device: Settings > SYSTEM > ADVANCED > Custom Resources on, RELOAD.

The folder name must match the Maschine version on the device. For another version press
EXPORT on the device and run `make_overlay.py <Built-in/version> <Custom/version>`.
