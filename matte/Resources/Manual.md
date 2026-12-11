# Matte User Guide

Matte is a smart resonance softener. It listens to the track all the time, finds the frequencies that stick out and sound harsh or painful, and turns down only those, only while they ring. The rest of the sound is left alone. It is part of the Surgical Partner Pack.

Put it on a lead vocal, press Learn, play 20 seconds of singing, and adjust Depth to taste. That is all most tracks need.

## How it works

Matte compares the spectrum with a smoothed outline of itself. Anything that rises above that outline is a resonance. The reduction has two layers:

- Moving: whatever sticks out right now, followed in real time. This catches harshness that comes and goes, such as a loud high note or a bright vowel.
- Fixed: resonances that keep coming back, found by Learn. They come from the singer, the microphone or the room. Matte treats them steadily, so they never pump.

## Learn

- Learn: press it and play the track. Matte listens for the time you chose (10 s, 20 s or Whole Song), counting only the moments when there is sound, and maps the resonances it heard. Press it again to stop early.
- Relearn: run Learn again, for example on the chorus. Locked resonances are kept.
- The resonances appear on the screen as nodes. Drag a node sideways to change its frequency, or up and down to change how much it is cut. The mouse wheel over a node changes its width. This works the same in Live, Natural and Linear.
- Right-click a node to bypass it, type an exact frequency, pick a width, lock it, reset it or delete it. Alt-click bypasses a node (or switches it back on); a bypassed node turns grey with OFF.
- Add your own: double-click an empty spot on the screen (or right-click > Add a resonance here) to place a cut by hand, up to 8 nodes in all. Nodes you place are locked, so Relearn keeps them.
- Right-click the empty screen to switch all nodes back on or clear the whole map.
- The map is saved with your session.

## Main controls

- Depth: how hard Matte works and the most it may cut (up to 12 dB). Start around 6 dB.
- Focus: Surgical (low) cuts narrow, precise notches. Broad (high) softens wider areas more gently.
- Speed: Fast reacts to every syllable. Smooth moves slowly and is more transparent on mixes and masters.
- Balance: how much weight the Moving and Fixed layers get. In the middle both work fully.
- Range: the two handles on the screen set the frequency range Matte works in. Outside it nothing is touched.
- Mix: blend the softened signal with the original.
- Output: final level.
- Auto Gain: makes up the level the softening took, so you compare at the same loudness.

## Modes

- Live: zero latency, for tracking and live use. A bank of dynamic filters follows the deepest cuts.
- Natural: the default. Minimum phase, a few milliseconds of latency, the most natural sound.
- Linear: linear phase, no phase shift at all. Adds about 30 ms of latency, which your DAW compensates. Best on masters, buses and layered vocals.

## Stereo and sidechain

- Link: both sides are analysed and treated together, so the stereo image never shifts.
- Mid-Side: the centre and the sides are treated apart. Good on masters and wide backing vocals.
- Split: left and right are treated apart.
- Sidechain: Matte listens to the external sidechain input instead of the track. Use it to soften what clashes with another track.

## Protect

- Tone Protect: spares the voice's fundamental and its first harmonics, so the body of the voice stays.
- Transient Protect: eases off on attacks, so consonants, picks and hits keep their punch.
- Brightness Keep: gives back a little of the overall top end, so the sound stays open and airy instead of dull.

## The screen

The filled curve is the spectrum before Matte, the bright line is the spectrum after it. The glowing line at the top shows the reduction in real time. The strip at the bottom shows where Matte is working right now. A bar turns amber when it cuts more than 9 dB, a sign you may be overdoing it.

Delta lets you hear only what Matte removes. It should sound like harshness and nothing else.

## Tips

- Vocals: Learn on the loudest part of the song, Depth 4 to 8 dB, Focus around 35.
- Buses: Focus higher, Speed smoother, Depth 3 to 5 dB.
- Master: Linear, Mid-Side, Depth 2 to 3 dB, Range from about 1.5 kHz. Less is more.
- If the sound gets dull, lower Depth, raise Focus, or turn on Brightness Keep.
