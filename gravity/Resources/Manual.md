# Gravity User Guide

Gravity is a stereo bus compressor with five modes. The controls are the same in every mode, so you can switch modes freely and hear the same settings in a different voice. Gravity opens with no processing (ratio 1:1): turn up the ratio and bring the threshold down to start.

## Modes

- VCA: fast and exact. Punch and glue for drums and the mix bus. The classic choice for "gluing" a mix.
- Vari-Mu: tube-style. The ratio starts gentle just over the threshold and grows as you push harder, with slower, smoother movement and warm even harmonics.
- Diode: thick and dense. The harder it compresses, the more color it adds. Great on drum buses and for a weighty master.
- Discrete: open and expensive-sounding. Gentle movement, a solid low end and very subtle color.
- Digital: transparent and precise. Exactly what the controls say, with no color unless you add it.

## Compressor

- Threshold: the level where compression starts.
- Ratio: how strongly the level is reduced above the threshold (1:1 = off).
- Attack: in milliseconds. Slower attack lets transients through and adds punch; faster attack controls peaks.
- Release: how quickly the compressor lets go.
- AUTO: program-dependent release. Quick after short peaks, slow and smooth under sustained compression. The Release knob rests while Auto is on.
- SYNC: locks the release to the song tempo. The Release knob then picks a note value (1/64 to one bar), so the compressor breathes in time with the groove.

## Detector

- Peak / AVG: what the compressor reacts to. PEAK reacts to every transient; AVG reacts to the average level, which is smoother and more musical. Anything in between blends the two.
- SC HPF: keeps the low end from pushing the compressor. It only changes what the detector hears; the sound stays full.
- EXT KEY: compress from the host's sidechain input instead of the track (route a sidechain in your DAW).
- Topology: Feed-forward listens to the input and is tight and exact. Feedback listens to the output, which is smoother and more forgiving.

## Color

- Color: harmonic saturation in the voice of the selected mode. It adds harmonics, not level.
- Oversample: 1x, 2x or 4x for the Color stage. Higher settings keep the top end cleaner when you push Color hard.

## Output

- Mix: blend of the compressed and the original signal, for parallel compression.
- Makeup: output gain.
- AUTO GAIN: level-matched listening. The output follows the input level, so when you bypass or change settings you hear the compression itself and not just "louder". The amount it applies shows on the gain reduction meter.

## Meters

- Gain Reduction: how much the compressor is reducing the level right now.
- IN and OUT: input and output level.
- Glue Meter (Squash / Glue): shows whether the compression is helping. The needle moves toward GLUE when the level swings of the music are being smoothed into one cohesive sound, and toward SQUASH when the transients (the peaks above the average level) are being flattened more than the music is being glued. The readout shows both amounts in dB. If it leans toward Squash, try a slower attack, a lower ratio or more AVG.

## Tips

- Mix bus glue: VCA, 2:1, attack 30, AUTO release, 1 to 3 dB of gain reduction.
- Drum bus: Diode, 10:1, fast attack, Mix around 50% for parallel crush.
- Mastering: Discrete or Digital, 1.5:1 or 2:1, slow attack, AVG detector, SC HPF around 60 Hz.

## Presets

37 factory presets in five groups, each a starting point: set the threshold for the gain reduction you want, then fine-tune.

- Mix Bus: Gentle Glue, Classic 4:1 Glue, Mix Into It, Punchy Mix Bus, Tube Bus Warmth, Open Top Polish, Parallel Mix Bus.
- Mastering: Mastering Glue, 1 dB Touch, Transparent Control, Tube Mastering, Thick Master, Loud Modern Master, Slow Leveler, Parallel Master, Dynamic Classical, Analog Warmth Master.
- Genre Bus: Rock Bus, Pop Sheen, Hip-Hop Low End, EDM Pump, Acoustic & Jazz, Orchestral & Film, Metal Wall.
- Drums: Drum Bus Smash, Parallel Crush, Drum Glue, Kick & Snare Punch, Room Breathe, Snap and Hold, Lo-Fi Grit.
- Vocals & Keys: Vocal Bus Level, Backing Vocal Glue, Guitar Bus, Strings & Pads, Synth Pump, Piano Smooth.

## Shortcuts

- Double-click a knob: reset it.
- Shift, Cmd/Ctrl or Option/Alt while dragging: fine adjustment.
- Undo and Redo: up to 100 steps. Reset: back to no processing.
