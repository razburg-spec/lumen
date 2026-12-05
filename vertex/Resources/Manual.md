# Vertex User Guide

Vertex is a true-peak mastering limiter with two voices: Glass, clean and transparent, and Ember, with the warmth and glow of a valve limiter. It opens transparent (no drive, ceiling at 0 dBTP), so nothing changes until you turn up Input or the track goes over the ceiling.

## Modes

- Glass: clean and transparent. Vertex makes the master louder and adds nothing of its own. Use it when the mix already sounds the way it should.
- Ember: a valve limiter's character. Warm, mostly even harmonics, a softer knee that starts to hold the peaks a little before the ceiling, and a slightly slower, more relaxed release. Warmth sets how much colour it adds.

## Limiter

- Input: how hard you drive the limiter, which is how loud the master gets.
- Ceiling: the highest level the output may reach. With True Peak on, it is measured in dBTP.
- True Peak: the ceiling also holds between the samples (inter-sample peaks), measured exactly as ITU-R BS.1770 specifies. Keep it on for anything that will be streamed, encoded to lossy formats or played on consumer converters.
- Release: how quickly the limiter lets go. Short is louder and denser, long is smoother and more open.
- Auto: program-dependent release. Quick after single peaks, slower under dense passages, so it stays loud without pumping.
- Lookahead: how far ahead the limiter looks (0 to 5 ms), so it can turn each peak down smoothly instead of clipping it. Around 1 to 2 ms suits most material. Longer is softer on transients; very short keeps more snap.
- Soft: the shape of the gain curve around each peak. On, it is an S-shaped curve (the smoothest, least audible); off, a straight ramp (a little snappier).
- Assist: the starting-point assistant. Press it and play the loudest part of the song. After 12 seconds of music Vertex proposes Input, Ceiling, Release, Lookahead and Bass Protect to reach the loudness target shown on the screen. It is one undo step; press Assist again to cancel while it listens.

## Bass Protect

A full-band limiter turns everything down when the kick hits, so the whole mix ducks in time with the kick. Bass Protect watches the low end for hits: when a kick pushes into the ceiling, the low band takes up to 8 dB of that reduction on its own and recovers within about 60 ms, so the mids and highs stay put. Sustained bass (an 808, a bass line) is limited together with the rest of the mix, so the low end is never thinned out.

- Protect: how much of a kick's reduction the low end takes on itself (0% = off).
- Freq: where the low end is split off (60 to 250 Hz). In Linear Phase mode the split is linear-phase, so the low end stays in perfect time with the rest.

The readout on the gain reduction meter shows how much the low band is being held back on each hit.

## Stereo

- Width: 100% leaves the stereo image unchanged. Below 100% the image narrows, down to mono at 0%. Above 100%, only what is above about 250 Hz is widened (or above the Mono Bass frequency, if that is higher), so the low end never gets boomy or out of phase. The widening stops before the sides would outweigh the centre, so the master stays mono-compatible, and the overall level is kept constant, so wider never just means louder. The limiter comes after it and catches any extra peaks.
- Mono Bass: folds the stereo low end to mono below this frequency. A steep filter on the side signal only, so the centre keeps all its weight. Keeps the sub solid on club systems, phones and vinyl.

## Immersive (speaker layouts)

Put it on a track or bus with a speaker layout from 5.0 up to 9.1.6 (5.1, 7.1, 7.1.2, 7.1.4, 7.1.6, 9.1.6 and the rest; in Pro Tools Studio up to 7.1.6, 9.1.6 needs Pro Tools Ultimate). On mono and stereo tracks nothing changes. On a speaker layout the Stereo section becomes the Immersive section:

- Zone Link: the channels are grouped into zones: front (L C R and wides), surrounds, and tops. At 100% one gain reduction drives every speaker, so the image never moves when a hit in one zone is limited. Lower values let each zone limit more on its own (louder, but a loud zone no longer pulls the others down), and 0% limits each zone completely independently. Every channel always stays under the ceiling.
- LFE: off (the default), the LFE channel passes untouched, bit for bit, only delayed by the latency so it stays in time. On, the LFE is limited to the ceiling as its own zone.
- Channel bars: the output of every speaker, grouped by zone. The gain reduction readout shows each zone (F, S, T and LFE when it is processed).
- Loudness follows the multichannel standard (ITU-R BS.1770: surrounds weighted +1.5 dB, the LFE left out). The "Immersive -18" target sets -18 LUFS integrated and -1 dBTP, the usual delivery numbers for immersive music.

