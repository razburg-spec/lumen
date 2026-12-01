# Velum

Smart de-esser of the Surgical Partner Pack (Raz Burg AudioCrafts). Modes: Single, Dual (Sh + S) and
Sense, which learns the singer and places up to six narrow dynamic bands. Obsidian look (shared/obsidian).

## Build

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE]
    cmake --build build

Options: `PRO_PACK_EVALUATION` (evaluation gaps, ON for the release), `VELUM_SCREENSHOT_TOOL`, `VELUM_STATE_TEST`.

## DSP test

    cmake -B test-build -G Ninja -DJUCE_DIR=/path/to/JUCE test && cmake --build test-build && test-build/VelumRenderTest

## 3D renders

The faceplate and knob sprites in Resources/render come from shared/obsidian/render3d (Blender 5 / bpy):

    VELUM_LAYOUT_JSON=layout.json VelumScreenshot shots 2      # writes the layout
    python faceplate.py layout.json Resources/render/panel.jpg 2 64
    python knob.py Resources/render/knob_big.png 176 2 48
    python knob.py Resources/render/knob_small.png 70 2.5 48
    python knob.py Resources/render/knob_mini.png 50 3 48

Re-render the faceplate whenever the layout changes.
