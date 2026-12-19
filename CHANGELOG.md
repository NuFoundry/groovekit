# Changelog

What changes between GrooveKit's versions, newest first. Sound changes to songs that already
exist are always listed here.

## Unreleased

### New

- **Delay** (built-in effect `delay`): its time is a note value from 1/64 to 8 bars (straight,
  dotted, triplet, quintuplet and septuplet) or Time in ms when Note is off, read at the tempo
  where the song plays, so it follows tempo changes at once. New: `duck` lowers the repeats while
  the input plays. Five new presets (1/16 triplet, 1/8 triplet bounce, Dub throw, Ducked 1/8 dotted,
  Half-bar wash). The window draws the repeats against the song's beats and shows the note's time
  in ms.
- **Reverb** (built-in effect `reverb`): a `type` (hall, as it always sounded, room, plate or
  chamber), `highCut` on the tail, pre-delay and decay as note values (`preDelayNote`,
  `decayNote`: the tail falls 60 dB within the note), and `duck`. Seven new presets (Room,
  Chamber, Snare plate, Vocal hall, Synced 1/16 pre-delay, Tail of a bar, Ducked plate).
- The agent gives note values and other choices by name in commands (`"note": "1/8."`, `"1/16T"`
  or its counting name `"1/24"`, `"2 bars"`, `"type": "plate"`), and the song's summary gives
  each delay's and reverb's times in ms at the song's tempo.
- The sampler's synced LFOs, Echo and Chamber read the tempo where each block plays as well.
  Echo and Chamber no longer take a song at exactly 20 BPM for 120.
- **Simple Flanger** (built-in effect `flanger`): a short swept delay for jet sweeps, metallic
  (positive feedback) or hollow (negative), with a through-zero switch for the tape flange's deep
  cancel. The sweep runs in Hz or on a note value from 1/64 to 32 bars, locked to the song's bars
  and following its tempo. Eight presets (Jet sweep, Subtle shimmer, Tape flange, Hollow, Metallic,
  Drum bus, Wide stereo, Riser). It delays the sound by 3 ms, which the mixer compensates.
- **Simple Phaser**: the built-in phaser is now GrooveKit's own. Every parameter can be automated,
  the sweep can follow the song's tempo (sync on a note value, locked to the bars), and it gains
  `frequency` (the bottom of the sweep), `stages` (2 to 12), `stereo` (an offset between the
  sides' sweeps) and `lowCut` (lows stay dry); feedback can now be negative. Six new presets next
  to the two it had.
- Both effects have a window showing the notches (or the comb) over frequency moving with the
  sweep, and the sweep against the beat grid.
- Shared modulation pieces for the phasers and flangers to come: an LFO with ten shapes, a sweep
  phase locked to the song's beats, trapezoidal all-pass stages, a cubic-interpolated delay line
  (the engine's built-in effects now use the same one as GrooveKit's plugins), an envelope
  follower with a trigger, a step modulator and an oversampler. Note values gain 16 and 32 bars
  for the sweeps (Echo's and Chamber's choices stay as they were).
- The duck now follows tempo changes in the song (it used to keep the tempo of the song's start).

### Renamed

- Every effect's name now says what it is: Echo is shown as **Echo Delay** and Chamber as
  **Chamber Reverb**, in the app, the presets, the plugin windows and the agent's instructions.
  Only the names changed: songs that use Echo or Chamber load and sound as before, with their
  presets and parameters.

### Changed sound in existing songs

**Delay.** Songs keep their settings: the delay's `sync` became `note` (an index into every note
value), and songs, their automation of it and saved user presets move to the same note when they
load. A few things now sound different, on purpose:

- **Synced delays start on their note.** The delay used to glide into its synced time over the
  first 80 ms of every playback and render (from 250 ms), so the first repeats were pitched and
  late. They now land on the note from the start.
- **Long notes at slow tempos are right.** The delay held at most 4 s, so "1 bar" stopped
  following the tempo below 60 BPM. It now holds 20 s: every note to a bar fits at any tempo,
  two bars from 24 BPM up.
- **Tempo changes** no longer depend on the song being rebuilt: the delay reads the tempo where
  each block plays.

**Reverb.** Every new setting's default leaves the sound as it was (hall, no high cut, times in
ms and s, no ducking).

Songs that use the phaser load into the Simple Phaser with the same `depth`, `rate` and
`feedback`, and the new settings at defaults that match the old phaser (4 stages, the sweep from
100 Hz up as a triangle in octaves, both sides together). They sound close, but not the same:

- **Quieter, level-matched.** The old phaser added its sweep to the sound at full level, so
  switching it on made the sound louder (about 4 to 5 dB on full-range material at its default
  feedback, more at high feedback). The new one keeps the level: switching it on at the defaults
  changes pink noise by under 0.2 dB. At high feedback it is clearly quieter than the old one was.
- **The sweep starts in a different place.** The old sweep went on from wherever the last
  playback left it; the new one starts at the bottom when the song starts, so every playback and
  render is the same.
- **Rate 0** held the old phaser still; the slowest rate is now 0.01 Hz (one sweep every 100 s),
  and songs with rate 0 load with that.
- The two sides were swept together before and still are by default (`stereo` 0).
