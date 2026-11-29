# Vertex

True-peak mastering limiter, second plug-in of the Pro Partner Pack (paid subscription). JUCE 8, AAX / VST3 / AU / Standalone.

- Two voices: Glass (clean) and Ember (valve warmth, softer knee, slower release).
- True-peak ceiling per ITU-R BS.1770-4 (4x interpolation guard after the downsampler), or sample peak.
- Oversampling 1x to 16x in real time, up to 32x for offline renders; linear or minimum phase. The latency is
  the same at every factor, so real time and bounce line up.
- Look-ahead (0 to 5 ms) with a linear or soft (S-curve) envelope that provably meets every peak in time.
- Release with program-dependent Auto mode.
- Bass Protect: on low-end hits (a kick) the low band takes up to 8 dB of the reduction itself and recovers in ~60 ms,
  so the kick no longer pumps the mix; sustained bass is limited with everything else (never thinned out).
- Stereo: Width (widening above 250 Hz only, correlation-safe, level-compensated; narrowing on the whole side) and
  Mono Bass (4th-order side high-pass) before the limiter.
- Delta, Level Match, TPDF dither (24/20/16 bit), loudness targets.
- Meters: gain-reduction VU, In/Out ladders, loudness screen (rolling waveform with GR, momentary, short term,
  integrated, LRA, true-peak max, correlation), and an assistant that proposes a starting point for the target.

The DSP (`Source/dsp/`) has no plug-in dependencies, so the Pro Partner Rack can compile the same engine.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release            # -DVERTEX_SCREENSHOT_TOOL=ON -DVERTEX_STATE_TEST=ON
cmake --build build
cmake -S test -B test/build -DJUCE_DIR=$PWD/build/_deps/juce-src && cmake --build test/build   # engine render test
```

The rack faceplate is a Blender render (`tools/render3d`, see Gravity); rerender `panel.py` from the screenshot
tool's layout JSON (`VERTEX_LAYOUT_JSON=...`) whenever the layout changes.
