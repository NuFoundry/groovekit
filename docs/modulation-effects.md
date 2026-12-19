# Modulation effects: phaser and flanger

Research and plan for GrooveKit's phasers and flangers, December 2026: what GrooveKit has today,
what classic hardware and professional plugins offer, how they work inside, and the four effects
to build (Simple Phaser, Simple Flanger, Complex Phaser, Complex Flanger), every sweep synced to
the song's tempo and locked to its bars. Approached like the delays and reverbs
(`docs/time-based-effects.md`, epic #52), and built on the same shared pieces.

This is internal research, so it names other products where it compares features. Those names
stay here: the README, the UI, the agent's instructions, code comments, preset names and the
website never name other music software or hardware products (see `AGENTS.md`).

## Status (19 December 2026)

Phase 1 is built: the shared modulation pieces (#65), the Simple Phaser (#67) and the Simple
Flanger (#68), with Paul's decisions of 19 December 2026 (names: Swirl Phaser for the complex
phaser, Reel Flanger for the complex flanger; the built-in phaser may sound slightly different in
old songs, see `CHANGELOG.md`; Swirl and Reel get a sidechain input, which needs plugin sidechain
routing).

Phase 2 is built too: Swirl Phaser (#69, `plugins/swirl`), Reel Flanger (#70, `plugins/reel`),
plugin sidechain routing (a plugin effect's `sidechain`, routed to the plugin's sidechain bus by
`EditCompiler::connectSidechains`) and most of the agent control (#66). Their shared modulation
(LFO, envelope, steps, stereo modes, parameters) is `plugins/common/SweepModulation.h`, the
processor around it (play head, sidechain bus, oversampling, control ticks every 16 samples)
`plugins/common/SweepProcessor.h`. Tests: `engine/tests/SweepEffectTests.cpp` (the DSP) and
`SweepPluginTests.cpp` (sidechain routing, renders, latency). Measured CPU (48 kHz, stereo,
Apple silicon, the DSP test): Swirl at 24 stages with every modulation on about 0.8% of a core,
Reel at 2x about 0.25% plus the oversampling. Where the build differs from the proposal: Swirl's
dual mode puts the second phaser half an octave above the first with its own depth; the endless
modes take their saw from the LFO's phase (its rate or note), the envelope and steps shift the
whole sweep; Reel's dry is held back 3 ms in every mode (so automating the mode never changes the
latency), its feedback loop is as long as the wet's delay against the dry, and it reads its
delay line with 6-point (Lagrange) interpolation. A 15 kHz sine through a deep 10 Hz sweep (0.5 to
4 ms) at 2x leaves about -62 dBFS below 8 kHz, short of the -70 dBFS proposed (the cubic read left
-43; 4x reaches about -68). Not built yet (#66): reading the live sweep position and cycle back
through the agent's tools (the instructions give the cycle from the tempo instead).
Section 1 below describes the state before phase 1.

Where the pieces are: everything in `plugins/common/Dsp.h` (`gkp::dsp`), which the engine's
built-in effects and GrooveKit's plugins share. `lfoShape()` and `lfoShapeNames()` (ten shapes;
the stateful `Lfo` uses them), `LockedPhase` and `lockedPhase()` (the sweep locked to the song's
beats, free while stopped, gliding 15 ms on a start or seek), `SongPosition`, `noteBeats()` and
the note values with 16 and 32 bars appended, `AllpassStage` and `AllpassStage2` (trapezoidal),
`AllpassCascade`, `DelayLine::readCubic()` (the engine's `effects::DelayLine` is now this line),
`EnvelopeFollower` and `LevelTrigger`, `StepSequence`, and `Oversampler` in
`plugins/common/Oversampler.h`. The built-in effects get the song's beats and tempo each block
from `EffectPlugin::blockTiming()` (the Edit's tempo sequence, so tempo changes are followed);
the duck uses it too. The effects are in `engine/src/effects/Sweeps.cpp`, their tests in
`engine/tests/ModulationTests.cpp`.

Where the build differs from the proposal below, and why:

- **Note values for Echo and Chamber stay at 30** (to 8 bars). Their "Note" choices are saved as a
  share of the choice's range, so appending 16 and 32 bars to them would move every saved note.
  The list itself has all 32; `noteNames (timeNoteCount)` gives the delays and reverbs their 30.
- **Hat ripple's low cut is 1 kHz**, not 2 kHz: the low cut's range is 20 Hz to 1 kHz.
- **The cubic delay line is -0.53 dB at 10 kHz** half-way between samples at 48 kHz, not within
  0.5 dB: that is what any 4-point cubic gives there (its weights at half a sample are fixed). The
  test checks 0.55 dB; linear loses about 2 dB.
- **The flanger always delays the sound by 3 ms** (the through-zero headroom), not only with
  through-zero on, so switching through-zero (or automating it) never changes the latency. In
  through-zero the wet starts up to 3 ms ahead of the dry (at most `delayMs`) and sweeps through
  zero to the same top as without it.
- **Level matching** leans from the average gain towards the loudest point as feedback grows
  (`PhaserCore::levelMatch`), so pink noise changes by under 0.2 dB at the defaults (phaser
  +0.13 dB, flanger +0.31 dB) and full feedback stays under full scale with full-scale noise
  (phaser about -13 dBFS, flanger about -7 dBFS peak). At high feedback both are quieter than
  the dry sound.
- **Measured CPU** (48 kHz, stereo, Apple silicon, best of three): Simple Phaser about 0.17% of
  one core, Simple Flanger about 0.4%; the test checks 0.5%.

## 1. What we have today

GrooveKit has one phaser and no flanger; the chorus can be pushed towards a flanger.

| | Where | What it is |
|---|---|---|
| Built-in **phaser** | `engine/src/effects/BuiltinEffects.cpp` (spec), the host library's `PhaserPlugin` (DSP), presets in `engine/src/session/Presets.cpp` | Three parameters: `depth` (0-10, the sweep's width in octaves above about 100 Hz), `rate` (0-10 Hz), `feedback` (0-0.99). Its description says "Parameters are not automatable": they are stored as state properties, not automatable parameters. Two presets (Slow sweep, Fast). No picture in the effect panel (`ui/src/features/mixer/EffectWindow.tsx` has no phaser editor). |
| Built-in **chorus** | `engine/src/effects/Effects.cpp` (`ChorusPlugin`) | Three voices per side read from a 50 ms delay line with linear interpolation: `rate` (0.05-5 Hz), `depthMs` (0.5-10), `delayMs` (5-30), `feedback` (0-80%), `width`. A preset called "Flanger" (5 ms, 3 ms depth, 60% feedback). |
| Shared plugin DSP | `plugins/common/Dsp.h` (GrooveKit's own plugins) | `Lfo` (sine, triangle, saw, square, sample and hold, drifting random), `DelayLine` (linear interpolation), `Allpass` (a Schroeder diffuser, not a phaser stage), `Follower` (level follower), `Smoothed`, a division list. The engine's built-in effects have their own `DelayLine` and `OnePole` (`engine/src/effects/Effects.h`): two copies today. Open PR #63 adds `noteValues()` (the full division list), `flush()` (denormal guard), a biquad bell and a pitch shifter to `Dsp.h`. |
| Tempo-locked modulation elsewhere | `DuckPlugin` (`engine/src/effects/Shapers.cpp`), the sampler's LFOs (`engine/src/sampler/Modulation.h`), Echo's wow | The duck computes its phase from the song position as seconds times one stored tempo; the sampler's synced LFOs store the tempo at `initialise` (#55 already lists them); Echo's wow runs free. |

### What the built-in phaser does, read from the code

Read from the host library's source at the pinned submodule commit (not measured):

1. **Four first-order all-pass stages per channel**, the output added to the input, so two
   notches; feedback from the last stage back to the input, positive only.
2. **The sweep is the same on both channels** (both start each block from the same stored sweep
   value), so the movement is mono; there is no stereo spread.
3. **The sweep is an exponential ramp up and down** (a triangle in octaves) between about 100 Hz
   and 100 Hz × 2^depth. No other shape, no manual position, no tempo sync, no lock to the bars:
   a render starts the sweep wherever the last one stopped.
4. **Not level-matched:** input plus all-pass output is up to about 6 dB louder at the peaks,
   more with feedback. Switching it on jumps in level.
5. **Not automatable and not smoothed:** the three values are state properties; changing `rate`
   or `depth` jumps.
6. **Rate 0 or depth 0 freezes the sweep**, there is no low cut (the notches hollow out the bass
   when they sweep low), and the effect's own mix is fixed (the slot's mix blends it).

### What the chorus can't do as a flanger

Its shortest delay is 5 ms (a flanger sweeps from well under 1 ms), it averages three voices
(which smears the comb into chorus), feedback is positive only and taken from the averaged
voices, there is no through-zero, no sync, and linear interpolation dulls the highs by up to
about 2 dB at 10 kHz and makes that loss flutter with the sweep.

### Can they become the Simple versions?

- **Built-in phaser → Simple Phaser:** yes. Replace the DSP with GrooveKit's own (a
  `groovekitPhaser` type behind the same kind id `phaser`), keep the parameter ids `depth`,
  `rate` and `feedback` with their meaning and units, make every parameter automatable, and only
  *add* parameters, with defaults that reproduce today's sound (4 stages, sweep from about
  100 Hz, the triangle in octaves, no stereo offset). Songs that use the phaser load into the new
  one; a test compares the two. Shown as "Simple Phaser".
- **Simple Flanger:** new built-in kind `flanger` (schema enum, spec, presets, editor). The
  chorus keeps its "Flanger" preset so songs don't change, but the agent's instructions point to
  the real flanger.
- **Complex Phaser and Complex Flanger:** new GrooveKit plugins (VST3, `plugins/<name>`), like
  Echo and Chamber: their own editor with a picture and an X/Y pad, factory presets by category,
  shipped in the app bundle.

## 2. What classic hardware and professional plugins offer

Products looked at, from vendor pages, manuals, reviews and the DSP literature (December 2026;
not tested by hand). Facts about old hardware are as their makers and reviewers describe them.

### Classic hardware

- **Tape flanging (1960s):** two tape machines playing the same music, one slowed by a finger on
  the reel's flange. When the slowed copy passes the other, the delay goes *through zero*: the
  comb's notches race up to infinity and the sound is "sucked away" for a moment. The model for
  every through-zero flanger and the origin of the word.
- **Eventide Instant Phaser (early 1970s) and Instant Flanger FL-201 (1975):** the first studio
  phaser and flanger in a box, swept by oscillator, by hand, by envelope (the input's level) or
  remotely. Their plugin re-issues add stereo images named Shallow, Deep and Wide, Age (the
  phaser's component drift), Bounce (the flanger's tape-like wobble), a low cut, and a sidechain
  for the envelope.
- **MXR Phase 90 (1974):** four stages, one speed knob, nothing else; the most copied phaser. The
  early version had no feedback (smooth), the later one a feedback resistor (more pronounced);
  people still argue over which is better. Phase 45: two stages, milder.
- **Electro-Harmonix Small Stone (mid 1970s):** four stages with a Color switch that adds
  feedback for a vocal, resonant sweep.
- **Mu-Tron Bi-Phase (mid 1970s):** two six-stage phasers with two sweep generators, run in
  series (12 stages) or parallel and in stereo, with feedback; often called the first phaser with
  a feedback control.
- **Uni-Vibe (late 1960s):** four stages with *unequal* capacitors, swept by a lamp through
  photocells. The unequal stages space the notches irregularly and the lamp's lag makes the sweep
  lopsided: the throbbing "vibe" that no evenly spaced phaser has.
- **Moog 12-stage phaser, Boss PH-3, Strymon Mobius:** stage counts as a choice (Mobius: 2, 4, 6,
  8, 12, 16), a stepped (sample and hold) mode, and endless rising or falling sweeps (Mobius
  "barber pole"; Strymon notes the effect is traditionally done with frequency shifters).
- **A/DA Flanger (late 1970s):** a bucket-brigade (BBD) flanger with an unusually wide sweep
  (quoted as 40:1 against the usual 20:1) and strong feedback; the reference for big, metallic
  "jet" sweeps.
- **Electro-Harmonix Electric Mistress (1976):** flanger and chorus with a "filter matrix" that
  stops the sweep and leaves a frozen, tunable comb; MXR's and Boss's BBD flangers (manual, depth,
  rate, resonance) set the standard pedal controls.
- **Strymon Mobius flanger:** classic pedal colours plus Zero+ and Zero- (through-zero with
  positive or negative feedback), Manual setting how far past zero it goes.

### Plugins

- **Soundtoys PhaseMistress:** 69 styles that change the phaser's structure, 2 to 24 stages,
  resonance and colour; modes LFO (many shapes, drawable), Rhythm (tempo-locked patterns), Step,
  Random, Envelope (follows or triggers on the input) and Manual; smoothing.
- **Eventide Instant Phaser Mk II and Instant Flanger Mk II:** the 1970s units with their four
  control methods (manual, oscillator, envelope with sidechain, remote), Shallow/Deep/Wide stereo,
  Age, Bounce, low cut.
- **Arturia Phaser BI-TRON:** the dual phaser with two sweep generators (three waveforms each),
  each phasor with its own depth, series or parallel, mono or stereo, stages doubled to 12 and a
  12 dB/oct high-pass on the input.
- **Arturia Flanger BL-20:** a BBD-style flanger with a through-zero switch, LFO, envelope
  follower and manual combined, stereo offset and reverse sweep, a high-pass on the input.
- **Ableton Live's Phaser-Flanger:** phaser, flanger and doubler modes in one device; the phaser
  with up to 42 notches, their spacing (spread) and centre (70 Hz to 18.5 kHz, per the matching
  reference in Ableton's DSP package); synced LFO and an envelope follower on the sweep.
- **ValhallaSpaceModulator (free):** 11 flanger-based modes including through-zero, barberpole
  (endless) up and down, ensemble and doubling.
- **Kilohearts Phaser and Flanger:** the plain, lean pattern: cutoff, rate, depth, order (number
  of stages), spread (left/right phase offset), mix; delay, rate, depth, feedback, mix.

### What users expect and love

- **The classic four-stage swirl and the twelve-stage deep sweep**, with feedback for the vocal,
  resonant sound, and a stage count to choose.
- **A sweep locked to the song** (1 bar, 2 bars, 1/4 for pulses) that lands the same on every
  playback and render, and a manual position to automate for build-ups.
- **Through-zero flanging** for the real tape "jet" and the sucked-out moment at zero, and
  **negative feedback** for the hollow, "boxy" flange.
- **Barberpole (endless) sweeps** for risers and tension that never resolve.
- **Envelope control:** sweeps that open with the playing (funk guitar, drums), or are triggered
  by hits.
- **Stereo movement:** left and right sweeping apart (a phase offset), wide but still fine in mono.
- **Character:** the analogue unevenness (unequal stages, photocell lag, BBD darkness) as an
  option, clean digital as another.
- **Freeze:** stop the sweep and use the frozen notches or comb as a filter, tuned to a note.

### Common complaints

From reviews and forum threads in general (not counted):

- **Level jumps** when switched on or when feedback changes (one forum report of a 6 dB+ drop on
  a well-known pedal's flanger modes); the effect should sit at the same loudness.
- **Thin, hollow bass:** notches sweeping through the low end. Wanted: a low cut that keeps the
  lows dry ("bass safe").
- **Zipper noise and stepping** on slow sweeps or automation (coefficients updated per block,
  linear interpolation), and **metallic aliasing** at high feedback and short delays.
- **The sweep wanders against the beat:** it starts wherever it is, so the drop sounds different
  on every playback; tempo sync without a phase lock to the bars doesn't fix that.
- **Stereo that collapses in mono:** wide settings that cancel when summed.
- **Clicks at the zero point** of cheap through-zero designs, and latency that isn't reported.
- **Too many controls with no picture of what they do,** and presets that are all extreme.

### Feature matrix: phaser

✓ = in that GrooveKit effect today, + = planned there. "Seen in" names products whose
documentation lists the feature.

| Feature | Seen in | Built-in phaser | Simple Phaser | Complex Phaser |
|---|---|---|---|---|
| Stage count (notches) | Mobius, PhaseMistress (2-24), BI-TRON (12), Live (up to 42 notches) | 4 fixed | + 2, 4, 6, 8, 12 | + 2 to 24 stages, or 1 to 12 notches |
| Feedback (resonance) | all since the Bi-Phase | ✓ positive | + positive and negative | + positive and negative, tone in the loop |
| Sweep range and manual position | all | depth only | + low frequency and depth | + centre, depth, exact range |
| Notch spacing / spread, uneven stages | Live, Uni-Vibe | | | + spread, uneven (vintage) stages |
| Notch width (second-order stages) | Live | | | + |
| LFO shapes beyond one | PhaseMistress, BI-TRON, Mobius | triangle | sine, triangle | + sine, triangle, exp, saw up/down, square, S&H, smooth random, lamp, steps |
| Rate synced to the tempo | PhaseMistress, Live | | + | + divisions to 32 bars |
| Sweep locked to the bars (same every render) | PhaseMistress (Rhythm) | | + | + with a phase offset |
| Stereo phase offset | Kilohearts, Mobius, Instant Phaser (Wide) | | + | + and mid/side, inverse sweep |
| Envelope follower on the sweep | Instant Phaser, PhaseMistress, Live | | | + with sidechain |
| Envelope trigger (restart sweep on hits) | PhaseMistress, Instant Phaser | | | + |
| Step / rhythm modulation | PhaseMistress, Mobius, PH-3 | | | + up to 16 steps |
| Barberpole (endless) sweep | Mobius, Zelzah | | | + up and down |
| Dual phasers, series or parallel | BI-TRON | | | + |
| Analogue character (OTA, photocell, age) | Instant Phaser (Age), BI-TRON, PhaseMistress | | | + |
| Low cut / bass kept dry | BI-TRON (input HPF), Instant Phaser | | + | + low and high band limits |
| Mix with inverted wet | Live, Kilohearts | slot mix | slot mix | + -100% to 100%, and the slot mix |
| Freeze the sweep | Electric Mistress (flanger) | rate 0 | | + |
| Level matched | (complaint) | | + | + and output gain |
| Every parameter automatable | all plugins | | + | + |

### Feature matrix: flanger

| Feature | Seen in | Built-in chorus ("Flanger" preset) | Simple Flanger | Complex Flanger |
|---|---|---|---|---|
| Short delay (under 1 ms to about 15 ms) | all | 5 ms and up | + 0.1-10 ms | + 0.05-20 ms, or tuned to a note |
| Feedback, positive and negative | all; Mobius Zero+/- | positive, 80% | + -95% to 95% | + -99% to 99%, tone and drive in the loop |
| Through-zero | tape, Mobius, BL-20, ValhallaSpaceModulator | | + on/off | + with how far past zero |
| Barberpole (endless) | ValhallaSpaceModulator | | | + up and down |
| Tape and BBD character | BL-20, Instant Flanger (Bounce) | | | + clean, tape, BBD |
| Rate synced, locked to the bars | Live | | + | + divisions to 32 bars, phase offset |
| LFO shapes | most | sine | triangle (in octaves) | + the full set, steps |
| Manual (hand) flanging | Instant Flanger, BL-20 | | + via delay | + manual position, glide |
| Envelope follower / trigger, sidechain | Instant Flanger, BL-20, Live | | | + |
| Stereo offset, reverse sweep | BL-20, Instant Flanger (Wide) | ✓ | + | + and mid/side |
| Freeze (frozen comb) | Electric Mistress | | | + tuned to a note |
| Low cut / bass kept dry | BL-20 (input HPF) | | + | + |
| Mix with inverted wet | Live | | slot mix | + -100% to 100% |
| Oversampling against aliasing | high-end plugins | | | + 2× (4× option) |
| Latency reported (through-zero) | needed | | + | + |
| Every parameter automatable | all plugins | ✓ | + | + |

## 3. How they work (DSP)

### Phaser: a cascade of all-pass stages

- **Stage:** a first-order all-pass passes every frequency at the same level but shifts its phase
  from 0° (lows) to -180° (Nyquist), -90° at its corner frequency. Discretised with the
  trapezoidal (topology-preserving, TPT) one-pole, it stays clean when the corner moves every
  sample; the direct-form version and per-block coefficient jumps are where zipper noise and
  stepping come from.
- **Notches:** adding the cascade's output to the input cancels wherever the total shift is an
  odd multiple of 180°. N first-order stages at one corner give N/2 notches (4 stages: 2 notches,
  12 stages: 6). The notches are *not* evenly spaced (that is the phaser's sound, unlike the
  flanger's harmonic comb).
- **Spacing and width:** spreading the stages' corners (the Uni-Vibe's unequal capacitors)
  changes the spacing; second-order all-pass stages give one notch each with its own width, so
  notch count, spread and width can be set directly (the many-notch style).
- **Feedback:** the last stage's output fed back to the input sharpens peaks between the notches
  (resonance); negative feedback moves the peaks. Kept below 1, with a soft clip in the loop for
  the complex version so high feedback can't run away. A one-sample delay in the loop is the norm
  and fine at 48 kHz; the TPT form can also solve the loop without it.
- **Mix:** the classic sound is 50/50 dry and wet (deepest notches); inverting the wet turns the
  notches into peaks. Output scaled so the level doesn't jump.
- **Sweep:** in octaves (exponential in frequency), so it sounds even; the lamp-and-photocell
  shape lags on the way down.
- **Coefficients:** one corner per sample per channel when stages share it (one `tan` or a fast
  approximation); with spread, the ratios are fixed so it stays cheap. Updating every 8-16
  samples with linear interpolation of the TPT gain is fine; per-block updates are not.
- **Barberpole (endless) phasing:** notches spaced an octave apart all rising (or falling)
  together, each faded in at the bottom and out at the top under a fixed bell-shaped gain over
  log frequency, so the whole never seems to arrive (the Shepard-tone idea with notches in place
  of tones). Esqueda and Välimäki (DAFx-15) give three ways: cascaded moving notch filters, two
  crossfaded flangers, and a frequency-shifter design after Bode's barberpole phaser (single
  sideband, Hilbert transform). The notch-filter cascade fits our phaser best; the
  frequency-shifter one costs a Hilbert pair and adds a slight shift to the dry sound.

### Flanger: a short, moving delay

- **Comb:** adding a copy delayed by d cancels at odd multiples of 1/(2d): 1 ms puts notches at
  500 Hz, 1.5 kHz, 2.5 kHz... Sweeping d moves the whole comb; the sweep sounds even in the log of
  d (octaves of the first notch), not in ms.
- **Feedback:** positive feedback puts resonant peaks at multiples of 1/d (metallic, pitched);
  negative feedback puts them at odd multiples of 1/(2d), an octave lower and hollow. Inverting
  the wet moves the notches to multiples of 1/d, including 0 Hz (thin, the bass cancels).
- **Through-zero:** the dry path is delayed by a fixed D0 (1-3 ms) and the wet sweeps from 0 to
  2·D0, so their difference passes through zero. With the wet inverted, the two cancel
  completely at the zero point (the tape "suck"). Costs D0 of latency, which must be reported so
  GrooveKit compensates it. Feedback in through-zero needs care: the loop can't be shorter than
  a sample, so feedback is taken from the swept tap, as the Zero+ and Zero- modes do.
- **Interpolation:** reading between samples at a moving position. Linear interpolation dulls
  the highs by about 2 dB at 10 kHz (48 kHz, half a sample) and makes that loss flutter with the
  sweep; feedback multiplies the loss. A 4-point cubic (Hermite or Lagrange) is within about
  0.5 dB there, and within 0.1 dB at 2× oversampling. All-pass interpolation is flat but rings
  when the delay moves fast, so it is out. Windowed sinc is best and costly; not needed at 2×.
- **Aliasing:** a delay moving at speed shifts pitch (up to about ±30% for a deep, 10 Hz sweep),
  pushing high content past Nyquist; drive and saturation in the feedback loop add harmonics.
  Running the complex flanger at 2× (4× as an option) with the same oversampling the built-in
  distortion uses (`juce::dsp::Oversampling`) keeps both below audibility.
- **Character:** tape: a small, slow wobble on the sweep (Bounce), gentle high loss and
  saturation in the loop. BBD: band-limited to about 8-10 kHz, a little clock noise and the
  compander's breathing, the darker sound of the classic pedals.
- **Barberpole flanging:** two (or more) delay lines with saw sweeps half a cycle apart, each
  faded out as it wraps, so the comb seems to rise (or fall) forever.
- **Freeze and tuning:** a held delay is a comb tuned to 1/d Hz; with feedback it rings at that
  pitch. Letting the user (and the agent) set the delay as a note in the song's key makes the
  frozen flanger an instrument.

### Modulation

- **LFO shapes:** sine; triangle; triangle in octaves (today's phaser); exponential and
  logarithmic sweeps; saw up and down (needed for barberpole and risers); square with smoothing;
  sample and hold; smooth random; the lamp shape (fast up, slow down); a phase offset; unipolar
  or bipolar. GrooveKit's `Lfo` has six of them already; the rest belong in the same class, not a
  copy.
- **Tempo sync:** rate in Hz, or a division from the shared list (#53): 1/64 to 8 bars, dotted,
  triplets, quintuplets, septuplets. Flanger and phaser sweeps also want **16 and 32 bars**
  (risers over a build-up); they go at the end of the list, which only grows at its end.
- **Locked to the bars:** the LFO's phase is computed from the song's position in beats at each
  block (phase = beats ÷ cycle length + offset), not counted on from wherever it was. Every
  playback, loop and render then sweeps the same way, and a 1-bar sweep starts on the one. For
  built-in effects the beats come from the Edit's tempo sequence (so tempo changes on the
  timeline, #38, are followed); for plugins from the play head's PPQ position. While stopped the
  LFO runs free. The tempo per block comes from #54. The duck does the same with seconds × one
  tempo, which is wrong once the tempo changes; it can move to the shared helper.
- **Envelope follower:** the input's (or a sidechain's) level, attack and release (release also
  as a division), amount positive or negative, added to the sweep position: sweeps that open
  with the playing. Trigger mode: a hit above a threshold restarts the LFO or a one-shot sweep.
- **Steps:** up to 16 steps (sweep positions) at a division, with glide between steps and swing;
  sample and hold as random steps. Locked to the bars like the LFO.
- **Sum:** position = manual + LFO × depth + envelope × amount + steps × amount, in octaves,
  clamped to the effect's range. The manual position is the main automation target.
- **Sidechain:** built-in effects can already be keyed by another track (inputs 3 and 4, as the
  compressor is). GrooveKit's own plugins can declare a sidechain input, but GrooveKit can't yet
  route a track into a *plugin's* sidechain; until it can, the complex effects' envelope follows
  their own input, and the sidechain works when that routing lands (a follow-up, not in this
  epic).

### Stereo

A phase offset between the left and right LFOs (0-180°, 90° the usual wide setting), an inverse
sweep (one side up while the other goes down), a different stage spread per side (the
Instant Phaser's Wide), or mid/side (sweep only the sides, mono stays clean). Offsets beyond 90°
with full depth cancel more in mono; presets stay at or below 90° unless they say "wide".

### Mix, level and the low end

The simple effects output dry and wet together inside (the classic 50/50) with the slot's mix
for parallel use, level-matched so switching on doesn't jump; the complex ones add their own mix
from -100% (inverted wet) to 100% and an output gain. A low cut (crossover) keeps the bass dry
(on by default in presets for full mixes and drums); the complex ones also have a high limit.

### CPU budget and denormals

- **Budget (proposed, per stereo instance at 48 kHz, 128-sample blocks, Apple Silicon):** Simple
  Phaser and Simple Flanger under 0.5% of one core; Complex Phaser under 1.5% (24 stages, all
  modulation on); Complex Flanger under 3% at 2× oversampling. Phaser stages are a few
  multiply-adds each; a flanger is one cubic read per sample; oversampling and the barberpole's
  extra lines are the main cost. Measured in a benchmark test and written in the docs.
- **Denormals:** all-pass states and feedback lines decay towards tiny numbers in silence, which
  slow x86 processors badly (Windows builds, #7) and are harmless but wasteful on Apple Silicon.
  Every process call runs under `juce::ScopedNoDenormals` (flush-to-zero), feedback states go
  through the shared `flush()` (PR #63) and states are cleared on reset. Tested: no NaN or
  infinity, and no slowdown after a burst followed by a minute of silence.

## 4. Proposed parameters and presets

Units, ranges and defaults are proposals for Paul to confirm. "Div" means a division from the
shared list (#53), plus 16 and 32 bars. Every parameter is automatable (choice parameters step
cleanly; a changed stage count crossfades), and every one is described with its unit and
meaning in the effect list the agent reads.

### Simple Phaser (built-in kind `phaser`, shown as "Simple Phaser")

| Id | Range | Default | Notes |
|---|---|---|---|
| `rate` | 0.01-10 Hz | 0.4 | Today's id and default; used when `sync` is off. |
| `sync` | off, Div | off | Off by default so songs sound as before; presets use divisions. Locked to the bars when on. |
| `depth` | 0-10 octaves | 5 | Today's id: how far the sweep goes up from `frequency`. |
| `frequency` | 20-2000 Hz | 100 | New: the bottom of the sweep (today fixed at about 100 Hz). |
| `feedback` | -0.99-0.99 | 0.7 | Today's id and default; now also negative. |
| `stages` | 2, 4, 6, 8, 12 | 4 | New: notches = stages ÷ 2. |
| `stereo` | 0-180° | 0 | New: phase offset between left and right sweeps. |
| `lowCut` | 20-1000 Hz | 20 (off) | New: lows below stay dry. |

Mix: the slot's mix (default 1). Automation targets: all eight; `frequency` and `depth` are the
ones for build-ups. Panel picture: the notches over frequency, moving with the sweep, and the
sweep against the beat grid when synced.

Presets: Slow sweep and Fast (today's, unchanged), Classic four-stage, Resonant half bar (1/2,
feedback 0.8), Deep twelve-stage (1 bar), Stereo pad sweep (2 bars, 90°), Hat ripple (1/16,
high frequency, low cut 2 kHz), Bar swell (1/1, negative feedback).

### Simple Flanger (built-in kind `flanger`, new, shown as "Simple Flanger")

| Id | Range | Default | Notes |
|---|---|---|---|
| `rate` | 0.01-10 Hz | 0.25 | When `sync` is off. |
| `sync` | off, Div | 1/1 | A new effect, so synced by default; locked to the bars. |
| `delayMs` | 0.1-10 ms | 1 | The shortest delay of the sweep (where the notches are highest). |
| `depth` | 0-6 octaves | 3 | How far the delay sweeps up from `delayMs`, in octaves of the comb (it stops at 20 ms). |
| `feedback` | -95-95% | 50 | Positive: metallic; negative: hollow. |
| `throughZero` | off, on | off | On: the tape flange through zero (reports its latency). |
| `stereo` | 0-180° | 90 | Phase offset between left and right sweeps. |
| `lowCut` | 20-1000 Hz | 20 (off) | Lows below stay dry. |

Mix: the slot's mix (default 1). Presets: Jet sweep (2 bars, 75%), Subtle shimmer (1 bar, 20%),
Tape flange (through zero, 4 bars), Hollow (negative 70%), Metallic (0.3 ms, 85%), Drum bus
(1/2, low cut 150 Hz), Wide stereo (1 bar, 180°), Riser (8 bars).

### Complex Phaser (GrooveKit plugin)

| Group | Parameters (id: range, default) |
|---|---|
| Structure | `mode`: classic (first-order stages), notch (second-order, one notch each), dual (two phasers, series or parallel), barberpole: classic · `stages`: 2-24, even, 6 · `notches`: 1-12, 4 (notch mode) · `width`: 0-100%, 50 (notch mode) · `spread`: -100-100%, 0 (stage spacing; vintage modes uneven) · `routing`: series, parallel (dual) · `direction`: up, down (barberpole) |
| Sweep | `frequency` (manual centre): 20 Hz-18 kHz, 800 · `depth`: 0-8 octaves, 3 · `freeze`: off/on |
| Feedback | `feedback`: -99-99%, 40 · `feedbackTone`: -100 (dark)-100 (bright)%, 0 · `drive`: 0-100%, 0 (soft clip in the loop) |
| Character | `character`: clean, vintage (stage mismatch, OTA softness), lamp (photocell lag and uneven stages), clean · `age`: 0-100%, 0 |
| LFO | `lfoShape`: sine, triangle, triangle in octaves, exp up, exp down, saw up, saw down, square, sample and hold, smooth random, lamp; triangle in octaves · `sync`: off/on, on · `division`: Div, 1/1 · `rate`: 0.01-20 Hz, 0.5 · `lfoDepth`: 0-100%, 100 · `phase`: 0-360°, 0 (where in the bar the cycle starts) · `retrigger`: song (locked), free, envelope trigger; song · `smooth`: 0-100%, 0 (square, S&H) |
| Envelope | `envAmount`: -8-8 octaves, 0 · `envAttack`: 0.1-200 ms, 5 · `envRelease`: 5-2000 ms or Div, 150 · `envSource`: input, sidechain · `envThreshold`: -60-0 dB, -24 (trigger) |
| Steps | `stepsOn`: off/on · `stepCount`: 1-16, 8 · `stepDivision`: Div, 1/16 · `stepAmount`: -8-8 octaves, 2 · `stepGlide`: 0-100%, 20 · `stepSwing`: 0-75%, 0 · `step1`…`step16`: -1-1 |
| Stereo | `stereoMode`: linked, offset, inverse, mid/side; offset · `stereoPhase`: 0-180°, 90 |
| Band and output | `lowCut`: 20-1000 Hz, 20 · `highCut`: 1-20 kHz, 20 · `mix`: -100-100%, 50 · `output`: -24-12 dB, 0 · `quality`: normal, high (2×), normal |
| Pad | `padX`, `padY`: any of the above (as Echo and Chamber) |

Presets (category: name): Classic: Four-Stage Swirl, Four-Stage Resonant, Twelve-Stage Deep,
Dual Six-Stage Series, Lamp Throb · Synced: Hat Ripple 1/16, Quarter Pulse, Bar Sweep,
Four-Bar Build · Endless: Rising Spiral, Falling Spiral · Envelope: Funk Envelope, Hit-Triggered
Sweep · Steps: Sixteenth Steps, Random Hold · Sound design: Frozen Notches, Notch Comb, Vocal
Swirl, Pad Wash, Stereo Orbit.

### Complex Flanger (GrooveKit plugin)

| Group | Parameters (id: range, default) |
|---|---|
| Structure | `mode`: classic, through-zero, barberpole; classic · `direction`: up, down (barberpole) · `character`: clean, tape, BBD; clean |
| Sweep | `delayMs` (manual): 0.05-20 ms, 1 · `delayNote`: off or a note (C0-C8), off (tunes the comb, overrides `delayMs`) · `depth`: 0-6 octaves, 3 (the sweep stops at 40 ms) · `pastZero`: 0-100%, 30 (how far past zero in through-zero mode) · `freeze`: off/on · `glide`: 0-2000 ms, 50 (manual moves glide like a hand on the reel) |
| Feedback | `feedback`: -99-99%, 50 · `feedbackLowCut`: 20-2000 Hz, 20 · `feedbackHighCut`: 1-20 kHz, 20 · `drive`: 0-100%, 0 |
| Character | `bounce`: 0-100%, 0 (tape wobble on the sweep) · `age`: 0-100%, 0 (BBD noise and bandwidth) |
| LFO, Envelope, Steps, Stereo | as the Complex Phaser (shared modulation block); LFO default triangle in octaves, 2 bars |
| Band and output | `lowCut`, `highCut`, `mix` (-100-100%, 50), `output`, `quality`: off, 2×, 4×; 2× |
| Pad | `padX`, `padY` |

Presets (category: name): Classic: Jet Plane, Subtle Shimmer, Metallic Resonance, Negative
Hollow · Tape: Through-Zero Tape, Tape Suck Build (4 bars), Hand Flange (manual) · Endless:
Endless Rise, Endless Fall · Synced: Sixteenth Zap, Drum Bus Bar Sweep, Eight-Bar Riser ·
Envelope: Snare Whoosh, Hit-Triggered Jet · Steps: Step Comb · Sound design: Frozen Comb (tuned),
Robot Voice, Wide Stereo Sweep, BBD Dark.

### What the agent needs

- Every parameter in the effect list or plugin description with its unit, range and meaning,
  divisions by name, choices by name.
- Rates set by division name ("1/1", "2 bars", "1/16T", "1/24") or in Hz, read back as the
  cycle in ms and Hz at the current tempo; the sweep's position read back in Hz or ms.
- The flanger's comb tuned to a note ("tune the frozen flanger to the song's root").
- Automation clips on every parameter (effect scope), especially `frequency`, `delayMs`, `depth`,
  `feedback`, `mix` and `freeze`, for build-ups and drops; the sweep's phase offset to put the
  top of a sweep on the drop.
- Presets by name; instructions on when to use a phaser, a flanger or the chorus, the simple or
  the complex one, and that sweeps follow and lock to the song's tempo.

## 5. Names (suggestions, Paul decides)

GrooveKit's own plugins have short, single names: an ensemble or count for the synths (Triad,
Quartet, Sextet), a hard word for the kick machine (Kessel), and a sound or space for the effects
(Echo, Chamber). Following #52, the simple ones would be built-in effects shown by what they are
("Simple Phaser", "Simple Flanger"); the complex ones get names. ("Bloom" isn't used anywhere in
the repository yet; if it's meant for one of these, it would suit the phaser's swelling sweep.)

| Effect | First suggestion | Others | Why |
|---|---|---|---|
| Complex Phaser | **Swirl** | Spiral, Orbit | The phaser's moving swirl; Spiral fits its endless mode. |
| Complex Flanger | **Reel** | Contrail, Jet | Flanging is named after the tape reel's flange; Contrail and Jet after the jet-plane sweep. |
| Simple Phaser / Flanger | "Simple Phaser", "Simple Flanger" | Swirl Lite / Reel Lite | As Simple Delay and Simple Reverb. |

Before deciding: check the chosen names against existing plugins and pedals (a quick search),
since the product may not carry another product's name.

## 6. Shared building blocks

Built once and used by all four effects, extending what epic #52 builds rather than copying it:

| Block | From #52 / today | New here |
|---|---|---|
| Musical divisions | #53 (PR #63 adds `noteValues()` to `Dsp.h`) | 16 and 32 bars appended at the end |
| Tempo at the block's position | #54 | used for rates in Hz and divisions |
| Bar-locked LFO phase | the duck's seconds × tempo | beats from the tempo sequence / play head, phase offset, free while stopped; the duck and sampler LFOs can use it |
| LFO | `Lfo` in `Dsp.h` (six shapes) | the rest of the shapes, smoothing, unipolar/bipolar, in the same class |
| Envelope follower | `Follower` in `Dsp.h` | attack and release settable, synced release, trigger with threshold |
| Step modulator | | 1-16 steps, glide, swing, bar-locked |
| Fractional delay | `DelayLine` (linear) in `Dsp.h` and a second copy in `engine/src/effects/Effects.h` | one shared line with cubic interpolation; the chorus, Echo's wow and Chamber's modulation can use it |
| All-pass stages | `Allpass` (Schroeder diffuser) | TPT first-order and second-order all-pass, cascade with spread |
| Oversampling | the distortion's `juce::dsp::Oversampling` | one wrapper with latency reporting |
| Smoothing, denormals | `Smoothed`, `flush()` (PR #63) | used throughout; `ScopedNoDenormals` in every effect |
| Editor, X/Y pad, presets | `plugins/common` (EffectEditor, Widgets, Presets) | a sweep picture (notches or comb over frequency, the LFO against the bar) |

Where the code lives: one place for the engine and the plugins, the place #53 chooses for the
divisions (today the engine and the plugins each have their own delay line and one-pole).

## 7. Work plan

Epic "Modulation effects: phaser and flanger" (label `epic`), with six issues (label `feature`
and a roadmap label, as a hint):

1. **Shared modulation building blocks for phasers and flangers** (`roadmap/v1`): section 6,
   after #53 and #54.
2. **Simple Phaser** (`roadmap/v1`): the built-in phaser rebuilt and grown, songs unchanged.
3. **Simple Flanger** (`roadmap/v1`): a new built-in flanger.
4. **Complex Phaser** (`roadmap/later`): the professional phaser, a GrooveKit plugin.
5. **Complex Flanger** (`roadmap/later`): the professional flanger, a GrooveKit plugin.
6. **Agent control and automation for the phasers and flangers** (`roadmap/v1`).

The full texts with acceptance criteria are in `docs/modulation-effects-issues.md`; they are
filed on GitHub from there.

### Decisions for Paul

- The names (section 5), and whether the simple ones are only "Simple Phaser" and "Simple
  Flanger".
- Whether the Simple Phaser may sound slightly different from today's phaser in old songs
  (proposed: same at default settings, within a test's tolerance), or keeps a "classic" mode.
- Whether a plugin sidechain route (a track into a plugin's sidechain) should be its own issue
  now, since the complex effects' envelope wants it.
- Roadmap labels: simple ones and the agent issue v1, complex ones later, as in #52.

## Sources

Vendor pages, manuals, reviews and papers read in December 2026:

- https://www.soundtoys.com/product/PhaseMistress and https://www.fullcompass.com/common/files/33694-SoundToysPhaseMistressManual.pdf
- https://www.eventideaudio.com/plug-ins/Instant-phaser, https://www.musicradar.com/reviews/eventide-instant-phaser-mk-ii and https://www.mixonline.com/technology/real-world-review-eventide-instant-phaser-and-instant-flanger-mkii
- https://musicradar.com/news/eventide-brings-back-the-instant-flanger-with-mk-ii-plugin and https://www.eventideaudio.com/blog/aagnello/50th-flashback-5-fl-201-instant-flanger
- https://www.arturia.com/products/software-effects/phaser-bi-tron/overview, https://www.arturia.com/products/software-effects/flanger-bl-20/overview and https://www.soundonsound.com/reviews/arturia-modulations
- https://ableton.com/en/manual/live-audio-effect-reference/ and https://docs.cycling74.com/reference/abl.dsp.phaser~
- https://valhalladsp.com/shop/modulation/valhalla-space-modulator/ and https://cdm.link/free-valhalla-spacemodulator-flanger-doubler/
- https://kilohearts.com/products/phaser and https://kilohearts.com/products/flanger
- https://strymon.net/mobius, https://www.strymon.net/manuals/Mobius_UserManual_REVF.pdf, https://www.strymon.net/weeks-preset-mobius-zero-flange/ and https://www.strymon.net/product/zelzah/
- https://www.wikipedia.com/wiki/Phase_90 and https://lifestyle.jimdunlop.com/?p=9373 (Phase 90 script and block versions)
- https://www.premierguitar.com/stompbox-classics-a-da-flanger and https://guitarworld.com/features/ada-flanger-history-and-legacy
- https://www.guitarworld.com/features/electro-harmonix-electric-mistress-flanger-pedal and https://archive.ehx.com/assets/instructions/deluxe-electric-mistress.pdf
- F. Esqueda, V. Välimäki: Barberpole Phasing and Flanging Illusions, DAFx-15, https://dafx.de/paper-archive/details/ZoTfxK0W97ZkYnrb5Pjdog
- V. Zavalishin: The Art of VA Filter Design (TPT one-pole and all-pass under modulation)
- The host library's phaser: https://github.com/Tracktion/tracktion_engine/blob/0a5f4e6a5f53d09c89b414a44386a12df7fa1ec6/modules/tracktion_engine/plugins/effects/tracktion_Phaser.cpp
