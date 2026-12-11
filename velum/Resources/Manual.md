# Velum User Guide

Velum is a smart de-esser. It tames harsh S, Sh and T sounds in a vocal without dulling the voice. Detection is relative: Velum compares each sibilant with the rest of the voice, so it reacts the same way whether the singer is loud or quiet. It opens transparent (Amount at 0 %), so nothing changes until you turn Amount up.

## Modes

- Single: one band you set yourself (Freq, Width, Range). Wide turns the whole voice down on each sibilant, like a classic broadband de-esser, instead of only the band.
- Dual: two bands. Sh is the lower, darker region (sh, ch, j), S the bright, sharp one (s, z, t). Each has its own Freq, Width and Range.
- Sense: Velum learns the singer. On the first playback it listens for 10 to 20 seconds, finds where this voice's sibilance lives and places up to six narrow bands there by itself. Range sets the deepest cut of the strongest band; the other bands scale with it.

## Learn

- Learn starts automatically the first time audio plays in Sense mode. You can press Learn (or Re-learn) at any time; press it again while it listens to cancel.
- Play a part with typical singing, ideally with plenty of S sounds. The screen shows the progress.
- The learned map is saved with the session, so it is there next time you open the project.
- Right-click Learn to copy the learned bands to Dual (the strongest Sh and S regions) or the strongest band to Single, if you want to continue by hand. In Sense mode, Copy to Dual does the same.

## The screen

- Grey: the input spectrum. Rose: the output.
- The rose curve at the top is what Velum takes away right now, with a node for each band (its name, frequency and current cut).
- In Single and Dual, drag a node: left and right sets the frequency, up and down sets the depth (Range), the mouse wheel sets the width.
- The strip at the bottom shows recent sibilance events: each bar is a moment where Velum worked.

## Amount

How hard sibilance is reduced. 0 % does nothing; around 40 to 60 % suits most vocals. Because detection is relative to the voice, you rarely need to change it when the level changes.

## Dynamics

- Speed: how fast each band grabs and lets go. Fast catches every edge; smooth is rounder and more natural.
- Character: soft is a gentle, wide knee; precise is firm and surgical, taking only the excess.
- Follow: lets each band move up to a third of an octave to track where the sibilant actually peaks.
- Lookahead: how far ahead Velum looks so it meets each sibilant on time (0 to 10 ms). Not used in ZERO.
- Mix: blend with the untreated signal.
- Output: output level.

## Listening: Delta and per band Solo / Bypass

- Delta: hear only what Velum removes, in every mode. Useful to check that only sibilance is being taken.
- Solo (S): every band has its own Solo key, in the band row (Single: under Wide, Dual: next to each band, Sense: in each band's box). Solo alone plays only that band's part of the voice, so you can find where the sibilance sits. Solo together with Delta plays only what that band removes. Several bands can be soloed at once.
- Bypass (Off): in Dual and Sense each band can be switched off; it stops cutting while the other bands keep working.
- On the screen: right-click a band's node for Solo / Bypass, or Alt-click it to Solo. A soloed node is filled, a bypassed node turns grey.

## Stereo and Phase

- Mid / Side: the centre and the sides are treated separately (off: both channels linked).
- ZERO: no latency at all, for tracking and live use.
- NATURAL: a short look-ahead; smooth and musical. The default.
- LINEAR: linear-phase bands, the most transparent; adds a few milliseconds of latency, which the host compensates.

## Tips

- Start in Sense with Amount at 40 to 50 % and listen. Turn it up until the S sounds sit right, not until they disappear.
- If the voice starts to lisp, lower Amount or Range, or move Character towards soft.
- For a mix bus or backing vocals, try Mid / Side with a lower Range.

## Keyboard and mouse

- Double-click a knob: reset it.
- Shift-drag: fine adjustment.
- Undo / Redo: up to 100 steps.

Velum is part of the Surgical Partner Pack by Raz Burg AudioCrafts.
