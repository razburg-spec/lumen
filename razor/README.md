# Shear (formerly Razor)

Oversampled clipper, third plug-in of the Pro Partner Pack (paid subscription). JUCE 8, AAX / VST3 / AU / Standalone.

- Shape: one continuous curve family from a hard clip to a rounded saturation, always bounded by the ceiling.
- Warmth: asymmetric curve (even harmonics), DC removed.
- Oversampling 1x to 16x in real time, up to 32x offline, plus first-order ADAA in the clipper (about -80 dB
  aliasing at 4x on a hard-clipped 4 kHz tone). The latency is the same at every factor.
- Transient / Body: the ceiling is lowered separately during attacks and between them (fast/slow envelope detector).
- Bands: Linkwitz-Riley 2-band split, each band clipped at its own ceiling before the final clipper.
- M/S: the mid is clipped against the room the side leaves under the ceiling; the side stays untouched.
- Mix, Delta, Level Match, Lock (0.5 ms look-ahead gain stage that holds the ceiling after the filters).
- Meters: clip-depth VU, In/Out ladders, Clip Map screen (rolling waveform with each clip marked, red on attacks,
  blue on the body), transfer curve, clip share and an audibility meter.

The DSP (`Source/dsp/`) has no plug-in dependencies, so the Pro Partner Rack compiles the same engine.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release            # -DRAZOR_SCREENSHOT_TOOL=ON -DRAZOR_STATE_TEST=ON
cmake --build build
cmake -S test -B test/build -DJUCE_DIR=$PWD/build/_deps/juce-src && cmake --build test/build   # engine render test
```

The rack faceplate is a Blender render (`tools/render3d`, see Gravity); rerender `panel.py` from the screenshot
tool's layout JSON (`RAZOR_LAYOUT_JSON=...`, `RAZOR_STRIP_JSON=...`) whenever the layout changes.
