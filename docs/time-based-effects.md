# Time-based effects: delay and reverb

Research and plan for GrooveKit's delays and reverbs, December 2026: what they do today, why
their timing doesn't follow the song, what professional delays and reverbs offer, and the four
effects to build (Simple Delay, Simple Reverb, Complex Delay, Complex Reverb), every time
synced to the song's tempo.

This is internal research, so it names other products where it compares features. Those names
stay here: the README, the UI, the agent's instructions, code comments and the website never
name other music software (see `AGENTS.md`).

## 1. What we have today

GrooveKit has two delays and two reverbs.

| | Where | What it is |
|---|---|---|
| Built-in **delay** | `engine/src/effects/Effects.cpp` (`DelayPlugin`), specs in `BuiltinEffects.cpp` | Seven parameters: `sync` (off, 1/32, 1/16, 1/16 dotted, 1/8 triplet, 1/8, 1/8 dotted, 1/4 triplet, 1/4, 1/4 dotted, 1/2, 1 bar), `timeMs` (1-4000), `feedback`, `pingPong`, `lowCut`, `highCut`, `width`. Wet only; the slot's mix blends it. Edited in the app's effect panel (`ui/src/features/effects/editors.tsx`), five factory presets in `engine/src/session/Presets.cpp`. |
| Built-in **reverb** | same files (`ReverbPlugin`) | Seven parameters: `preDelayMs` (0-250), `size`, `decay` (0.2-20 s), `damping`, `lowCut`, `width`, `diffusion`. An 8-line feedback delay network with a Hadamard mix and four input allpasses. Five presets (Small room, Plate, Hall, Snare verb, Huge). |
| **Echo** | `plugins/echo` (GrooveKit's own VST3) | Stereo, ping-pong or dual times; sync on/off with 15 divisions (1/32 to 2/1, dotted and triplets down to 1/16T); free time 1-2000 ms; right ratio, feedback, crossfeed, low/high cut, saturation, wow and wow rate, diffusion, duck, width, freeze, mix; an X/Y pad. |
| **Chamber** | `plugins/chamber` (VST3) | Size, decay (0.1-30 s), pre-delay (0-250 ms), damping, low/high cut, diffusion, mod rate and depth, early reflections, width, duck, freeze, mix; an X/Y pad. 8-line network with a Householder matrix. |

### Why the timing doesn't follow the song

Read from the code (not measured):

1. **The built-in delay reads the tempo once.** `DelayPlugin::initialise` stores
   `edit.tempoSequence.getBpmAt ({})`, the tempo at the song's start, and `applyToBuffer` uses
   that stored value for every block, although its comment says "synced to the tempo where the
   block starts". Today it only catches up because `setTempo` rebuilds the whole Edit
   (`LiveEngine::rebuild`), which makes new plugins. That clears the delay lines, so the
   repeats ringing at the moment of the change are cut off. Once the song can change tempo along
   the timeline (#38), the delay would stay at the first tempo for the whole song. The sampler's
   synced LFOs (`SamplerPlugin::initialise`) have the same pattern.
2. **The built-in delay glides in at start.** The smoothed delay time starts at `timeMs` (250 ms
   by default) even when sync is on, so the first 80 ms of every Edit glide from 250 ms to the
   synced time: the first repeats are pitched and late.
3. **Long divisions are cut short.** Both delays hold at most 4 s. The built-in delay's "1 bar"
   stops following the tempo below 60 BPM. Echo's 2/1 stops below 120 BPM and its 1/1 below
   60 BPM. Echo's free time ends at 2 s.
4. **Missing divisions.** The built-in delay has no 1/64, 1/32 triplet, 1/16 triplet (the "1/24"),
   1/2 triplet, 1/2 dotted or anything longer than a bar. Its `sync` parameter is an index into
   that list, so the list can't be reordered without moving saved projects and presets.
5. **The reverbs know nothing of the tempo.** Neither the built-in reverb nor Chamber has a
   synced pre-delay, decay, gate or modulation rate; everything is in ms, s or Hz. A pre-delay
   that should sit on a 1/32 or a tail that should die within a bar has to be worked out by hand
   and is wrong after a tempo change.
6. **Echo follows the host.** Echo reads the tempo from the host's play head every block, and
   Tracktion's plugin hosting should report the Edit's tempo there (not checked: the engine
   submodule wasn't available), so Echo should follow when the
   tempo changes. If it doesn't, the play head the engine hands hosted plugins is the place to
   look; the bug issue asks for a test either way.

### Can they become the Simple versions?

Yes. The **built-in delay and reverb** are the natural Simple Delay and Simple Reverb: few
controls, already in the effect panel, presets, the agent's effect list and automation. They need
the full division list, sync for every time (delay time, pre-delay, decay as an option), the
tempo read per block, and a few small additions (below). Keep their kind ids (`delay`, `reverb`)
and only *add* parameters, with defaults that sound the same as today, so existing songs don't
change. Show them as "Simple Delay" and "Simple Reverb".

**Echo and Chamber** are much closer to the Complex versions than to the simple ones: they
already have saturation, wow, diffusion, ducking, freeze, modulation and early reflections. They
are the natural starting point for Complex Delay and Complex Reverb, keeping their plugin ids so
songs that use them still load (decision for Paul: rename them, or keep "Echo" and "Chamber" as
the names of the complex ones).

## 2. What professional delays and reverbs offer

Products looked at, from vendor pages, manuals and reviews (December 2026; not tested by hand):

- **Delays:** FabFilter Timeless 3, Soundtoys EchoBoy, ValhallaDelay, Waves H-Delay, Eventide
  UltraTap and H3000 Band Delays, Ableton Live's Echo and Delay, FL Studio's Fruity Delay 3.
- **Reverbs:** FabFilter Pro-R 2, Valhalla VintageVerb, Supermassive and Room, Eventide
  Blackhole, LiquidSonics Seventh Heaven, Ableton Live's Hybrid Reverb, FL Studio's Fruity
  Reeverb 2.

What each is known for:

- **Timeless 3:** two delay lines (5 ms-5 s, host sync, panning), a choice of tape-like pitch
  glide or time-stretch when the time changes, six multimode filters, up to 16 taps, a feedback
  path with drive, lo-fi, diffusion, dynamics and pitch, and a modulation system (step LFOs, X/Y,
  envelopes, envelope followers, MIDI) that reaches almost every control.
- **EchoBoy:** 30 echo styles modelled on tape, analogue and digital units; single, dual and
  ping-pong; a rhythm editor of up to 16 taps with a loudness shape; groove, feel and accent so
  repeats swing, rush or drag; saturation amount and type, wobble and diffusion.
- **ValhallaDelay:** modes Tape, HiFi, BBD, Digital, Ghost (frequency shift and diffusion),
  Pitch and RevPitch (reverse); an Age control that adds each mode's dirt; diffusion amount and
  size; single, dual and ping-pong styles.
- **H-Delay:** up to 3.5 s, ms or tempo or tap tempo, ping-pong, an analogue character switch,
  a lo-fi (reduced sample rate) mode, infinite feedback, pitch modulation.
- **UltraTap and Band Delays:** up to 64 taps with spread, taper (fade of the taps), slurm
  (smearing), chop (a gating tremolo) and a ribbon that morphs between two whole settings; Band
  Delays has eight tempo-synced voices each with its own filter and resonance.
- **Live's Echo:** stereo, ping-pong, mid/side; time glide modes (repitch, fade, jump); filter;
  modulation with an envelope follower; a built-in reverb; noise and wobble; an input gate;
  ducking with threshold and release.
- **Fruity Delay 3:** an analogue-style delay whose synced time follows a changing project
  tempo, filtering and waveshaping distortion in the feedback, self-oscillation.
- **Pro-R 2:** one stepless Space control (room model and decay together), Vintage and Plate
  algorithms, a six-band decay-rate EQ (how long each frequency rings) plus a six-band post EQ,
  character, brightness and distance, impulse-response import, immersive formats.
- **VintageVerb:** 20 modes of early digital reverbs (concert hall, plate, room, chamber, random
  space...), colour modes by era, bass and high multipliers.
- **Supermassive:** huge delay-reverb hybrids (modes named after stars), warp, density and
  feedback, near-infinite tails; **ValhallaRoom:** realistic rooms with separate early and late
  sections and a crossover.
- **Blackhole:** "gravity" (decay and density together, reversed on the left), "kill" to cut
  the input and let the tail ring, infinite and freeze modes.
- **Seventh Heaven:** models of a classic studio hardware reverb: halls, plates, rooms and
  chambers with separate early reflections, decay by frequency band and modulation.
- **Hybrid Reverb:** a convolution and an algorithmic engine in series or parallel, its own EQ,
  vintage and bass-mono switches.
- **Fruity Reeverb 2:** tails up to 20 s and a TEMPO switch for a synced pre-delay.

Synced times are standard in every delay; in reverbs, a synced pre-delay is common, a decay or
gate in note lengths is rarer and valued for dance music.

### Feature matrix: delay

✓ = in that GrooveKit effect today, + = planned there. "Seen in" names products whose
documentation lists the feature.

| Feature | Seen in | Built-in delay | Echo | Simple Delay | Complex Delay |
|---|---|---|---|---|---|
| Synced time: straight, dotted, triplet | all | partial | ✓ (to 1/16T) | + full list | + full list |
| Free time in ms | all | ✓ (4 s) | ✓ (2 s) | ✓ | + up to 10 s or more |
| Follows tempo changes while playing | Fruity Delay 3 | rebuild only | ✓ (play head) | + | + |
| Separate left/right times, ratio | EchoBoy, Valhalla, Timeless | | ✓ | | ✓ |
| Ping-pong | all | ✓ | ✓ | ✓ | ✓ |
| Feedback with filters (low/high cut) | all | ✓ | ✓ | ✓ | + multimode filters, resonance |
| Feedback over 100% / self-oscillation (kept safe) | H-Delay, Fruity Delay 3 | | | | + |
| Tape, analogue (BBD), digital, lo-fi characters | EchoBoy, Valhalla, H-Delay, Timeless | | tape-like | | + modes |
| Saturation / drive in the loop | EchoBoy, Timeless, Fruity Delay 3 | | ✓ | | ✓ + type |
| Wow and flutter, modulation | all characterful ones | | ✓ | | ✓ + flutter, synced rate |
| Time change behaviour: glide (repitch), fade, jump | Live's Echo, Timeless | glide | glide | glide | + choice |
| Diffusion (smear into reverb) | Valhalla, EchoBoy, Timeless | | ✓ | | ✓ + size |
| Ducking under the input | Live's Echo, many | | ✓ | + | ✓ + release synced |
| Freeze / infinite hold | many (Blackhole-style infinite modes) | | ✓ | | ✓ |
| Multi-tap with per-tap level, pan, filter | Timeless (16), EchoBoy (16), UltraTap (64) | | | | + |
| Groove / swing / feel of the repeats | EchoBoy | | | | + |
| Pitch shift / reverse in the loop | Valhalla, Timeless | | | | + |
| Stereo width / mid-side | Live's Echo, all | ✓ | ✓ | ✓ | ✓ + M/S |
| Input gate | Live's Echo | | | | + |
| Built-in LFOs / envelope followers routable to controls | Timeless | | | | + (or GrooveKit's automation) |
| Tap tempo | H-Delay | | | | not needed: GrooveKit has the song's tempo |
| Morph between two settings | UltraTap, Blackhole | | X/Y pad | | X/Y pad ✓ |

### Feature matrix: reverb

| Feature | Seen in | Built-in reverb | Chamber | Simple Reverb | Complex Reverb |
|---|---|---|---|---|---|
| Algorithms: room, hall, plate, chamber | all | presets only | presets only | + type choice | + algorithms |
| Shimmer (pitch-shifted feedback) | ValhallaShimmer and others | | | | + |
| Non-realistic / huge (delay-reverb hybrids) | Supermassive, Blackhole | | ✓ (endless washes) | | + mode |
| Pre-delay in ms | all | ✓ | ✓ | ✓ | ✓ |
| Pre-delay synced to the tempo | Fruity Reeverb 2 and others | | | + | + |
| Decay time | all | ✓ | ✓ | ✓ | ✓ |
| Decay in note lengths (tail fits a beat or bar) | rare | | | + option | + |
| Size | all | ✓ | ✓ | ✓ | ✓ |
| Damping (highs die sooner) | all | ✓ | ✓ | ✓ | ✓ |
| Decay by frequency (low and high multipliers, decay EQ) | Pro-R 2, VintageVerb | | | | + |
| EQ on the tail (low/high cut, more bands) | all | low cut | low/high cut | ✓ low and high cut | + parametric |
| Diffusion / density | all | ✓ | ✓ | ✓ | ✓ |
| Modulation of the tail (rate, depth) | all modern | | ✓ | | ✓ + synced rate |
| Early reflections and late tail, balance | ValhallaRoom | | ✓ (amount) | | + separate level, size, shape |
| Ducking under the input | many | | ✓ | + | ✓ + release synced |
| Freeze / infinite | Blackhole, Supermassive | | ✓ | | ✓ |
| Gate (gated reverb) with synced length | classic hardware | | | | + |
| Reverse reverb | Blackhole (gravity left) | | | | + |
| Stereo width | all | ✓ | ✓ | ✓ | ✓ |
| Vintage / lo-fi colour (early digital sound) | VintageVerb, Hybrid Reverb | | | | + |
| Impulse responses (convolution) | Pro-R 2, Hybrid Reverb | | | | later |

### What all four effects share

- **Musical divisions:** 1/1 to 1/64 straight, dotted (`.`) and triplet (`T`), plus 2, 4 and 8
  bars and free ms. Triplets get their counting name too, so "1/24" is 1/16 triplet, "1/12" 1/8
  triplet and "1/48" 1/32 triplet; the agent may use either. The complex ones add quintuplets
  and septuplets.
- **Time = division at the tempo where the block plays**, read every block from the Edit's tempo
  sequence (not stored at start), so a tempo change, and later tempo changes on the timeline
  (#38), are followed at once. A changed time glides (tape) by default; the complex delay also
  offers a crossfade or a jump.
- **Long enough buffers:** delays big enough for the longest division at the slowest tempo
  GrooveKit allows, or a clear cap that the parameter text shows.
- **Everything automatable and in reach of the agent:** every parameter, divisions by name, with
  the effect's described ranges and a time readout in ms at the current tempo.

## 3. Work plan

Epic "Time-based effects: delay and reverb" (label `epic`), with six issues (label `feature`
or `bug`, and a roadmap label):

1. **Delay and reverb timing doesn't follow the song's tempo** (`bug`, `roadmap/v1`): fix
   points 1 to 5 above in the built-in effects and Echo, with tests.
2. **Simple Delay** (`feature`, `roadmap/v1`): the built-in delay grown into an easy delay.
3. **Simple Reverb** (`feature`, `roadmap/v1`): the built-in reverb grown into an easy reverb.
4. **Complex Delay** (`feature`, `roadmap/later`): the professional delay, from Echo.
5. **Complex Reverb** (`feature`, `roadmap/later`): the professional reverb, from Chamber.
6. **Agent control and automation for the delays and reverbs** (`feature`, `roadmap/v1`).

The full texts with acceptance criteria are in `docs/time-based-effects-issues.md` until they are filed.

## Sources

Vendor pages, manuals and reviews read in December 2026:

- https://www.musicradar.com/news/fabfilter-releases-version-3-of-its-timeless-delay-plugin-and-its-about-time-too
- https://musictech.com/reviews/plug-ins/fabfilter-timeless-3-review/
- https://www.soundtoys.com/echoboy/ and https://www.soundonsound.com/reviews/sound-toys-echoboy
- https://valhalladsp.com/2019/04/16/valhalladelay-the-mode-control and https://www.soundonsound.com/reviews/valhalla-delay
- https://www.waves.com/h-delay
- https://www.soundonsound.com/reviews/eventide-ultratap-delay and https://www.eventideaudio.com/?p=91532 (H3000 Band Delays)
- https://www.ableton.com/en/packs/echo/ and https://www.ableton.com/en/packs/hybrid-reverb/
- https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/Fruity%20Delay%203.htm
- https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/Fruity%20Reeverb%202.htm
- https://www.fabfilter.com/help/pro-r and https://www.fabfilter.com/products/pro-r
- https://valhalladsp.com/2023/02/10/valhallavintageverb-the-modes/ and https://valhalladsp.com/2020/05/07/valhallasupermassive-the-modes/
- https://www.soundonsound.com/reviews/eventide-blackhole
