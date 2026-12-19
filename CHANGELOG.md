# Changelog

What changes between GrooveKit's versions, newest first. Sound changes to songs that already
exist are always listed here.

## Unreleased

### New

- **Swirl Phaser**, GrooveKit's complex phaser (a plugin, like Echo Delay and Chamber Reverb):
  classic 2 to 24 stages, notch filters of their own width, two phasers in series or parallel, and
  an endless (barberpole) sweep up or down; centre, depth and spread; feedback from -99% to 99%
  with tone and drive; clean, vintage and lamp character; 21 presets.
- **Reel Flanger**, the complex flanger: classic, through zero (how far past zero settable) and
  endless; the delay in ms or tuned to a note (C0 to C8); glide for hand flanging; feedback with
  low and high cut and drive; clean, tape (bounce) and bucket-brigade character; 2x oversampling
  by default (off and 4x selectable). It delays the sound by 3 ms (plus the oversampling's few
  samples), which the mixer compensates. 20 presets.
- Both share their modulation: an LFO with ten shapes, free or on a note value up to 32 bars and
  locked to the bars with a phase offset (or restarted by a hit), an envelope follower on the
  input or a sidechain, up to 16 steps with glide and swing, linked, offset, inverse or mid/side
  stereo, band limits, a mix from inverted to full and an output gain. Every parameter can be
  automated; a changed stage count or mode crossfades.
- **Plugin sidechains**: a plugin effect can be keyed by another channel or insert, as built-in
  effects can (`sidechain` on the effect, saved with the song, and Sidechain in the effect's
  menu in the mixer): Swirl's and Reel's envelope follows it with "Envelope source" Sidechain,
  so the kick can drive the sweep. Plugins without a sidechain input ignore it.
- The agent's plugin descriptions give each parameter's range and a stepped parameter's choices
  by name, and its instructions say when to use which phaser, flanger or the chorus.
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
