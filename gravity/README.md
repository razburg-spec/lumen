# Gravity

Stereo bus compressor, first plug-in of the Pro Partner Pack (paid subscription). JUCE 8, AAX / VST3 / AU / Standalone.

- Five modes on one knob: VCA, Vari-Mu, Diode, Discrete, Digital (original voicings, `Source/dsp/Modes.h`).
- Topology switch (feed-forward / feedback), Peak <-> AVG detector, SC HPF, external key.
- Release: Manual, AUTO (program-dependent) or SYNC (note values locked to the host tempo).
- Color (mode-voiced saturation) with 1x / 2x / 4x oversampling, Mix, Makeup, AUTO GAIN (level-matched listening).
- Meters: gain-reduction needle, IN / OUT ladders, Glue / Punch Loss balance needle.
- Rack-unit look (Pro Partner Pack design language, `Source/gui/Theme.h`, `Source/gui/RackWidgets.*`).

The DSP (`Source/dsp/GravityEngine.*`) has no plug-in dependencies, so the Pro Partner Rack can compile the
same engine.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release            # -DGRAVITY_SCREENSHOT_TOOL=ON -DGRAVITY_STATE_TEST=ON
cmake --build build
cmake -S test -B test/build -DJUCE_DIR=$PWD/build/_deps/juce-src && cmake --build test/build   # engine render test
```
