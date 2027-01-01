# The Recorder's case

A 3D-printed case for the Waveshare ESP32-S3-ePaper-1.54 with a battery: 43.4 × 51.8 × 16.25 mm, two keys, a strap slot, and no
screws.

<img src="parts.png" width="600" alt="The parts as they lie on the printer: back, front and two keys">

> **Prototype.** How firmly the halves snap together, the fit of the USB-C opening, and the space for battery and memory card have
> not been confirmed on a printed copy of this version.

## Print it

Open [`recorder-case.3mf`](recorder-case.3mf) in Bambu Studio. It holds all parts, laid out for a Bambu Lab A1 mini: PLA, 0.2 mm layers,
2 walls, 15 % infill, no supports. It takes about 45 minutes and 13 g. For another printer, choose yours and slice again.

If the front does not go on, lightly sand the outside of the rail in the back.

## Change it

The design is in [`source/`](source), for [OpenSCAD](https://openscad.org). It grew step by step, and each file builds on earlier ones;
the last step is `clean-skin-print-sd-deep.scad`. `./build.sh` makes the parts as STL files in `build/`.

`recorder-case.3mf` and `parts.png` are made from the source. They are kept here so that printing needs no OpenSCAD.

## Credit and license

The case is a modified version of the
[Waveshare ESP32-S3 ePaper 1.54 Case – Chaya2MQTT](https://makerworld.com/en/models/3505578-waveshare-esp32-s3-epaper-1-54-case-chaya2mqtt)
by [EyJunge1](https://makerworld.com/en/@eyjunge1), from the variant without a battery. Thank you for sharing it!

**Everything in this folder is under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)**, like the original, and not under
the license of the rest of the project. If you share a changed version, name EyJunge1 and this project, link the license, say
what you changed, and use the same license.

From the original come `source/third-party-back.stl`, `source/third-party-front.stl` and `source/screwless-buttons.stl`, with
their shape unchanged and only moved. These were changed or added:

- A new outer body with evenly rounded edges, and a back that is 2.6 mm deeper, for a battery
- Snaps in the corners and a rail inside the back that hold the halves together, instead of the original catches
- Larger keys that stay in place, and solid seats for the board
- A strap slot, microphone holes, a thin window for the light, and room for the memory card and the speaker
- A front cut clear of the whole board, so it closes fully at the USB-C end
- All parts print without supports
