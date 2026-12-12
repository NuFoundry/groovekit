# Issue drafts: time-based effects

The epic and its issues for `docs/time-based-effects.md`, ready to be filed on GitHub. The run
that wrote them had no write access to the repository's issues. File the epic first, replace
`#EPIC` with its number and `#N` with the issue numbers, then delete this file.

---

## Epic: Time-based effects: delay and reverb

Labels: `epic`

GrooveKit's delays and reverbs, with every time following the song's tempo: the timing fix for
today's effects, an easy Simple Delay and Simple Reverb, a professional Complex Delay and
Complex Reverb, and agent control and automation for all four. Every time-based control can be
set in musical divisions (1/1 to 1/64, dotted, triplet such as 1/24 = 1/16 triplet, and longer
than a bar) or in free ms, and follows tempo changes.

**Sources:** docs/time-based-effects.md (current state, research and feature matrix); docs/architecture.md (Effects, Plugin hosting); docs/roadmap.md (Later: own JUCE effects, delay, reverb)

## Issues
- [ ] #N Delay and reverb timing doesn't follow the song's tempo
- [ ] #N Simple Delay
- [ ] #N Simple Reverb
- [ ] #N Complex Delay
- [ ] #N Complex Reverb
- [ ] #N Agent control and automation for the delays and reverbs

---

## Delay and reverb timing doesn't follow the song's tempo

Labels: `bug`, `roadmap/v1`

The delay's and reverb's timing doesn't follow the song's tempo:

