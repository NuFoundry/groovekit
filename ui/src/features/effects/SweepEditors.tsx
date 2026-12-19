// The Simple Phaser's and Simple Flanger's windows: what the sweep does to the sound over
// frequency, moving with it, and the sweep itself against the beat grid when it is synced.

import { useEngine } from "@/state/engine";
import { useCatalogue } from "@/lib/catalogue";
import { Knobs, useParams, type EditorProps } from "./editors";
import { font, useCanvas, useGlide } from "./live";

const H = 210, RESPONSE = 150;
const LO = 20, HI = 20000, TOP_DB = 12, FLOOR_DB = -30;
const SR = 48000;

/** Note lengths in beats (quarter notes), by name, as the engine has them (gkp::dsp::noteValues). */
function noteBeats(name: string, beatsPerBar = 4) {
  const bars = name.match(/^(\d+) bars?$/);
  if (bars) return Number(bars[1]) * beatsPerBar;
  const m = name.match(/^1\/(\d+)([.TQS]?)$/);
  if (!m) return 4;
  const straight = 4 / Number(m[1]);
  return { ".": straight * 1.5, T: (straight * 2) / 3, Q: (straight * 4) / 5, S: (straight * 4) / 7 }[m[2]] ?? straight;
}

/** The engine's level match (effects::PhaserCore::levelMatch). */
function levelMatch(f: number) {
  f = Math.max(-0.99, Math.min(0.99, f));
  const f2 = f * f, average = Math.sqrt((1 - f2) / (2 - f2));
  const peak = 1 / Math.max((2 - f) / (1 - f), Math.abs(f) / (1 + f));
  const lean = 0.25 + 0.75 * f2 * f2;
  return Math.pow(average, 1 - lean) * Math.pow(peak, lean);
}

type Complex = [number, number];
const mul = (a: Complex, b: Complex): Complex => [a[0] * b[0] - a[1] * b[1], a[0] * b[1] + a[1] * b[0]];
const div = (a: Complex, b: Complex): Complex => { const d = b[0] * b[0] + b[1] * b[1]; return [(a[0] * b[0] + a[1] * b[1]) / d, (a[1] * b[0] - a[0] * b[1]) / d]; };
const delay = (w: number, samples: number): Complex => [Math.cos(w * samples), -Math.sin(w * samples)];

/** The phaser's gain at a frequency: input plus a cascade of all-passes at one corner, fed back. */
function phaserGain(hz: number, corner: number, stages: number, feedback: number) {
  const w = (2 * Math.PI * hz) / SR, g = Math.tan((Math.PI * Math.min(corner, SR * 0.49)) / SR), a = (g - 1) / (g + 1);
  const z1 = delay(w, 1);
  let ap: Complex = [1, 0];
  const stage = div([a + z1[0], z1[1]], [1 + a * z1[0], a * z1[1]]);
  for (let i = 0; i < stages; i++) ap = mul(ap, stage);
  const loop = mul(mul(z1, ap), [feedback, 0]);
  const wet = div(ap, [1 - loop[0], -loop[1]]);
  return Math.hypot(1 + wet[0], wet[1]) * levelMatch(feedback);
}

/** The flanger's gain at a frequency: the dry plus the comb at a delay (ms, negative ahead of the dry). */
function flangerGain(hz: number, ms: number, feedback: number) {
  const w = (2 * Math.PI * hz) / SR, d = (ms * SR) / 1000;
  const loop = mul(delay(w, Math.max(1, Math.abs(d))), [feedback, 0]);
  const wet = div(delay(w, d), [1 - loop[0], -loop[1]]);
  return Math.hypot(1 + wet[0], wet[1]) * levelMatch(feedback);
}

/** The engine's flanger delay (effects::FlangerCore::delayAt). */
function flangerDelay(delayMs: number, depth: number, throughZero: boolean, position: number) {
  const top = Math.min(20, delayMs * Math.pow(2, depth));
  if (!throughZero) return Math.min(20, delayMs * Math.pow(2, depth * position));
  const ahead = Math.min(delayMs, 3);
  const w = depth > 0.001 ? (Math.pow(2, depth * position) - 1) / (Math.pow(2, depth) - 1) : position;
  return -ahead + (top + ahead) * w;
}

/** The triangle both sweeps use, from the bottom at phase 0 (0 to 1). */
const triangle = (phase: number) => { const t = phase - Math.floor(phase); return t < 0.5 ? 2 * t : 2 - 2 * t; };

