# Shear User Guide

Shear is an oversampled clipper. It shaves the peaks off a mix, a drum bus or a single sound so you get more level, density and edge, and it shows you exactly what it cuts and where. It opens transparent (no drive, ceiling at 0 dBFS), so nothing changes until you turn up Drive or the track goes over the ceiling.

## The curve

- Shape: one continuous curve from a hard clip to a rounded saturation. At 0 (Hard) everything above the ceiling is cut straight off: the most level, the most edge. Turning right gives the curve an ever wider knee that starts bending below the ceiling: Crisp, Smooth, Round and, at the far right, Saturate, which is closer to warm drive than to a clip. The output never goes above the ceiling, whatever the Shape.
- Warmth: makes the curve asymmetric. The negative half bends earlier and flattens lower, which adds even harmonics, like a valve stage. The DC this creates is removed again. At 0 the curve is perfectly symmetric and adds only odd harmonics.

The short line under the knobs describes the Shape you have chosen, and the curve itself is drawn on the Clip Map screen.

## Clipper

- Drive: how hard the signal is pushed into the clipper. This is how much level you gain.
- Ceiling: the highest level the output may reach.
- Mix: blend of the clipped and the unclipped signal (parallel clipping). Below 100% the dry peaks come back, so Lock does more of the work.
- Level Match: takes the Drive back out of the output, so you can hear the clipping itself and not just "louder".
- Lock: the oversampling filters (and Mix) can bring back a little above the ceiling. Lock holds the ceiling exactly with a 0.5 ms look-ahead gain stage, smoothly, without clipping again. Keep it on unless the next plug-in is a limiter anyway.
- Delta: listen only to what the clipper takes away. Clicks and fizz on the peaks are fine; if you hear the music itself, you are clipping too hard.

## Transient / Body

Press On to clip the attacks of each hit and everything in between at their own depths. A detector tells the first milliseconds of a snare or a kick from what follows.

- Transient: how far below the ceiling the attacks are clipped (0 to 12 dB). Use it to shave only the snare's crack and leave the bass and the vocal clean.
- Body: how far below the ceiling the rest is clipped. Use it to thicken the body and sustain while the hits keep their full peak.
- Speed: how long an attack lasts for the detector (3 to 80 ms). Short catches only the first click; long takes the whole hit.

The output never goes above the ceiling: Transient and Body only lower it, at the moments they act on.

## Bands

Press On to split the signal into a low and a high band and clip each against its own ceiling first, before the final clipper.

- Crossover: where the low band ends (40 to 500 Hz). The split is a Linkwitz-Riley crossover, so the two bands add back to a flat response.
- Low and High: each band's own ceiling, relative to Ceiling. Lower both by a few dB and each band rarely pushes the other into the final clipper, so a loud bass no longer distorts the vocal and the hats (much less intermodulation). Raise Low to leave the low end to the final stage only; lower High to take the top's peaks first.

## Quality

- Oversample: oversampling while you play (1x to 16x). Above 1x, Shear also uses anti-derivative anti-aliasing (ADAA) in the clipper, so at 4x the harmonics that fold back are already about 80 dB down.
- Offline: oversampling when the host renders (bounce or export): = (same as real time), 8x, 16x or 32x. The latency is the same at every factor, so real time and offline line up exactly.
- Stereo: L/R clips each channel on its own. M/S clips only the centre (the mid), against whatever room the sides leave under the ceiling, so the stereo sides stay clean and the image does not smear.

The line at the bottom shows the oversampling in use and the latency Shear reports to the host.

## Immersive (speaker layouts)

Put it on a track or bus with a speaker layout from 5.0 up to 9.1.6 (5.1, 7.1, 7.1.2, 7.1.4, 7.1.6, 9.1.6 and the rest; in Pro Tools Studio up to 7.1.6, 9.1.6 needs Pro Tools Ultimate). On mono and stereo tracks nothing changes. On a speaker layout:

- Zone Link (in Quality, where Stereo was): the channels are grouped into zones: front, surrounds, tops. At 100% the clipper and Lock work on all the speakers together, so the image never shifts. Lower values let each zone clip more on its own, and 0% treats each zone fully independently. Every channel always stays under the ceiling.
- LFE: off (the default), the LFE channel passes untouched, bit for bit, only delayed by the latency. On, the LFE is clipped too, as its own zone.
- The Clip Map shows a bar for every speaker where the curve was, and the needle's readout shows the clip depth of each zone (F, S, T).

The Stereo (L/R or M/S) choice applies to stereo only.

## Meters

- Clip Depth (the VU): how far the peaks are being brought down right now. The readout says whether the clipping is clean, adds colour, or is audible.
- In and Out: the level going into the clipper (after Drive) and coming out.
- Clip Map: the rolling waveform. What went in is drawn behind, what comes out in front, and every clip is marked in colour exactly where it happened: red where it fell on an attack, blue where it fell on the body. The dashed lines are the ceiling.
- Curve: the transfer curve of the current Shape and Warmth.
- Clip: the current clip depth in dB. On Attacks: how much of the clipping falls on attacks. Clipped: the share of samples being clipped.
- Distortion: how much energy the clipper removes compared with the signal, in three zones. Clean (green): the clipping is very unlikely to be heard. Colour (amber): you hear density and grit more than distortion. Audible (red): the clipping can be heard as distortion. Use it together with Delta and your ears; dense, bright material hides more.

## Tips

- Before a limiter: Drive 2 to 4 dB with a Crisp Shape takes the sharpest peaks so the limiter has less to do and pumps less. Keep the Distortion readout in Clean or low Colour.
- If the bass gets crunchy: Transient / Body On with Transient 3 to 5 dB and Body 0, or Bands On with Low raised.
- For weight on drums: a Round Shape, Body 3 to 6 dB and Mix around 70%.
- Use Level Match and Delta to set Drive honestly: louder is not always better.

## Presets

42 factory presets in seven groups. Each is a starting point; set Drive for the amount of clipping you want.

- Classic Styles: Mastering Clean Clip, Hard Digital Edge, Soft Knee Glue, Tape Round, Valve Push, Germanium Grit, Console Overs, Two-Stage Style, Saturator.
- Master: Before the Limiter -2 dB, Before the Limiter -4 dB, Loud and Clean, Keep the 808 Clean, Shave Only the Snare, Centre Clip M/S, Gentle Peak Shaver, Club Volume.
- Drums: Drum Bus Crunch, Snare Crack, Kick Weight, Room Smash Parallel, Tight Transients, Sustain Thickener.
- Bass: 808 Glue, 808 Distortion, Bass Growl, Sub Control.
- Instruments: Guitar Bite, Synth Edge, Vocal Presence, Piano Peak Catch.
- Genre: Trap Master, EDM Master, Rock Density, Metal Wall, Lo-Fi Crush, Pop Sheen.
- Utility: Safety Ceiling -1 dB, Hear What Is Clipped, Level Matched A/B, Low Latency 1x, Final Render 32x.

## Shortcuts

- Double-click a knob: reset it.
- Shift, Cmd/Ctrl or Option/Alt while dragging: fine adjustment.
- Undo and Redo: up to 100 steps. Reset: back to the transparent start.