- The built-in delay stores the tempo once in `initialise` (at the song's start) and uses it for
  every block. It only catches up because a tempo change rebuilds the Edit, which cuts off the
  repeats that are ringing; with tempo changes on the timeline (#38) it would keep the first
  tempo for the whole song.
- Its smoothed time starts at `timeMs` even when synced, so the first repeats of every Edit
  glide in from 250 ms.
- Both delays hold at most 4 s: the built-in "1 bar" stops following below 60 BPM, Echo's 2/1
  below 120 BPM.
- The built-in delay lacks 1/64, 1/32 and 1/16 triplets (1/16 triplet is the "1/24"), the 1/2
  triplet, the dotted 1/2 and anything over a bar.
- Neither reverb can sync its pre-delay (or anything else) to the tempo.

**Source:** docs/time-based-effects.md (What we have today, Why the timing doesn't follow the song)

**Acceptance criteria**
- [ ] One shared list of divisions (1/1 to 1/64 straight, dotted and triplet, 2, 4 and 8 bars) and one function giving a division's seconds at a tempo, used by the built-in effects and GrooveKit's own plugins.
- [ ] The built-in delay and Echo take the tempo every block at the block's position (the Edit's tempo sequence, or the play head for plugins), not once at start.
- [ ] A synced delay starts at its synced time: no glide from `timeMs` when playback or a render starts.
- [ ] Delay buffers are long enough for every division down to 20 BPM, or the parameter text says where the time is capped.
- [ ] The built-in delay offers the full list without moving existing songs and presets (`sync` indices stay valid, or a migration in `Project.cpp` maps them).
- [ ] The built-in reverb and Chamber get a synced pre-delay (sync on/off and division), off by default so existing songs sound the same.
- [ ] Tests: a render at 90 and at 140 BPM puts the first repeat of a synced 1/8 dotted and of a 1/16 triplet at the right time (within a sample or two), for the built-in delay and Echo; a tempo change while playing is followed within one block; a synced pre-delay lands on its division.
- [ ] The sampler's synced LFOs, which store the tempo the same way, are checked and fixed or ticketed.

Part of #EPIC (Epic: Time-based effects: delay and reverb).
Roadmap version: v1 (label `roadmap/v1` until the milestone exists).

---

## Simple Delay

Labels: `feature`, `roadmap/v1`

An easy delay for everyday use: pick a note length, set how many repeats and how dark they are,
done. It grows out of the built-in delay (kind `delay`), shown as "Simple Delay"; existing songs
keep their sound.

**Source:** docs/time-based-effects.md (Can they become the Simple versions?, Feature matrix: delay)

**Acceptance criteria**
- [ ] Time as a musical division (the shared list: straight, dotted, triplet, 1/64 to 8 bars) or free ms up to at least 4 s, switched by one sync control; the panel shows the time in ms at the current tempo.
- [ ] Feedback, ping-pong, low and high cut on the repeats, stereo width, and the slot's mix, as today.
- [ ] New: ducking (the repeats duck under the input, one amount control with a sensible fixed release).
- [ ] Follows the song's tempo and tempo changes, glides smoothly when the time changes, no clicks.
- [ ] At most about eight controls in the panel; the delay picture in the effect panel shows dotted and triplet repeats on the beat grid.
- [ ] Factory presets in musical terms (1/8 dotted ping-pong, 1/4 echo, 1/16 triplet, slapback, dub throw).
- [ ] Existing songs with the built-in delay load and sound as before (test).
- [ ] Every parameter automatable and set by the agent (see #N).

Part of #EPIC (Epic: Time-based effects: delay and reverb).
Roadmap version: v1 (label `roadmap/v1` until the milestone exists).

---

## Simple Reverb

Labels: `feature`, `roadmap/v1`

An easy reverb: choose a space, set how long it rings, keep it clear of the bass, done. It grows
out of the built-in reverb (kind `reverb`), shown as "Simple Reverb"; existing songs keep their
sound.

**Source:** docs/time-based-effects.md (Can they become the Simple versions?, Feature matrix: reverb)

**Acceptance criteria**
- [ ] A type choice (room, hall, plate, chamber) that sets the character of the network, with size, decay, damping, diffusion, low cut, high cut and width.
- [ ] Pre-delay in ms or as a division (sync on/off), following the tempo.
- [ ] Decay in seconds, or optionally in note lengths (the tail falls 60 dB within the chosen division, e.g. 1/2 or 1 bar) so it fits the groove at any tempo.
- [ ] New: ducking (one amount control).
- [ ] At most about eight to ten controls in the panel; the tail picture shows the pre-delay and decay against the beat grid when synced.
- [ ] Factory presets per type and for common uses (snare plate, vocal hall, small room, synced 1/16 pre-delay).
- [ ] Existing songs with the built-in reverb load and sound as before (test).
- [ ] Every parameter automatable and set by the agent (see #N).

Part of #EPIC (Epic: Time-based effects: delay and reverb).
Roadmap version: v1 (label `roadmap/v1` until the milestone exists).

---

## Complex Delay

Labels: `feature`, `roadmap/later`

A professional delay with everything a producer or mix engineer would be glad to have, built on
Echo (GrooveKit's own plugin) and keeping its plugin id so songs that use Echo still load.
Every time in it (delay times, tap positions, modulation rates, ducking release, gate) can be a
division or free ms and follows the tempo.

**Source:** docs/time-based-effects.md (Feature matrix: delay, What all four effects share)

**Acceptance criteria**
- [ ] Two delay lines with separate or linked times; modes stereo, ping-pong, dual and mid/side; free time up to at least 10 s; divisions including quintuplets and septuplets.
- [ ] Characters: clean digital, tape (wow, flutter, saturation, hiss and age), analogue bucket-brigade (darker, companded, noisier) and lo-fi (lower rate and bits).
- [ ] What happens when the time changes: glide (repitch), crossfade or jump.
- [ ] Feedback path: multimode filters (low and high cut with resonance, band, bell), drive with a choice of curves, diffusion with amount and size, pitch shift, reverse; feedback past 100% for self-oscillation, kept from running away by a limiter in the loop.
- [ ] Multi-tap: up to 16 taps on the beat grid, each with level, pan and filter, with groove (swing, rush or drag) for the repeats.
- [ ] Modulation: LFOs with free or synced rates (and the X/Y pad), able to reach the main controls.
- [ ] Ducking with amount, threshold and a release that can be synced; an input gate; freeze; stereo width.
- [ ] Factory presets covering tape echo, dub, ping-pong, slapback, multi-tap rhythms, ambient, lo-fi, with names saying what they are.
- [ ] CPU use measured and stated; no clicks on any automation; tests for timing per division and tempo.
- [ ] Every parameter automatable and set by the agent (see #N); presets selectable by name.

Part of #EPIC (Epic: Time-based effects: delay and reverb).
Roadmap version: Later (label `roadmap/later` until the milestone exists).

---

## Complex Reverb

Labels: `feature`, `roadmap/later`

A professional reverb with everything a producer or mix engineer would be glad to have, built on
Chamber (GrooveKit's own plugin) and keeping its plugin id so songs that use Chamber still load.
Pre-delay, decay, gate length, modulation rates and ducking release can be divisions or free
and follow the tempo.

**Source:** docs/time-based-effects.md (Feature matrix: reverb, What all four effects share)

**Acceptance criteria**
- [ ] Algorithms: room, hall, chamber, plate, vintage digital, shimmer (pitch-shifted feedback, intervals such as octave and fifth) and a huge non-realistic space.
- [ ] Early reflections and late tail with their own level, size and shape, and a balance between them.
- [ ] Pre-delay in ms or synced; decay in seconds or in note lengths; size, density and diffusion.
- [ ] Decay by frequency (low and high multipliers with crossovers) plus damping, and a parametric EQ on the tail (at least low cut, high cut and two bells).
- [ ] Modulation of the tail with rate (free or synced) and depth, for chorus-free tails or lush movement.
- [ ] Ducking with amount and a release that can be synced; a gate (gated reverb) with a synced length; freeze; reverse; stereo width and a mono bass.
- [ ] Factory presets per algorithm and for common uses (drum room, snare plate, vocal hall, gated snare, shimmer pad, synced pre-delay), with names saying what they are.
- [ ] CPU use measured and stated; tails without metallic ringing at long decays (listening test); no clicks on automation.
- [ ] Every parameter automatable and set by the agent (see #N); presets selectable by name.

Part of #EPIC (Epic: Time-based effects: delay and reverb).
Roadmap version: Later (label `roadmap/later` until the milestone exists).

---

## Agent control and automation for the delays and reverbs

Labels: `feature`, `roadmap/v1`

The agent can choose, set and automate all four effects over MCP as well as a person can in the
app, in musical terms.

**Source:** docs/time-based-effects.md (What all four effects share); mcp/src/instructions.ts

**Acceptance criteria**
- [ ] The effect list and plugin descriptions give every parameter with its range, unit and meaning, and the divisions by name.
- [ ] The agent can set a time by division name ("1/8.", "1/16T", "1/24", "2 bars") or in ms, and reads back the time in ms at the current tempo.
- [ ] Every parameter of the four effects can be automated with automation clips (effect scope), including sync, divisions and freeze; choice parameters step cleanly.
- [ ] The agent's instructions say when to use the simple or complex delay and reverb and that times follow the tempo (without naming other music software).
- [ ] MCP tests: insert each effect, set a synced time by name, automate a parameter, render and check the timing.

Part of #EPIC (Epic: Time-based effects: delay and reverb).
Roadmap version: v1 (label `roadmap/v1` until the milestone exists).
