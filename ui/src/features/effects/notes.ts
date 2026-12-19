// Note values as the engine has them (gkp::dsp::noteValues): their lengths, for pictures of
// synced times.

/** A note value's length in beats (quarter notes), by name: "1/8.", "1/16T", "2 bars". */
export function noteBeats(name: string, beatsPerBar = 4) {
  const bars = name.match(/^(\d+) bars?$/);
  if (bars) return Number(bars[1]) * beatsPerBar;
  const m = name.match(/^1\/(\d+)([.TQS]?)$/);
  if (!m) return 4;
  const straight = 4 / Number(m[1]);
  return { ".": straight * 1.5, T: (straight * 2) / 3, Q: (straight * 4) / 5, S: (straight * 4) / 7 }[m[2]] ?? straight;
}

/** A note parameter's time in seconds at a tempo: its choice (0 is off, then the note values), or
    `free` seconds when off. */
export function noteSeconds(choices: string[] | undefined, index: number, tempo: number, free: number, beatsPerBar = 4) {
  const name = index > 0 ? choices?.[index] : undefined;
  return name ? (noteBeats(name, beatsPerBar) * 60) / tempo : free;
}