function SweepEditor({ props, kind }: { props: EditorProps; kind: "phaser" | "flanger" }) {
  const p = useParams(props);
  const catalogue = useCatalogue();
  const tempo = useEngine((s) => s.doc?.tempo ?? 120);
  const transport = useEngine((s) => s.transport);
  const glide = useGlide();
  const syncNames = catalogue?.[kind]?.params.sync?.choices ?? ["off"];
  const sync = Math.round(p("sync"));
  const note = sync > 0 ? syncNames[sync] : undefined;
  const cycleSeconds = note ? (noteBeats(note) * 60) / tempo : 1 / Math.max(0.01, p("rate"));

  const canvas = useCanvas((g, w, h, now, dt) => {
    // The song's time now (seconds), so the picture sweeps with the sound while it plays.
    const songSeconds = transport.playing ? transport.seconds + (transport.time ? (Date.now() - transport.time) / 1000 : 0) : now / 1000;
    const phase = note && transport.playing ? (songSeconds * tempo) / 60 / noteBeats(note) : songSeconds / cycleSeconds;
    const stereo = glide("s", p("stereo"), dt) / 360;
    const feedback = glide("f", kind === "phaser" ? p("feedback") : p("feedback") / 100, dt);
    const left = 12, right = w - 12, bottom = RESPONSE - 6;
    const x = (hz: number) => left + (Math.log(hz / LO) / Math.log(HI / LO)) * (right - left);
    const y = (gain: number) => {
      const d = Math.max(FLOOR_DB, Math.min(TOP_DB, 20 * Math.log10(Math.max(1e-6, gain))));
      return 8 + ((TOP_DB - d) / (TOP_DB - FLOOR_DB)) * (bottom - 8);
    };

    g.fillStyle = "#0b0b0e";
    g.fillRect(0, 0, w, h);
    font(g, 9);
    for (const hz of [100, 1000, 10000]) {
      g.fillStyle = "rgba(255,255,255,0.06)";
      g.fillRect(x(hz), 8, 1, bottom - 8);
      g.fillStyle = "rgba(255,255,255,0.3)";
      g.fillText(hz >= 1000 ? `${hz / 1000}k` : `${hz}`, x(hz) + 3, bottom - 2);
    }
    g.fillStyle = "rgba(255,255,255,0.1)";
    g.fillRect(left, y(1), right - left, 1);

    const gainAt = (hz: number, position: number) => {
      if (kind === "phaser") {
        const corner = glide("fr", p("frequency"), dt) * Math.pow(2, glide("d", p("depth"), dt) * position);
        return phaserGain(hz, corner, [2, 4, 6, 8, 12][Math.round(p("stages"))] ?? 4, feedback);
      }
      return flangerGain(hz, flangerDelay(glide("dm", p("delayMs"), dt), glide("d", p("depth"), dt), Math.round(p("throughZero")) === 1, position), feedback);
    };
    const curve = (position: number, color: string, width: number) => {
      g.beginPath();
      for (let i = 0; i <= 240; i++) {
        const hz = LO * Math.pow(HI / LO, i / 240);
        const px = x(hz), py = y(gainAt(hz, position));
        if (i) g.lineTo(px, py); else g.moveTo(px, py);
      }
      g.strokeStyle = color;
      g.lineWidth = width;
      g.stroke();
    };

    // Where the sweep goes (faint, its ends), and where each side is now.
    curve(0, "rgba(255,255,255,0.08)", 1);
    curve(1, "rgba(255,255,255,0.08)", 1);
    if (stereo > 0.001) curve(triangle(phase + stereo), "rgba(88,183,214,0.85)", 1.4);
    curve(triangle(phase), "#f2a33a", 1.8);

    // The sweep over two cycles, with the beats beneath when it is synced.
    const top = RESPONSE + 8, low = h - 8;
    const sx = (cycles: number) => left + (cycles / 2) * (right - left);
    if (note) {
      const beats = 2 * noteBeats(note);
      const step = beats > 32 ? 4 : 1;
      for (let b = 0; b <= beats; b += step) {
        g.fillStyle = b % 4 === 0 ? "rgba(242,163,58,0.35)" : "rgba(255,255,255,0.08)";
        g.fillRect(left + (b / beats) * (right - left), top, 1, low - top);
      }
    }
    g.beginPath();
    for (let i = 0; i <= 200; i++) {
      const c = (i / 200) * 2;
      const py = low - triangle(c) * (low - top);
      if (i) g.lineTo(sx(c), py); else g.moveTo(sx(c), py);
    }
    g.strokeStyle = "rgba(242,163,58,0.6)";
    g.lineWidth = 1.2;
    g.stroke();
    const at = phase - 2 * Math.floor(phase / 2);
    g.fillStyle = "#f2a33a";
    g.beginPath();
    g.arc(sx(at), low - triangle(at) * (low - top), 3.5, 0, 2 * Math.PI);
    g.fill();
    g.fillStyle = "rgba(255,255,255,0.45)";
    g.fillText(note ? `${note} · ${(cycleSeconds).toFixed(2)} s a sweep` : `${p("rate").toFixed(2)} Hz`, right - 120, top + 10);
  });

  const ids = kind === "phaser"
    ? ["rate", "sync", "depth", "frequency", "feedback", "stages", "stereo", "lowCut"]
    : ["rate", "sync", "delayMs", "depth", "feedback", "throughZero", "stereo", "lowCut"];

  return (
    <div className="flex flex-col gap-2">
      <div className="overflow-hidden rounded-md ring-1 ring-line">
        <canvas ref={canvas} className="block w-full" style={{ height: H }} />
      </div>
      <Knobs props={props} ids={ids} names={{ lowCut: "Low cut", delayMs: "Delay", throughZero: "Through zero" }} />
    </div>
  );
}

export function PhaserEditor(props: EditorProps) {
  return <SweepEditor props={props} kind="phaser" />;
}

export function FlangerEditor(props: EditorProps) {
  return <SweepEditor props={props} kind="flanger" />;
}
