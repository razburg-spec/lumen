# Plugin QA suite

Independent checks run over every plugin build (VST3) on Linux, used for the 2026-12-07 audit.

- `host/` – RbaQaHost: loads one VST3 and runs one test (render matrix, NaN/Inf recovery, latency vs. reported,
  bypass alignment, parameter-step clicks, denormals, CPU, state round trip, loud/ceiling, editor size + screenshot).
  Build: `cmake -S qa/host -B build-qa -G Ninja -DCMAKE_BUILD_TYPE=Release -DRBA_JUCE_DIR=/path/to/JUCE-8.0.4`.
- `run_suite.py <tag> <plugin.vst3> <out.jsonl>` – the full matrix (44.1–192 kHz; blocks 1/7/64/511/4096/variable;
  mono, stereo and every immersive layout the plugin accepts). `analyze.py results/*.jsonl` prints the findings.
- `ceiling.py <plugin.vst3> Ceiling` – true-peak check for Vertex / Shear.
- `pluginval_all.sh tag:path ...` – pluginval at strictness 10 (needs xvfb-run).
- `state_tests.sh` – builds and runs every plugin's saved-state fixture test.
- `editor_shot.sh WxH dpi plugin.vst3 out.png`, `shots_all.sh` – opening size and screenshots per screen size (Xvfb + openbox).
- `build_all.sh` – builds the VST3 of each plugin from its branch worktree (SPECS env var).

Paths inside the scripts point at the cloud session layout (/home/claude/...); adjust before reuse.
Note: VST3 hosts never send blocks larger than the prepared size (JUCE's VST3 wrapper would overflow first),
so oversized-block tests must be done by linking the processor directly, not through VST3.
