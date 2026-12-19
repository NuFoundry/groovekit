# Issue texts: modulation effects

The epic and its issues for `docs/modulation-effects.md`. The run that wrote them handed them to
the hub to be filed on GitHub, the epic first; `#EPIC`, `#SHARED`, `#AGENT`, `#SIMPLE-PHASER`,
`#SIMPLE-FLANGER`, `#COMPLEX-PHASER` and `#COMPLEX-FLANGER` stand for the numbers they get.
Once filed, GitHub is where they live; this file can be deleted.

---

## Epic: Modulation effects: phaser and flanger

Labels: `epic`

GrooveKit's phasers and flangers: an easy Simple Phaser and Simple Flanger, a professional
Complex Phaser and Complex Flanger that can do anything anybody would ask of a phaser or
flanger, the shared modulation pieces they are built from, and agent control and automation for
all four. Every sweep can run in Hz or in musical divisions, follows the song's tempo and is
locked to its bars, so it lands the same on every playback and render.

**Sources:** docs/modulation-effects.md (current state, research, feature matrices, DSP, parameters and presets, names, shared blocks); docs/modulation-effects-issues.md (the texts these issues were filed from); docs/time-based-effects.md and #52 (the shared divisions and tempo-following time this builds on)

## Issues
Shared building blocks
- [ ] #SHARED Shared modulation building blocks for phasers and flangers

The four effects
- [ ] #SIMPLE-PHASER Simple Phaser
- [ ] #SIMPLE-FLANGER Simple Flanger
- [ ] #COMPLEX-PHASER Complex Phaser
- [ ] #COMPLEX-FLANGER Complex Flanger

Agent
- [ ] #AGENT Agent control and automation for the phasers and flangers

## Order
#53 and #54 (epic #52) first, then the shared modulation blocks, then the simple effects and
the agent issue (v1), then the complex ones (later). No effect code before Paul's OK on names
and scope.

## Open decisions for Paul
- Names: the simple ones as "Simple Phaser" and "Simple Flanger"; the complex ones named like
  Echo and Chamber. Suggestions: Complex Phaser "Swirl" (or Spiral, Orbit), Complex Flanger
  "Reel" (or Contrail, Jet). Checked against existing products before use.
- Whether the Simple Phaser may sound slightly different from today's phaser in old songs.
- Whether routing a track into a plugin's sidechain gets its own issue now.

## Related
- #52 Time-based effects (divisions #53, tempo-following time #54, timing fix #55).
- #38 Tempo and time-signature changes: sweeps lock to the song's beats, so they follow it.
- #63 (open PR) adds `noteValues()` and `flush()` to `plugins/common/Dsp.h`; build on them.

---

## Shared modulation building blocks for phasers and flangers

Labels: `feature`, `roadmap/v1`

