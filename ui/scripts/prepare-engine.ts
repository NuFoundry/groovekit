// Copies the engine build into src-tauri/binaries under the name Tauri bundles sidecars by:
// groovekit-engine-<target triple>, and GrooveKit's own plugins (Triad, Quartet, Sextet, Kessel, Groove-8, Groove-9, Chamber, Echo) into
// src-tauri/plugins, which the app carries in Resources/Plug-Ins. Uses the release build if
// there is one, else the debug build. On Windows, the Visual C++ runtime's libraries go into
// src-tauri/runtime, which the installer puts beside the app and the engine, so they start on a PC
// without that runtime installed.

import { execSync } from "node:child_process";
import { copyFileSync, cpSync, existsSync, mkdirSync, readdirSync, rmSync } from "node:fs";
import { basename, join, resolve } from "node:path";

const repo = resolve(import.meta.dirname, "..", "..");
const triple = execSync("rustc -vV").toString().match(/host: (\S+)/)![1];
const exe = process.platform === "win32" ? ".exe" : "";
const preset = ["release", "dev"].find((p) => existsSync(join(repo, "build", p, "engine", `groovekit-engine${exe}`)));
const source = preset && join(repo, "build", preset, "engine", `groovekit-engine${exe}`);

if (!source) {
  console.error("No engine build; run cmake --build --preset release (or dev) first.");
  process.exit(1);
}

const target = join(repo, "ui", "src-tauri", "binaries", `groovekit-engine-${triple}${exe}`);
mkdirSync(join(target, ".."), { recursive: true });
copyFileSync(source, target);
console.log(`Engine for the app: ${source}`);

// GrooveKit's own plugins, collected by the build into one folder.
const built = join(repo, "build", preset!, "plugins", "all");
const bundles = existsSync(built) ? readdirSync(built).filter((f) => f.endsWith(".vst3")) : [];
if (bundles.length === 0) {
  console.error(`No plugin builds in ${built}; build the engine target, which builds them too.`);
  process.exit(1);
}

const plugins = join(repo, "ui", "src-tauri", "plugins");
rmSync(plugins, { recursive: true, force: true });
mkdirSync(plugins, { recursive: true });
for (const bundle of bundles) cpSync(join(built, bundle), join(plugins, bundle), { recursive: true, verbatimSymlinks: true });
console.log(`Plugins for the app: ${bundles.join(", ")} from ${built}`);

// The Visual C++ runtime the app, the engine, the plugins and the listening runtime are linked to:
// the redistributable libraries of the compiler that built them, from its "x64 Native Tools"
// environment or the newest Visual Studio installed.
if (process.platform === "win32") {
  const redistFolders = () => {
    if (process.env.VCToolsRedistDir) return [process.env.VCToolsRedistDir];
    const vswhere = join(process.env["ProgramFiles(x86)"] ?? "C:\\Program Files (x86)", "Microsoft Visual Studio", "Installer", "vswhere.exe");
    if (!existsSync(vswhere)) return [];
    const studio = execSync(`"${vswhere}" -latest -products * -property installationPath`).toString().trim();
    const versions = join(studio, "VC", "Redist", "MSVC");
    if (!studio || !existsSync(versions)) return [];
    return readdirSync(versions).filter((v) => /^\d/.test(v)).sort((a, b) => b.localeCompare(a, undefined, { numeric: true })).map((v) => join(versions, v));
  };

  const libraries = redistFolders().flatMap((folder) => {
    const x64 = join(folder, "x64");
    const crt = existsSync(x64) ? readdirSync(x64).find((f) => /^Microsoft\.VC\d+\.CRT$/.test(f)) : undefined;
    return crt ? readdirSync(join(x64, crt)).filter((f) => f.toLowerCase().endsWith(".dll")).map((f) => join(x64, crt, f)) : [];
  });
  const found = libraries.filter((file, i) => libraries.findIndex((other) => basename(other) === basename(file)) === i);

  if (found.length === 0) {
    console.error("No Visual C++ runtime libraries found; run this from the x64 Native Tools prompt (it sets VCToolsRedistDir).");
    process.exit(1);
  }

  const runtime = join(repo, "ui", "src-tauri", "runtime");
  rmSync(runtime, { recursive: true, force: true });
  mkdirSync(runtime, { recursive: true });
  for (const file of found) copyFileSync(file, join(runtime, basename(file)));
  console.log(`Visual C++ runtime for the app: ${found.map((f) => basename(f)).join(", ")}`);
}
