# Gravity User Guide

Gravity is a stereo bus compressor with five modes. The controls are the same in every mode, so you can switch modes freely and hear the same settings in a different voice. Gravity opens with no processing (ratio 1:1): turn up the ratio and bring the threshold down to start.

## Modes

Each mode is a different gain element, not just a different curve. It changes how the compressor hears the signal, how fast it moves, how its release breathes, and what the element itself adds while it works. That colour grows with the amount of gain reduction and is there even with Color at 0%; Color adds the stage's extra saturation on top.

- VCA: fast and exact, near-hard knee, listens to peaks. Punchy glue for drums and the mix bus, with a faint edge as it works harder.
- Vari-Mu: tube-style. Hears average level, wide knee, the ratio grows as you push. Slow attack (about 3.5x the setting), long breathing release that follows the music, and warm even harmonics that rise with gain reduction.
- Diode: thick and aggressive. Grabs big transients faster than small ones, medium release with some program dependence, and a dense, gritty colour (mostly odd harmonics) that grows the harder it works.
- Discrete: open and fast. Its detector ignores the deep lows, so kicks and bass no longer pull the whole mix down. Quick attack and release and a very subtle sheen.
- Digital: transparent and precise. Hard knee, peak sensing, very fast attack, no colour at all. Exactly what the controls say.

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

## Link

- LINK (under Mix): click to step Off, 1, 2, 3, 4. All Gravity instances on the same number compress together, as if they sat on one bus: each one keeps its own settings, but whenever one of them compresses, the others are pulled down by at least as much. Use it for stems you master separately (drums, music, vocals), or for an immersive mix spread over several tracks (a bed and its height channels). The gain reduction readout shows how many other instances are in the group. Linking works between instances of the same format in the same session, with one buffer of delay between them; for sample-exact linking put the tracks on one bus instead.

## Immersive (speaker layouts)

Put it on a track or bus with a speaker layout from 5.0 up to 9.1.6 (5.1, 7.1, 7.1.2, 7.1.4, 7.1.6, 9.1.6 and the rest; in Pro Tools Studio up to 7.1.6, 9.1.6 needs Pro Tools Ultimate). On mono and stereo tracks nothing changes. On a speaker layout:

- Zone Link: the channels are grouped into zones: front (L C R and wides), surrounds, and tops, each with its own detector. At 100% every speaker gets the same gain reduction, exactly like a stereo bus compressor, and the image never moves. Lower values let each zone breathe more on its own, and 0% compresses each zone independently.
- LFE: off (the default), the LFE channel passes untouched, bit for bit (no compression, Color, Mix or Makeup). On, it is compressed as its own zone.
- The Glue Meter window shows a bar for every speaker, with the glue reading on top, and the gain reduction readout shows each zone (F, S, T).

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
