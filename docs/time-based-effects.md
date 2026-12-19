# Time-based effects: delay and reverb

Research and plan for GrooveKit's delays and reverbs, December 2026: what they do today, why
their timing doesn't follow the song, what professional delays and reverbs offer, and the four
effects to build (Simple Delay, Simple Reverb, Complex Delay, Complex Reverb), every time
synced to the song's tempo. Section 4 says what has been built: Echo and Chamber as the complex
delay and reverb. Section 1 describes them as they were before.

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
songs that use them still load. Paul's decision (December 2026): every effect's name says what it
is, so they are shown as "Echo Delay" and "Chamber Reverb", and the simple ones plainly as "Delay"
and "Reverb".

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

## 4. Built: Echo Delay and Chamber Reverb, the complex delay and reverb

December 2026: Echo became the Complex Delay (#59) and Chamber the Complex Reverb (#60), and both
were then shown as Echo Delay and Chamber Reverb. Only the names hosts show changed (`NAME` in
their `CMakeLists.txt`): their bundles (`Echo.vst3`, `Chamber.vst3`), saved states, plugin codes and
parameter ids are as they were, and the engine finds a song's "VST3-Echo-…" or "VST3-Chamber-…"
plugin under the new name (`PluginCatalog::find`). Every parameter is
a plugin parameter, so it is automatable and set by name like any other (describe_plugin lists
them); presets are chosen by name.

### Shared pieces (`plugins/common`)

- `Dsp.h`: `noteValues()`, the plugins' list of note lengths, shortest first: 1/64 to 1/1 straight,
  dotted (`.`) and triplet (`T`), quintuplets (`Q`) and septuplets (`S`) for 1/16, 1/8 and 1/4,
  and 2, 4 and 8 bars (as long as the time signature makes a bar). `noteSeconds` gives a length at a
  tempo; `findNote` finds one by name (the older list's "2/1" is two bars). Indices are stored in
  songs, so the list only grows at its end. The engine's built-in effects use it too (section 5).
- `PitchShifter` (two crossfaded read heads; a ratio of -1 reverses), `Bell` (peaking biquad),
  `Allpass::processExact` (a true all-pass, safe inside a feedback loop; `process` lifts some
  frequencies a little and stays as it was for the sounds that use it) and `flush` (no denormals in
  feedback paths).
- `PresetProcessor::alias`: a parameter kept for old songs passes its value on to the one that
  replaced it, when it is set and when an older saved state is loaded.
- The effect window has pages (tabs) when there are more controls than fit, and captions over its
  drop-downs.

### Echo (`plugins/echo`)

Both delay lines hold 20 s; a synced time longer than that (eight bars below 96 BPM) is held at 20 s.
The tempo and time signature are read from the host every block, and the settings worked out again
every 32 samples, so the LFOs move smoothly and a tempo change is followed at once. A synced delay
starts on its time (no glide in from the default when playback starts).

| Parameter (name) | Range, default | What it does |
|---|---|---|
| Routing | Stereo, Ping-pong, Dual, Mid/side; Stereo | Mid/side delays the middle and the sides on their own lines |
| Sync, Note | on; 30 note lengths, 1/8. | Synced time |
| Delay time | 1 ms-10 s, 375 ms | Free time (Sync off) |
| Link, Right note, Right time | on; 1/8.; 375 ms | Off: the right (or side) line has its own time |
| Right ratio | 25-200%, 100% | Linked, in Dual and Mid/side: the right time as a share of the left |
| Time change | Glide, Crossfade, Jump; Glide | What a changed time does: repitch, a 50 ms crossfade, or a jump |
| Feedback level | 0-120%, 45% | Over 100% it sings; a soft limiter in the loop keeps it under 0 dBFS |
| Crossfeed | 0-100%, 0 | Stereo: each side feeding the other |
| Character, Age | Digital, Tape, Analogue, Lo-fi; Digital; 0-100%, 30% | Tape: highs wear off, leaning saturation, hiss, more wow and flutter. Analogue (bucket brigade): darker, squeezed, noise breathing with the signal. Lo-fi: lower rate and fewer bits. Age sets how much |
| Wow, Wow rate, Wow sync, Wow note, Flutter | 15%, 0.5 Hz, off, 1/1, 0 | Slow and fast pitch movement of the repeats |
| Filter, Low cut, High cut, Resonance | Gentle (6 dB) or Resonant (12 dB); 120 Hz; 6 kHz; 30% | Filters in the loop (a band between the two cuts) |
| Bell freq, Bell gain | 1 kHz; -18 to +18 dB, 0 | A bell in the loop |
| Saturation, Drive | 20%; Soft, Hard, Tube, Fold | Drive in the loop and its curve |
| Diffusion, Diffusion size | 0; 50% | Smear of the repeats; size moves its lengths over two octaves |
| Pitch, Reverse | -12 to +12 semitones, 0; off | Pitch shift in the loop; repeats played backwards in windows as long as the delay (up to 4 s) |
| Taps, Tap note, Groove, Feel, Taper, Spread | off (2-16); 1/16; 0; 0; 50%; 50% | Multi-tap: the repeats are taps a tap note apart, the pattern going round with the feedback; groove swings every other tap, feel rushes or drags them, taper fades them, spread pans them apart |
| Tap 1-16 level, pan, tone | 100%; centre; 20 kHz | Each tap's own level, pan and low-pass |
| LFO 1-2 rate, sync, note, shape, target, depth | 0.5 Hz; off; 1/1; Sine...Drift; None; 0 | Two LFOs (free, or synced and locked to the song's beats while it plays) moving Time, Feedback, Low cut, High cut, Saturation, Wow, Diffusion, Pitch, Crossfeed, Width or Mix |
| Duck, Duck threshold, Duck release, Duck sync, Duck note | 0; off; 200 ms; off; 1/8 | The repeats duck under the input |
| Input gate | off (-80 dB) to 0 dB | Only what's louder goes into the delay |
| Width, Freeze, Mix, Pad X, Pad Y | as before | |

Kept for older songs, passing their values on: Mode (to Routing), Division (to Note, by name),
Time (to Delay time) and Feedback (to Feedback level), with their old names and ranges, so songs
setting them by name sound as they did. 56 presets: the 35 before, moved to the new controls,
and tape, analogue, lo-fi, multi-tap, reverse, pitch, mid/side, gated, filtered and ducked ones.

### Chamber (`plugins/chamber`)

Every new parameter's default leaves the sound as it was. Pre-delay holds up to 2 s.

| Parameter (name) | Range, default | What it does |
|---|---|---|
| Algorithm | Chamber, Room, Hall, Plate, Vintage, Shimmer, Huge; Chamber | The network's character: line lengths, reflections, smear, movement, density; Vintage narrows the band and goes to a lower rate and 12 bits; Shimmer pitches the tail and feeds it back; Huge is two and a half times as long |
| Pre-delay sync, Pre-delay note | off; 1/32 | Pre-delay in note lengths |
| Decay sync, Decay note | off; 1/2 | The tail falls 60 dB within the note |
| Density | 0 | All-passes inside the loop: a denser tail sooner |
| Early size, Early shape, Late level | 50%; 50% (as before; lower falls faster, higher builds up); 100% | Early reflections and the late tail apart; with Early reflections, the balance between them |
| Low decay, Low crossover, High decay, High crossover | 1x, 250 Hz, 1x, 4 kHz | Decay by frequency: the lows and highs ring for these multiples of the decay |
| Bell 1/2 freq and gain | 400 Hz and 3 kHz, 0 dB | EQ on the tail, with Low cut and High cut |
| Mod sync, Mod note | off; 1/1 | Modulation rate in note lengths |
| Duck release, Duck sync, Duck note | 250 ms; off; 1/8 | Ducking's release, in ms or synced |
| Gate, Gate threshold, Gate length, Length sync, Length note | off; -30 dB; 400 ms; off; 1/4 | Gated reverb: open while the input is loud and for the length after, then shut in 10 ms |
| Reverse | off | The tail reversed in windows of the gate length |
| Mono bass | off (0) to 500 Hz | The tail's sides lose what's under it |
| Shimmer, Shimmer interval | 50%; Octave up, Fifth up, Octave and fifth, Octave down | The Shimmer algorithm's amount and interval |

52 presets: the 32 before, and one per algorithm, drum rooms, synced and gated snares, vocal
halls and plates, synced pre-delays and tails, shimmer pads, a reverse swell.

### Tests and CPU

`engine/tests/TimeEffectTests.cpp`: note lengths; Echo's first repeat on 1/8., 1/16T, 1/8Q and
1/4S at 90 and 140 BPM (within two samples, in the DSP and rendered in a song by name); feedback,
freeze, self-oscillation under 0 dBFS, tempo changes in each time-change mode, ping-pong and
mid/side, taps with and without groove, the input gate, mix 0 passing the input untouched, sample
rates from 44.1 to 192 kHz, and no NaN, infinity or denormal (without flush-to-zero) for any
character, routing and drive; Chamber's decay (60 dB in the decay time), pre-delay on its note,
every algorithm dying away, freeze, decay by frequency, gate, mono bass, mix 0 and the same
stress test; every preset of both played through the real plugins, unique parameter names and
sensible ranges; old songs: the older controls by name in a rendered song, an older saved state,
and the output at old settings matching the earlier code's (measured with it before the change).

CPU on an Apple silicon Mac, one stereo instance at 48 kHz (the DSP alone, optimised; the hidden
test `[.cpu]` measures it): Echo at its defaults about 0.5% of a core, with tape, flutter, smear,
pitch and 16 filtered taps about 1.8%; Chamber at its defaults about 0.9%, Shimmer with density,
decay by frequency, both bells, mono bass and reverse about 1%.

Not done here: a listening test for metallic ringing at long decays (#60); clicks when an
algorithm, character, routing or drive curve is switched while playing (they change at once).
Section 5 covers the rest.

## 5. Built: the shared pieces, Delay and Reverb, and the agent

December 2026: #53, #54, #55, #57, #58 and #56. The built-in delay and reverb keep their kinds
(`delay`, `reverb`) and are shown as Delay and Reverb.

### Shared (`plugins/common/Dsp.h`)

- `noteValues()` is the one list of note values (the engine's effects use it now). `parseNote`
  reads any way of writing one: the name ("1/8.", "1/16T", "2 bars"), a tuplet's counting name
  (1/n: "1/24" is 1/16T, "1/12" 1/8T, "1/48" 1/32T, "1/20" 1/16Q), words ("1/8 dotted",
  "1/16 triplet", "1 bar"), "n/1" for n bars. `countingName` gives a tuplet's. The older 15-entry
  `divisions()` that Sextet and Echo's first "Division" keep takes its lengths from the list.
- Index rule: songs store indices, so the list only grows at its end; a note parameter's choices
  are "off" and then the list's first `timeNoteCount` (1/64 to 8 bars), its value the index plus
  one.
- Buffer rule: `maxDelaySeconds` is 20 s, so every note up to a bar fits at the slowest tempo
  (20 BPM: a bar is 12 s), two bars from 24 BPM, eight bars from 96 BPM; longer synced times are
  held at 20 s and the parameter descriptions say so. `syncedSeconds` gives a time (a note at a
  tempo, or free) within it.
- `DelayTime`: a delay time that starts on its value (and jumps there when playback starts or
  seeks) and glides to a new one (80 ms, tape-like repitch), in doubles so it arrives exactly.
  Echo keeps its own glide, crossfade and jump modes.
- `hostPosition`: the play head read every block (tempo, bar length, position) that Echo and
  Chamber share. The engine's effects read the Edit's tempo sequence where each block plays
  (`EffectPlugin::blockTiming`), and the sampler's synced LFOs now do too.

### Delay (kind `delay`)

| Parameter | Range, default | What it does |
|---|---|---|
| `note` | off, 1/64T ... 8 bars; 1/8. | The time as a note value at the tempo where the block plays; off uses `timeMs`. Was `sync` (12 choices): songs, their automation and user presets are moved on load (`model::upgradeBuiltinParams`) |
| `timeMs` | 1-4000 ms, 250 | Free time |
| `feedback`, `pingPong`, `lowCut`, `highCut`, `width` | as before | |
| `duck` | 0-100%, 0 | The repeats duck under the input (5 ms attack, 250 ms release) |

Ten presets: the five before (moved to `note`) and 1/16 triplet, 1/8 triplet bounce, Dub throw,
Ducked 1/8 dotted, Half-bar wash.

### Reverb (kind `reverb`)

| Parameter | Range, default | What it does |
|---|---|---|
| `type` | hall, room, plate, chamber; hall | Hall is the network as it was. Room: lines at 55%, strong early reflections. Plate: lines at 45%, longer input smear, diffusion at least 85%, no reflections. Chamber: lines at 75%, lighter reflections |
| `highCut` | 1-20 kHz, 20 kHz (off) | Low-pass on the tail |
| `preDelayNote` | off, 1/64T ... 8 bars; off | Pre-delay as a note value (held at 2 s); off uses `preDelayMs` |
| `decayNote` | off ...; off | The tail falls 60 dB within the note; off uses `decay` |
| `duck` | 0-100%, 0 | The tail ducks under the input |

Twelve presets: the five before and Room, Chamber, Snare plate, Vocal hall, Synced 1/16
pre-delay, Tail of a bar, Ducked plate.

### Agent

Commands (`execute`, so `edit_project`) take choice parameters of built-in effects by name:
`effects::resolveNamedParams` turns "1/8.", "1/24", "2 bars", "plate", "on" into indices in
addEffect, addInsert and updateEffect, and refuses names that aren't a choice (or notes longer
than offered). `get_summary` gives each delay's and reverb's `times` in ms at the song's tempo,
with their notes by name (and `...Held` when a time is held at its longest). The agent's
instructions say when to take the simple or the complex ones. Every parameter is automatable.

### Tests

`engine/tests/DelayReverbTests.cpp`: parsing of every note name and counting name, seconds at
60, 90, 120 and 140 BPM, the buffer rule, the glide; the Delay's first repeat on 1/8., 1/16T, 1/4
and 1/2. at 90 and 140 BPM (within two samples, from the first block) and in a rendered song with
its note given by name; the Delay and Echo following a tempo change in a rendered song (Echo
through the host's play head); ducking; sample rates 44.1 to 192 kHz; no click when the note
changes; the output at old settings matching the earlier code's for both effects; the Reverb's
synced pre-delay and decay at two tempos, every type dying away, ducking and high cut; no NaN,
infinity or denormal at any setting; every parameter automatable, presets, bypass, times read
back, names resolved; an old song with `sync` and its automation and an old user preset.
`mcp/test/tools.test.ts`: the agent inserts both, sets notes by name, reads the times back,
automates a parameter and renders the repeat on its note.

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
