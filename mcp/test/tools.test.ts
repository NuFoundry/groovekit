// End to end: a real engine process, the MCP tools, and an in-memory MCP client.
// Needs a built engine: GROOVEKIT_ENGINE, or build/dev/engine/groovekit-engine.

import { spawn, type ChildProcess } from "node:child_process";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { InMemoryTransport } from "@modelcontextprotocol/sdk/inMemory.js";
import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { applyPatch, EngineClient } from "../src/engine.ts";
import { fileReference } from "../src/reference-files.ts";
import { GroupTracker, instructions, registerTools } from "../src/tools.ts";
import { bounded } from "../src/tools/shared.ts";

const repo = resolve(import.meta.dirname, "..", "..");
const enginePath = process.env.GROOVEKIT_ENGINE ?? join(repo, "build", "dev", "engine", "groovekit-engine");
const fixtures = join(repo, "tests", "fixtures", "samples");

describe("applyPatch", () => {
  it("handles add, remove and replace in objects and arrays", () => {
    const doc: any = { a: [1, 2], b: { "x/y": 1 } };
    applyPatch(doc, [
      { op: "add", path: "/a/1", value: 9 },
      { op: "add", path: "/a/-", value: 3 },
      { op: "remove", path: "/a/0" },
      { op: "replace", path: "/b/x~1y", value: 2 },
      { op: "add", path: "/c", value: true },
    ]);
    expect(doc).toEqual({ a: [9, 2, 3], b: { "x/y": 2 }, c: true });
  });
});

describe("GroupTracker", () => {
  it("starts a new group after a pause or a reset", () => {
    let now = 0;
    const groups = new GroupTracker(() => now);
    const first = groups.next();
    now = 60_000;
    expect(groups.next()).toBe(first);
    now = 200_000;
    const second = groups.next();
    expect(second).not.toBe(first);
    groups.reset();
    expect(groups.next()).not.toBe(second);
  });
});

