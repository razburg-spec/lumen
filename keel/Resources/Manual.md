# Keel user guide

Keel sorts out the kick and the bass together. Put one Keel on the kick and one on the bass. The two find each other, and every knob that shapes their relationship works from either track: turn Carve on the bass and it turns on the kick too.

## Getting started

1. Insert Keel on the kick track and on the bass track. Put it early in the chain, before any plug-in that adds latency.
2. On each one, set **THIS TRACK** to KICK or BASS. On a track whose name says "Kick" or "Bass" (or "808"), Keel picks the role by itself.
3. Leave **PAIR** on A. Use B, C or D for another kick and bass in the same session (for example a second song section or a sub layer).
4. Press play. The status at the top right turns amber and reads LINKED.

Several tracks can share a role in one pair: Kick In and Kick Out on KICK, Bass DI and Bass Amp on BASS. Keel treats them as one kick and one bass.

## The screen

- **Amber, above the line:** the kick's spectrum, 20 to 400 Hz.
- **Blue, below the line:** the bass's spectrum.
- **Glow between them:** where the two overlap. That is where they fight.
- **Amber bars under the line:** the room the bass makes under the kick right now, band by band.
- **ROOM MADE strip:** the last three seconds of it. Each kick should make a short dip that comes back before the next one.
- **Dashed line:** the crossover, with who owns the sub. The shaded half steps back.

## Balance and levels

- **Balance:** kick against bass. Turning it toward BASS raises the bass and lowers the kick by the same amount (up to 3 dB each), so the total stays the same. This is usually the first thing to set.
- **Kick Level / Bass Level:** a plain trim for each, from either track.

## Sub

- **Sub Owner:** who holds the lowest octave. KICK: the bass steps back below the crossover. BASS: the kick steps back. SHARED: nobody does.
- **Crossover:** where the sub ends (40 to 200 Hz).
- **Sub Depth:** how far the other one steps back.
- **Bass Mono:** the bass is mono below this frequency. Off at the left end.
- **Bass Ø:** flips the bass polarity. Try it when SUB PHASE reads "cancels".

## Relationship

- **Carve:** how much room the bass makes under each kick. Keel watches the kick a few milliseconds ahead, and only moves the bass in the bands where the two really meet, while the kick sounds. A bass note clear of the kick is barely touched. Up to 12 dB.
- **Punch:** how short that room is. Smooth follows the kick's body; tight opens only for its attack and gives the kick's attack a small lift.
- **Delta:** listen only to what Keel takes away on this track.

## Read-out

- **SUM PEAK:** the peak of kick and bass together.
- **KICK / BASS:** their level difference.
- **SUB PHASE:** below 120 Hz, do they add up or cancel? "Cancels" means you lose low end when both play. Try Bass Ø, or move the bass a little in time.

## Good to know

- Keel reports the same small latency on both tracks (one audio buffer plus 3 ms). Your DAW compensates it, so everything stays aligned. This is what lets the bass react exactly on the kick, whatever order the DAW processes the tracks in.
- The link works while the transport plays (and in offline bounce). Stopped, Keel still applies levels, sub and mono.
- Keel links instances inside one DAW session. Both must run at the same sample rate.
- Automate the shared knobs on one of the two tracks; the other follows.
- Presets and Reset never change THIS TRACK or PAIR. Loading a preset on either track sets the whole pair.
