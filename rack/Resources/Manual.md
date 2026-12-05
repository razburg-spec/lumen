# Pro Partner Rack: User Guide

The Pro Partner Rack puts the whole Pro Partner Pack in one plug-in window: Gravity (bus compressor), Shear (clipper) and Vertex (true-peak limiter). Insert one plug-in and you have the full chain, in the order you choose, with every unit one click away.

Each unit inside the rack runs exactly the same code as its standalone plug-in. A setting that sounds right in Gravity on its own sounds identical inside the rack.

---

## The idea in one sentence

Everything stays visible, and only one thing is open at a time.

Every unit sits in the rack as a slim strip showing its main controls and meters. Open one, and it unfolds to its full interface while the others stay folded above and below it, still metering, still adjustable.

---

## Quick start

1. Insert **Pro Partner Rack** on your mix bus or master (stereo or mono).
2. The signal flows from top to bottom. A new rack starts in the usual mastering order: Gravity, then Shear, then Vertex.
3. Click anywhere on a strip's background, or press **Open**, to work in that unit's full interface.
4. Use the small strip controls to tweak while you listen to the whole chain.
5. Press **Collapse** to fold the open unit back. With everything folded, the rack shows the whole chain on one screen.

---

## The strip (collapsed view)

Each strip holds one row of what matters most, plus the meters:

| Unit | Strip controls | Strip meters |
|---|---|---|
| **Gravity** | Mode, Threshold, Ratio, Attack, Release, Mix, Makeup | In and Out LED ladders, GR needle, mode name and live GR readout |
| **Shear** | Drive, Ceiling, Shape, Warmth, Transient, Body, Mix | In and Out LED ladders, clip-depth needle, shape name, live clip depth and how audible it is |
| **Vertex** | Mode, Input, Ceiling, Release, Lookahead, Bass Protect, Width | In and Out LED ladders, GR needle, mode name, short-term and integrated LUFS |

The strip knobs are the real controls, not copies. Turning one in the strip moves the same knob in the full view and is saved with your session.

On the right of every strip:

- **▲ / ▼** move the unit earlier or later in the chain.
- **ON / BYPASS** takes the unit out of the signal. The lamp is lit while the unit is working, and a bypassed strip dims.
- **Open** unfolds the unit's full interface.

## The open unit (full view)

The open unit shows a header bar with its position in the chain and its name, the same **▲ / ▼** and bypass lamp, and **Collapse**. Below it is the unit's complete interface, with presets, undo/redo, reset and the user guide, exactly as in the standalone plug-in.

Opening another unit folds the current one automatically, so the window never grows past one full interface plus the strips.

---

## Signal chain and order

- Processing runs top to bottom. The amber arrows in the left rack ear show the flow, from the input at the top to **OUT** at the bottom.
- A common mastering order is **Gravity → Shear → Vertex**: glue first, shave the peaks, then set the final level and true-peak ceiling. Try Vertex before Gravity when you want the compressor to react to an already-limited signal for a denser, more "pumping" bus sound.

## Bypass and latency

Vertex uses look-ahead and linear-phase oversampling, so it delays the audio slightly (about 10 ms at 48 kHz in its default settings), and Shear's oversampling adds about 2 ms. The rack reports the total latency of the chain to your DAW, so everything stays in sync.

A bypassed unit keeps its latency. Switching a unit in and out never shifts your audio in time, and A/B comparisons stay perfectly aligned.

## Offline rendering

When your DAW bounces offline, the rack tells every unit, so Vertex switches to its higher offline oversampling automatically. The latency stays the same, so a bounce never shifts.

## Sessions

The rack saves everything with your session:

- the order of the units,
- which units are bypassed,
- which unit is open,
- every unit's full settings.

Sessions saved with any version open in every later version. Racks saved before Shear arrived open with their chain untouched and Shear added at the bottom, switched in but transparent until you turn it up; move it up with ▲ to place it before Vertex. Later units will join the same way.

## Automation

Every parameter of every unit is published to your DAW, named after its unit ("Gravity Threshold", "Shear Drive", "Vertex Ceiling" and so on), together with one bypass switch per unit. Write automation as usual: moving a knob in the rack records it, and playback moves the knob. Automation keeps working when you reorder the units.

## Activation

The rack is activated once, with the badge at the top right, through your audiocrafts.razburg.com account. The units inside it share that activation. Your subscription is checked quietly in the background; if it lapses, the rack shows a short message and plays again as soon as the subscription is renewed.

## Resizing

Drag the bottom-right corner to scale the whole window. The rack keeps its proportions as you fold and unfold units.

---

## Tips

- **Mix with the strips, master with the full view.** Most moves during a mix are threshold, ceiling and input, all on the strips. Open a unit when you need the detail: Vertex's loudness screen and target, Shear's Clip Map, Transient / Body and Bands, or Gravity's glue meter and detector.
- **Fold everything for a final check.** With all units folded, you see the whole chain's gain reduction and levels on one screen.
- **Bypass one unit at a time** to hear what each stage contributes. Turn on Level Match in Vertex for a fair comparison at equal loudness.

---

## Speaker layouts

The rack runs on mono, stereo and every speaker layout from 5.0 to 9.1.6 (7.1.4 and so on). Every unit follows the track's layout and shows its Immersive controls (Zone Link, LFE, channel bars). On speaker layouts, the LFE passes untouched through the whole chain unless a unit's LFE button is on.

## Formats

AU, VST3 and AAX on macOS. VST3 and AAX on Windows.

Part of the **Pro Partner Pack** by Raz Burg AudioCrafts.