describe.skipIf(!existsSync(enginePath))("MCP tools against a running engine", () => {
  const port = 7900 + Math.floor(Math.random() * 90);
  const project = mkdtempSync(join(tmpdir(), "groovekit-mcp-"));
  let engineProcess: ChildProcess;
  let engine: EngineClient;
  let client: Client;

  const call = async (name: string, args: Record<string, unknown> = {}) => {
    const result: any = await client.callTool({ name, arguments: args });
    const text = result.content[0].text as string;
    return { error: result.isError ? text : undefined, value: result.isError ? undefined : JSON.parse(text) };
  };

  beforeAll(async () => {
    // App data, references, guides and caches in the test's own folder: picks write verdicts.
    const env = { ...process.env, GROOVEKIT_APP_DATA: join(project, "app"), GROOVEKIT_REFERENCES: join(project, "references"),
                  GROOVEKIT_GUIDES: join(project, "guides"), GROOVEKIT_CACHE_DIR: join(project, "cache") };
    engineProcess = spawn(enginePath, ["serve", project, "--port", String(port), "--library", join(project, "library.json"), "--no-audio", "1"], { stdio: ["ignore", "ignore", "pipe"], env });
    engine = new EngineClient(`ws://127.0.0.1:${port}`);

    // What the engine says and how it ends, for when it doesn't come up.
    let said = "";
    let ended: string | undefined;
    engineProcess.stderr?.on("data", (chunk) => (said = (said + chunk).slice(-4000)));
    engineProcess.on("error", (e) => (ended = `couldn't be started: ${e.message}`));
    engineProcess.on("exit", (code, signal) => (ended = `ended with ${signal ?? `code ${code}`}`));

    let connected = false;
    for (let i = 0; i < 100 && !connected && ended === undefined; i++) {
      try {
        await engine.connect();
        connected = true;
      } catch {
        await new Promise((r) => setTimeout(r, 100));
      }
    }
    if (!connected) throw new Error(`The engine ${ended ?? "didn't answer on its port"}${said ? `:\n${said}` : ""}`);

    const server = new McpServer({ name: "groovekit", version: "test" }, { instructions });
    registerTools(server, engine, fileReference);
    const [clientTransport, serverTransport] = InMemoryTransport.createLinkedPair();
    await server.connect(serverTransport);
    client = new Client({ name: "test", version: "1" });
    await client.connect(clientTransport);
  }, 20_000);

  afterAll(() => {
    engine?.close();
    engineProcess?.kill("SIGTERM");
    // (Windows keeps the folder until the engine has let go of it.)
    rmSync(project, { recursive: true, force: true, maxRetries: 20, retryDelay: 100 });
  });

  it("lists the tools", async () => {
    const { tools } = await client.listTools();
    expect(tools.map((t) => t.name)).toEqual(
      expect.arrayContaining(["get_summary", "edit_project", "render", "undo", "get_schema", "list_effects", "transport", "record"])
    );
  });

  it("builds a beat, renders it and undoes it", async () => {
    const edit = await call("edit_project", {
      label: "Four beeps",
      commands: [
        { type: "addChannel", channel: { id: "beep", instrument: { type: "sampler", layers: [{ id: "l", sample: join(fixtures, "beep.wav"), pitchTracking: false }] } } },
        { type: "addPattern", pattern: { id: "beat", notes: [0, 960, 1920, 2880].map((start) => ({ channel: "beep", start, length: 240, velocity: 127 })) } },
        { type: "updateRow", row: 0, changes: { name: "Drums" } },
        { type: "addClip", clip: { type: "pattern", id: "c1", row: 0, start: 0, length: 3840, pattern: "beat" } },
      ],
    });
    expect(edit.error).toBeUndefined();
    expect(edit.value.label).toBe("Four beeps");

    // The new channel got its part's slot, in the same undo step.
    expect(edit.value.slots[0]).toMatchObject({ channel: "beep", part: "synth", insert: "beep" });

    const summary = await call("get_summary");
    expect(summary.value.lengthBars).toBe(1);
    // Beside the empty Pattern 1 a new song starts with.
    expect(summary.value.patterns.find((p: { id: string }) => p.id === "beat").notesPerChannel).toEqual({ beep: 4 });

    // The mirror follows the engine through patch notifications.
    expect(engine.document?.channels.map((c) => c.id)).toEqual(["beep"]);

    const render = await call("render", { endBar: 2 });
    // On the beat (the slot's filters shift it by a fraction of a millisecond).
    const onsets = render.value.analysis.onsets as number[];
    expect(onsets).toHaveLength(4);
    onsets.forEach((t, i) => expect(Math.abs(t - i * 0.5)).toBeLessThan(0.002));
    expect(Math.abs(render.value.analysis.peakDb + 6)).toBeLessThan(1.5);  // the beep, through its slot

    const undo = await call("undo");
    expect(undo.value.head).toBeNull();
    expect((await call("get_project", { path: "/channels" })).value).toEqual([]);
  });

  it("asks once more after none of them, then goes on without the part; Other brings the user's note; a closed window ends it", async () => {
    const candidates = [{ path: join(fixtures, "hat.wav") }, { path: join(fixtures, "snare.wav") }];

    // The user answers in the pick window.
    const answer = async (choice: number, note?: string, more?: boolean, closed?: boolean) => {
      for (let i = 0; i < 50; i++) {
        const { offers } = (await engine.call("picks.list")) as { offers: { id: number }[] };
        if (offers.length) return engine.call("picks.choose", { id: offers[0].id, choice, ...(note ? { note } : {}), ...(more ? { more } : {}), ...(closed ? { closed } : {}) });
        await new Promise((r) => setTimeout(r, 100));
      }
    };

    let [r] = await Promise.all([call("offer_choice", { title: "Which hats?", candidates }), answer(-1)]);
    expect(r.value.chosen).toBe("none of them");
    expect(r.value.next).toContain("again: true");

    [r] = await Promise.all([call("offer_choice", { title: "Which hats?", candidates, again: true }), answer(-1)]);
    expect(r.value.next).toContain("go on without this part");

    [r] = await Promise.all([call("offer_choice", { title: "Which hats?", candidates }), answer(-1, "only hat loops")]);
    expect(r.value).toMatchObject({ chosen: "other", note: "only hat loops" });

    // Another round asks for as many again, counting what's been shown for the part.
    [r] = await Promise.all([call("offer_choice", { title: "Which hats?", candidates, part: "hats" }), answer(-1, undefined, true)]);
    expect(r.value).toMatchObject({ chosen: "another round", shown: 2 });
    expect(r.value.next).toContain("2 more");
    [r] = await Promise.all([call("offer_choice", { title: "Which hats?", candidates, part: "hats", again: true }), answer(-1, undefined, true)]);
    expect(r.value.shown).toBe(4);

    // The window closed without a choice: on without the part, no more offers for it.
    [r] = await Promise.all([call("offer_choice", { title: "Which hats?", candidates, part: "hats" }), answer(-1, undefined, false, true)]);
    expect(r.value.chosen).toBe("closed");
    expect(r.value.next).toContain("go on without it");
  }, 40_000);

  it("sets the delay and reverb in note values by name, reads their times back, automates them and renders on the note", async () => {
    const delay = { type: "builtin", id: "d", kind: "delay", mix: 1, params: { note: "1/8.", feedback: 0, lowCut: 20, highCut: 20000 } };
    const reverb = { type: "builtin", id: "r", kind: "reverb", mix: 0.2, params: { type: "plate", preDelayNote: "1/32", decayNote: "1 bar" } };
    const edit = await call("edit_project", {
      commands: [
        { type: "addChannel", channel: { id: "blip", instrument: { type: "sampler", layers: [{ id: "l", sample: join(fixtures, "beep.wav"), pitchTracking: false }] } } },
        { type: "addPattern", pattern: { id: "one", notes: [{ channel: "blip", start: 0, length: 240, velocity: 127 }] } },
        { type: "addClip", clip: { type: "pattern", id: "b1", row: 0, start: 0, length: 3840, pattern: "one" } },
        { type: "addEffect", insert: "master", effect: delay },
        { type: "addInsert", insert: { id: "space", effects: [reverb] } },
        { type: "addClip", clip: { type: "automation", id: "fb", row: 1, start: 0, length: 3840,
          target: { scope: "effect", insert: "master", effect: "d", param: "feedback" }, points: [{ time: 0, value: 0 }, { time: 3840, value: 0 }] } },
      ],
    });
    expect(edit.error).toBeUndefined();

    // Stored as the index the name stands for; read back in ms at the song's tempo.
    expect((await call("get_project", { path: "/mixer/inserts/0/effects/0/params/note" })).value).toBe(18);
    const inserts = (await call("get_summary")).value.mixer;
    expect(inserts[0].effects[0].times).toEqual({ note: "1/8.", delayMs: 375 });
    expect(inserts.find((i: { id: string }) => i.id === "space").effects[0].times).toEqual({ preDelayNote: "1/32", preDelayMs: 62.5, decayNote: "1/1", decayMs: 2000 });

    // A note by its counting name, and a name it doesn't have.
    expect((await call("edit_project", { commands: [{ type: "updateEffect", insert: "master", effect: "d", changes: { params: { note: "1/24" } } }] })).error).toBeUndefined();
    expect((await call("get_summary")).value.mixer[0].effects[0].times.note).toBe("1/16T");
    expect((await call("edit_project", { commands: [{ type: "updateEffect", insert: "master", effect: "d", changes: { params: { note: "16 bars" } } }] })).error).toContain("note");
    await call("edit_project", { commands: [{ type: "updateEffect", insert: "master", effect: "d", changes: { params: { note: "1/8 dotted" } } }] });

    // Only the repeat is heard: a dotted eighth after the beep at 120 BPM.
    const render = await call("render", { endBar: 2 });
    const onsets = render.value.analysis.onsets as number[];
    expect(Math.abs(onsets[0] - 0.375)).toBeLessThan(0.003);

    await call("undo", { steps: 3 });
  });

  it("reports command errors without changing anything", async () => {
    const result = await call("edit_project", { commands: [{ type: "updateChannel", channel: "ghost", changes: { volumeDb: -3 } }] });
    expect(result.error).toContain('no channel "ghost"');
  });

  it("indexes and searches a sample folder", async () => {
    await call("sample_library", { action: "addFolder", path: fixtures });

    for (let i = 0; i < 100; i++) {
      const status = await call("sample_library", { action: "status" });
      if (!status.value.progress.running && status.value.progress.samples > 0) break;
      await new Promise((r) => setTimeout(r, 100));
    }

    const kicks = await call("search_samples", { category: "kick" });
    expect(kicks.value.results.map((r: any) => r.path.split(/[\\/]/).pop())).toEqual(["kick.wav"]);

    const bass = await call("search_samples", { query: "bass" });
    expect(bass.value.results[0].rootKey).toBe(45);

    const described = await call("describe_sample", { path: bass.value.results[0].path });
    expect(described.value.features.pitch.key).toBe(45);
  });

  it("says what suggested sounds are ready, and why none are yet", async () => {
    // Off until the user (or the app) turns it on.
    const off = await call("suggested_sounds");
    expect(off.value).toMatchObject({ enabled: false, chosen: false, state: "off", lists: [] });

    // On, it waits for what it needs: here the listening models.
    const on = await engine.call("suggestions.configure", { enabled: true, choices: 3 });
    expect(on).toMatchObject({ enabled: true, chosen: true, choices: 3, state: "waiting" });
    expect(on.reason).toContain("hear the sample library");
    expect((await call("suggested_sounds", { part: "hats" })).value.lists).toEqual([]);
    expect((await call("suggested_sounds", { part: "bongos" })).error).toContain("part:");
    await engine.call("suggestions.configure", { enabled: false });
  });

  it("serves the schema and the effect catalogue", async () => {
    const schema = await client.callTool({ name: "get_schema", arguments: {} });
    expect((schema as any).content[0].text).toContain("export interface Channel");
    expect((await call("list_effects")).value.compressor.params.thresholdDb.unit).toBe("dB");
  });
});

describe("bounded", () => {
  it("cuts long arrays anywhere and says how to read on", () => {
    const notes = Array.from({ length: 5 }, (_, i) => ({ start: i }));
    const doc = { patterns: [{ id: "a", notes }], tempo: 128 };
    const cut = bounded(doc, "", 0, 2) as any;
    expect(cut.tempo).toBe(128);
    expect(cut.patterns[0].notes).toEqual([{ start: 0 }, { start: 1 }, { truncated: 3, next: "get_project path /patterns/0/notes offset 2" }]);
    expect(bounded(notes, "/patterns/0/notes", 3, 2)).toEqual([{ start: 3 }, { start: 4 }]);
  });
});
