import { useEffect, useState } from "react";
import { DropdownItem, DropdownLabel, DropdownSub } from "@/components/menu";
import { engine } from "@/state/engine";

export interface PluginInfo {
  uid: string;
  name: string;
  manufacturer: string;
  format: "VST3" | "AU";
  instrument: boolean;
  category?: string;
}

/** Scanned plugins, fetched when a menu needs them. */
export function usePlugins(instrument: boolean) {
  const [plugins, setPlugins] = useState<PluginInfo[] | null>(null);
  useEffect(() => {
    engine.call<{ plugins: PluginInfo[] }>("plugins.list", { instrument }).then((r) => setPlugins(r.plugins), () => setPlugins([]));
  }, [instrument]);
  return plugins;
}

/** GrooveKit's own instruments and effects, in the order the menus show them, with what each is for. */
export const OWN_PLUGINS: Record<string, string> = {
  Triad: "three-oscillator synth",
  Quartet: "FM chords and stabs",
  Sextet: "six-oscillator pads and basses",
  Kessel: "hard kicks with rumble",
  "Groove-8": "analogue rhythm machine, the booming one",
  "Groove-9": "rhythm machine, the punchy one",
  "Groove-3": "acid bass line synth with slides and accents",
  "Chamber Reverb": "rooms to endless washes",
  "Echo Delay": "tape and dub on the tempo",
  "Swirl Phaser": "from four stages to endless sweeps",
  "Reel Flanger": "through zero and tuned",
};

/** GrooveKit's own plugins that songs saved before have under an earlier name. */
const RENAMED: Record<string, string> = { Echo: "Echo Delay", Chamber: "Chamber Reverb" };

/** A plugin's name as shown now, for songs that saved one of GrooveKit's own under its earlier name. */
export function pluginName(plugin: { uid: string; name: string; manufacturer?: string }) {
  const now = RENAMED[plugin.name];
  return now && (plugin.manufacturer ?? "GrooveKit") === "GrooveKit" && plugin.uid.startsWith(`VST3-${plugin.name}-`) ? now : plugin.name;
}

/** The scanned plugins that are GrooveKit's own, in menu order. */
export function ownPlugins(plugins: PluginInfo[] | null) {
  return Object.keys(OWN_PLUGINS).map((name) => plugins?.find((p) => p.manufacturer === "GrooveKit" && p.name === name)).filter((p): p is PluginInfo => !!p);
}

export function PluginList({ instrument, onPick }: { instrument: boolean; onPick: (p: PluginInfo) => void }) {
  const plugins = usePlugins(instrument);
  if (plugins === null) return <DropdownLabel>Loading…</DropdownLabel>;
  if (plugins.length === 0) return <DropdownLabel>No plugins scanned yet (Settings → Plugins)</DropdownLabel>;

  const byMaker = new Map<string, PluginInfo[]>();
  for (const p of plugins) byMaker.set(p.manufacturer || "Other", [...(byMaker.get(p.manufacturer || "Other") ?? []), p]);

  return (
    <>
      {[...byMaker.entries()].sort(([a], [b]) => a.localeCompare(b)).map(([maker, list]) => (
        <DropdownSub key={maker} label={maker}>
          {list.map((p) => (
            <DropdownItem key={p.uid} onSelect={() => onPick(p)}>{p.name} <span className="text-2xs text-faint">{p.format}</span></DropdownItem>
          ))}
        </DropdownSub>
      ))}
    </>
  );
}