The pieces all four phasers and flangers are built from, made once for the engine's built-in
effects and GrooveKit's own plugins, on top of the shared divisions (#53) and tempo-following
time (#54) rather than beside them.

**Source:** docs/modulation-effects.md (3. How they work, 6. Shared building blocks)

**Scope**
- Bar-locked LFO phase: the phase from the song's position in beats each block (the Edit's tempo sequence for built-in effects, the play head's PPQ position for plugins), with a phase offset; free-running while stopped.
- The LFO grown in place (`gkp::dsp::Lfo`, no second copy): sine, triangle, triangle in octaves, exponential up and down, saw up and down, square, sample and hold, smooth random, lamp (fast up, slow down); smoothing; unipolar or bipolar.
- Divisions 16 and 32 bars appended to the shared list (#53), the list only growing at its end.
- Envelope follower with settable attack and release (release also as a division) and a trigger with threshold.
- Step modulator: 1-16 steps at a division, glide, swing, bar-locked.
- One fractional delay line with 4-point cubic interpolation, used by the engine and the plugins (today each has its own linear one).
- All-pass stages: trapezoidal (TPT) first-order and second-order, a cascade with spread, safe under per-sample modulation.
- An oversampling wrapper (2× and 4×) that reports its latency.
- Denormal handling: `juce::ScopedNoDenormals` in every process call, `flush()` on feedback states.

**Acceptance criteria**
- [ ] One copy of each block, used by both the engine's built-in effects and `plugins/common`, in the place #53 chose for the divisions.
- [ ] A synced LFO at 1/4, 1 bar and 2 bars is at the same phase at the same bar in two renders and after a seek (within one sample), at 90 and 140 BPM, and across a tempo change.
- [ ] While stopped the LFO runs free; starting playback moves it to the locked phase without a click (the sweep glides over a few ms).
- [ ] Every LFO shape is tested for range (-1 to 1), period and smoothness (no steps larger than the smoothing allows).
- [ ] The cubic delay line's response at half a sample is within 0.5 dB up to 10 kHz at 48 kHz (unit test), and modulated reads produce no clicks.
- [ ] The TPT all-pass passes every frequency within 0.01 dB and gives -90° at its corner; a cascade of N stages gives N/2 notches at the predicted frequencies (within 2%).
- [ ] The envelope follower's attack and release times measured within 10%; the step modulator's steps land on the grid.
- [ ] A burst followed by 60 s of silence through a cascade and a feedback delay leaves no subnormal state values and no NaN or infinity.
- [ ] The duck effect's phase moves to the bar-locked helper (or a ticket says why not).

Part of #EPIC (Epic: Modulation effects: phaser and flanger).
Roadmap version: v1 (label `roadmap/v1`, a hint; no milestones).

---

## Agent control and automation for the phasers and flangers

Labels: `feature`, `roadmap/v1`

The agent can choose, set and automate all four phasers and flangers (Simple Phaser, Simple
Flanger, Complex Phaser, Complex Flanger) over MCP as well as a person can in the app, in
musical terms.

**Source:** docs/modulation-effects.md (What the agent needs); mcp/src/instructions.ts

**Acceptance criteria**
- [ ] The effect list and plugin descriptions give every parameter with its range, unit and meaning, the divisions by name and every choice by name.
- [ ] The agent can set a rate by division name ("1/1", "2 bars", "1/16T", "1/24") or in Hz, and reads back the cycle in ms and Hz at the current tempo and the sweep's current position in Hz (phaser) or ms (flanger).
- [ ] The agent can tune the flanger's comb to a note (for example the song's root) and freeze it.
- [ ] Every parameter of the four effects can be automated with automation clips (effect scope), including sync, division, stages, mode and freeze; choice parameters step cleanly, a changed stage count crossfades.
- [ ] Presets of the four effects can be chosen by name.
- [ ] The agent's instructions say when to use a phaser, a flanger or the chorus, the simple or complex one, that sweeps follow and lock to the song's tempo, and how to put a sweep's peak on a drop (phase offset or automation), without naming other music software.
- [ ] MCP tests: insert each effect, set a synced rate by name, automate the sweep position, render twice and check the sweep is the same and on the bar.

Part of #EPIC (Epic: Modulation effects: phaser and flanger).
Roadmap version: v1 (label `roadmap/v1`, a hint; no milestones).

---

## Simple Phaser

Labels: `feature`, `roadmap/v1`

An easy phaser for everyday use: pick a sweep length, how deep and how resonant, done. It
replaces the built-in phaser's DSP with GrooveKit's own (kind `phaser` kept, shown as "Simple
Phaser"), so its parameters become automatable and it gains sync, stereo and a bass-safe low
cut; songs that use today's phaser keep their sound.

**Source:** docs/modulation-effects.md (What the built-in phaser does, Feature matrix: phaser, Simple Phaser)

**Acceptance criteria**
- [ ] Parameters as proposed: `rate` (0.01-10 Hz), `sync` (off or a division, bar-locked), `depth` (0-10 octaves), `frequency` (20-2000 Hz), `feedback` (-0.99 to 0.99), `stages` (2, 4, 6, 8, 12), `stereo` (0-180°), `lowCut` (20-1000 Hz, 20 off); ids `rate`, `depth` and `feedback` keep their meaning.
- [ ] Built from the shared blocks (#SHARED): TPT all-pass cascade, bar-locked LFO, smoothing, denormal guard.
- [ ] Level-matched: switching it on at default settings changes the loudness of pink noise by under 1 dB.
- [ ] Every parameter automatable; no clicks or zipper noise when any parameter is automated at any speed (sample-to-sample jump below a threshold).
- [ ] Factory presets: today's two unchanged, plus Classic four-stage, Resonant half bar, Deep twelve-stage, Stereo pad sweep, Hat ripple and Bar swell.
- [ ] The effect panel shows the notches over frequency moving with the sweep, and the sweep against the beat grid when synced; at most eight controls.
- [ ] Tests: notch count and positions for 4 and 12 stages at a frozen sweep (within 2%); positive and negative feedback move the peaks as predicted; a synced sweep lands on the bar in two renders at 90 and 140 BPM; stereo offset measured between the channels; stable and below 0 dBFS at full feedback with full-scale noise; same notch frequencies at 44.1, 48 and 96 kHz; no NaN, infinity or denormal slowdown.
- [ ] Songs saved with today's phaser load and sound as before within a stated tolerance (test), or the difference is listed for Paul.
- [ ] CPU under 0.5% of one core per instance (48 kHz, stereo), measured and stated.
- [ ] Every parameter set by the agent (#AGENT).

Part of #EPIC (Epic: Modulation effects: phaser and flanger).
Roadmap version: v1 (label `roadmap/v1`, a hint; no milestones).

---

## Simple Flanger

Labels: `feature`, `roadmap/v1`

An easy flanger: a jet sweep locked to the bar, metallic or hollow, with a tape-style
through-zero switch. A new built-in effect (kind `flanger`, shown as "Simple Flanger"); the
chorus keeps its "Flanger" preset so songs don't change.

**Source:** docs/modulation-effects.md (What the chorus can't do as a flanger, Feature matrix: flanger, Simple Flanger)

**Acceptance criteria**
- [ ] Parameters as proposed: `rate` (0.01-10 Hz), `sync` (off or a division, default 1/1, bar-locked), `delayMs` (0.1-10 ms), `depth` (0-6 octaves, the sweep stopping at 20 ms), `feedback` (-95% to 95%), `throughZero` (off/on), `stereo` (0-180°), `lowCut` (20-1000 Hz, 20 off).
- [ ] New kind `flanger` in the schema, the effect list, the app's effect menu and catalogue, with presets in `Presets.cpp`.
- [ ] Built from the shared blocks (#SHARED): cubic-interpolated delay line, bar-locked LFO, smoothing, denormal guard.
- [ ] Through-zero: the dry path delayed so the sweep passes zero; the latency is reported and compensated (a test checks alignment with a parallel dry track); with the wet inverted at the zero point the output cancels by at least 40 dB; no click at the zero crossing.
- [ ] Level-matched: switching it on changes the loudness of pink noise by under 1 dB at default settings.
- [ ] Factory presets: Jet sweep, Subtle shimmer, Tape flange, Hollow, Metallic, Drum bus, Wide stereo, Riser.
- [ ] The effect panel shows the comb over frequency and the sweep against the beat grid; at most eight controls.
- [ ] Tests: the first notch of a held delay at 1/(2d) (within 2%); negative feedback puts peaks at odd multiples of 1/(2d); synced sweep on the bar in two renders at 90 and 140 BPM; stable and below 0 dBFS at ±95% feedback with full-scale noise; no NaN, infinity or denormal slowdown; no clicks on automation of any parameter.
- [ ] CPU under 0.5% of one core per instance (48 kHz, stereo), measured and stated.
- [ ] Every parameter automatable and set by the agent (#AGENT).

Part of #EPIC (Epic: Modulation effects: phaser and flanger).
Roadmap version: v1 (label `roadmap/v1`, a hint; no milestones).

---

## Complex Phaser

Labels: `feature`, `roadmap/later`

A professional phaser that can do anything anybody would ask of a phaser: classic four-stage
swirl to 24 stages, many-notch filters, dual phasers, endless sweeps, envelope and step
modulation, vintage character. A GrooveKit plugin (VST3) like Echo and Chamber, with its own
editor, X/Y pad and presets. Name to be decided by Paul (suggestion: Swirl).

**Source:** docs/modulation-effects.md (Feature matrix: phaser, 3. How they work, Complex Phaser)

**Acceptance criteria**
- [ ] Modes: classic (2-24 first-order stages), notch (1-12 second-order notches with width), dual (two phasers, series or parallel, each its own depth), barberpole (endless, up or down, a cascade of moving notches under a fixed bell over log frequency).
- [ ] Sweep: centre frequency (20 Hz-18 kHz), depth (0-8 octaves), spread of the stages, freeze.
- [ ] Feedback -99% to 99% with tone and drive in the loop, kept from running away.
- [ ] Character: clean, vintage (stage mismatch, soft stages), lamp (photocell lag, uneven stages), with an age control.
- [ ] Modulation from the shared blocks (#SHARED): LFO with every shape, free or synced rate to 32 bars, bar-locked with a phase offset, retrigger by song, free or envelope; envelope follower (input or sidechain, amount ±, attack, release free or synced, trigger threshold); up to 16 steps with glide and swing; all summed on the sweep.
- [ ] Stereo: linked, offset (0-180°), inverse sweep, mid/side.
- [ ] Band limits (low cut keeps bass dry, high cut), mix -100% to 100% (negative inverts the wet), output gain, quality (2× oversampling when drive is used).
- [ ] Factory presets by category (Classic, Synced, Endless, Envelope, Steps, Sound design) as listed in the research, with names saying what they are and no product names.
- [ ] Editor: a picture of the notches over frequency moving live, the LFO and steps against the bar, the X/Y pad; plugin shipped in the app bundle.
- [ ] Tests: notch positions for each mode and stage count; barberpole level steady within 1 dB over 30 s while sweeping; bar-locked sweep identical in two renders; envelope follower and steps move the sweep as set; stable at full feedback and drive; no NaN, infinity or denormal slowdown; no clicks on automation of any parameter, including stage count and mode changes.
- [ ] CPU under 1.5% of one core per instance (48 kHz, stereo, 24 stages, all modulation on), measured and stated.
- [ ] Every parameter automatable and set by the agent (#AGENT); presets selectable by name.

Part of #EPIC (Epic: Modulation effects: phaser and flanger).
Roadmap version: Later (label `roadmap/later`, a hint; no milestones).

---

## Complex Flanger

Labels: `feature`, `roadmap/later`

A professional flanger that can do anything anybody would ask of a flanger: classic and
through-zero tape flanging, endless sweeps, tape and bucket-brigade character, a comb tuned to a
note, envelope and step modulation. A GrooveKit plugin (VST3) like Echo and Chamber, with its
own editor, X/Y pad and presets. Name to be decided by Paul (suggestion: Reel).

**Source:** docs/modulation-effects.md (Feature matrix: flanger, 3. How they work, Complex Flanger)

**Acceptance criteria**
- [ ] Modes: classic, through-zero (how far past zero settable, positive and negative feedback, latency reported), barberpole (endless, up or down, crossfaded delay lines).
- [ ] Sweep: manual delay 0.05-20 ms or tuned to a note, depth 0-6 octaves, glide for hand flanging, freeze.
- [ ] Feedback -99% to 99% with low and high cut and drive in the loop, self-oscillation kept below 0 dBFS.
- [ ] Character: clean, tape (bounce, gentle high loss, saturation), BBD (band-limited, noise and compander breathing), with an age control.
- [ ] 4-point cubic interpolation and 2× oversampling by default (off and 4× selectable); aliasing of a 15 kHz sine through a deep 10 Hz sweep below -70 dBFS at 2×.
- [ ] Modulation, stereo, band limits, mix and output as the Complex Phaser (shared blocks, #SHARED).
- [ ] Factory presets by category (Classic, Tape, Endless, Synced, Envelope, Steps, Sound design) as listed in the research, with names saying what they are and no product names.
- [ ] Editor: a picture of the comb over frequency moving live, the LFO and steps against the bar, the X/Y pad; plugin shipped in the app bundle.
- [ ] Tests: comb positions for a held delay and a note-tuned delay (within 1%); through-zero cancellation at least 40 dB with the wet inverted, no click at zero, latency compensated; barberpole level steady within 1 dB over 30 s; bar-locked sweep identical in two renders at 90 and 140 BPM; stable at full feedback and drive; no NaN, infinity or denormal slowdown; no clicks on automation of any parameter.
- [ ] CPU under 3% of one core per instance at 2× (48 kHz, stereo), measured and stated.
- [ ] Every parameter automatable and set by the agent (#AGENT); presets selectable by name.

Part of #EPIC (Epic: Modulation effects: phaser and flanger).
Roadmap version: Later (label `roadmap/later`, a hint; no milestones).