Width and Mono Bass apply to stereo only and are hidden on speaker layouts.

## Quality

- Oversample: oversampling while you play (1x to 16x). Higher catches more inter-sample peaks before the final true-peak stage and keeps Ember cleaner, at more CPU.
- Offline: oversampling when the host renders (bounce or export): = (same as real time), 8x, 16x or 32x. Switching between real time and offline never shifts the audio: the latency is the same at every factor.
- Dither: TPDF dither with light noise shaping for the final word length (24, 20 or 16 bit). Use it only on the very last plug-in before exporting at that bit depth.
- Linear Phase: the oversampling and Bass Protect filters keep every frequency in time, the most transparent setting for mastering. Turn it off for minimum phase and much lower latency (tracking, live use).
- Delta: listen only to what the limiter takes away. If you hear the music itself (not just the clicks of the peaks), you are limiting too hard.
- Level Match: takes the Input gain back out of the output, so you can judge the limiting itself and not just "louder".

The line at the bottom shows the oversampling in use and the latency Vertex reports to the host.

## Meters

- Gain Reduction (the VU): how much the limiter is reducing the level right now.
- In and Out: the level going into the limiter (after Input) and coming out.
- Loudness screen: the rolling waveform (input behind, output in front) with the gain reduction hanging from the top, and the loudness readouts per ITU-R BS.1770 / EBU R128: momentary (400 ms), short term (3 s), integrated (the whole song so far, gated), loudness range (LRA) and the highest true peak. Integrated turns green within 1 LU of the target.
- Target: click it to choose a loudness target (streaming, music services, podcast, loud master, club, broadcast). It sets the comparison on the screen and the goal for the assistant.
- Correlation: the bar at the bottom right. Towards +1 is mono-compatible; left of the centre (red) means parts of the mix cancel in mono.
- Click anywhere else on the screen to restart the loudness measurement.

## Tips

- Streaming master: Glass, Ceiling -1.0 dBTP, True Peak on, Input until the integrated loudness sits near -14 LUFS, Auto release.
- If the kick pumps the mix: Bass Protect 30 to 60%, Freq around the kick's fundamental.
- If it sounds harsh when pushed: try Ember with a little Warmth, a longer Lookahead, or back off Input.
- Use Delta and Level Match to set Input honestly: louder is not always better.

## Presets

47 factory presets in five groups. Each is a starting point; set Input for the loudness you want.

- Classic Styles: the familiar characters of well-known mastering limiters: Transparent, Allround, Punchy, Dynamic, Aggressive, Modern Loud, Safe, Bus Limiter, Brickwall Classic, Smart Release Maximizer, Clipper-Style Edge, Valve Limiter, Optical Leveler, Broadcast Leveler, Vintage Console Limiter.
- Streaming: Streaming -14 Clean, Streaming -14 Warm, Open -16, Dense -11, Podcast -16.
- Genre: Pop Polish, EDM Club Loud, Hip-Hop Heavy Low End, Trap 808 Safe, Rock Wall, Metal Density, Techno Drive, House Bounce, R&B Smooth, Acoustic Natural, Jazz Open, Orchestral & Film, Lo-Fi Warm.
- Ember: Valve Glow, Gentle Valve Touch, Hot Valve Drive, Analog Warmth Master.
- Utility: Transparent Peak Catcher, Safety -1 dBTP, Final Export 16 bit, Final Export 24 bit, Broadcast EBU R128, Broadcast US, Vinyl Pre-Master, Wide & Safe, Low Latency Tracking, Drum Bus Smash.

## Shortcuts

- Double-click a knob: reset it.
- Shift, Cmd/Ctrl or Option/Alt while dragging: fine adjustment.
- Undo and Redo: up to 100 steps. Reset: back to no processing.
