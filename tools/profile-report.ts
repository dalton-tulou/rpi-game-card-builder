// Turns SD:/profile.txt from a PROFILE=1 kernel into a per-function report.
//
//   node tools/profile-report.ts /Volumes/GBPI/profile.txt [build/kernels/gb-auto-profile/kernel.elf]
//
// The ELF must come from the same build: make kernel leaves it next to the
// image, build/kernels/<variant>/kernel.elf (kernel7.elf, kernel7l.elf for the
// Pi 2/3 and 4). Functions and lines come from the DWARF debug info, so static
// and partially inlined functions are attributed correctly.

import { execFileSync } from "node:child_process";
import { existsSync, readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";

const [profilePath, elfPath = "build/kernels/gb-auto-profile/kernel.elf"] = process.argv.slice(2);
if (!profilePath) {
  console.error("usage: profile-report.ts <profile.txt> [kernel.elf]");
  process.exit(1);
}

// The Arm GNU Toolchain as the build finds it (config.mk): the Homebrew cask
// in /Applications, or the one make downloaded to .tools/, else PATH
function tool(name: string): string {
  const dirs: string[] = [];
  const apps = "/Applications/ArmGNUToolchain";
  if (existsSync(apps)) dirs.push(...readdirSync(apps).sort().reverse().map((v) => join(apps, v, "arm-none-eabi/bin")));
  const tools = fileURLToPath(new URL("../.tools", import.meta.url));
  if (existsSync(tools)) {
    dirs.push(...readdirSync(tools).filter((d) => d.startsWith("arm-gnu-toolchain-")).sort().reverse().map((d) => join(tools, d, "bin")));
  }
  for (const dir of dirs) {
    const candidate = join(dir, `arm-none-eabi-${name}`);
    if (existsSync(candidate)) return candidate;
  }
  return `arm-none-eabi-${name}`;
}

// Samples: "<hex address> <count>", plus "# ..." header lines
const header: string[] = [];
const samples: [number, number][] = [];
let total = 0;
for (const line of readFileSync(profilePath, "utf8").split("\n")) {
  if (line.startsWith("#")) {
    header.push(line);
  } else if (line.trim()) {
    const [addr, count] = line.split(" ");
    samples.push([parseInt(addr, 16), Number(count)]);
    total += Number(count);
  }
}

// addr2line -f prints two lines per address: function, then file:line
const out = execFileSync(
  tool("addr2line"),
  ["-f", "-C", "-e", elfPath, ...samples.map(([a]) => "0x" + a.toString(16))],
  { encoding: "utf8", maxBuffer: 64 << 20 },
).split("\n");

// This project's own sources: src/ of the repository, not a submodule or a
// patched copy (whatever the checkout's directory is called)
const isFrontend = (file: string) =>
  /\/src\//.test(file) && !file.includes("/external/") && !file.includes("/src/gngeo/");

const shorten = (path: string) =>
  (isFrontend(path) ? path.replace(/^.*?\/src\//, "src/") : path.replace(/^.*\/(libgambatte|circle-newlib|circle)\//, "$1/"))
    .replace(/ \(discriminator \d+\)/, "");

function area(file: string): string {
  if (file.includes("/libgambatte/")) return "gambatte core";
  if (file.includes("/gngeo/") && !file.includes("/src/neogeo/")) return "GnGeo core";
  if (file.includes("/lib/usb/")) return "Circle USB";
  if (file.includes("/lib/sound/")) return "Circle sound";
  if (file.includes("newlib")) return "newlib";
  if (file.includes("/circle/")) return "Circle other";
  if (isFrontend(file)) return "frontend";
  return "unknown";
}

const byFunc = new Map<string, { count: number; file: string }>();
const byArea = new Map<string, number>();
const byLine = new Map<string, number>();
samples.forEach(([, count], i) => {
  const func = out[2 * i] || "??";
  const where = out[2 * i + 1] || "??:0";
  const file = where.replace(/:[^:]*$/, "");

  const f = byFunc.get(func) ?? { count: 0, file };
  f.count += count;
  byFunc.set(func, f);

  const a = area(file);
  byArea.set(a, (byArea.get(a) ?? 0) + count);

  const l = shorten(where);
  byLine.set(l, (byLine.get(l) ?? 0) + count);
});

const pct = (n: number) => ((100 * n) / total).toFixed(1).padStart(5) + "%";
const sorted = <T>(m: Map<string, T>, key: (v: T) => number) => [...m].sort((x, y) => key(y[1]) - key(x[1]));

console.log(header.join("\n"));
console.log(`\n${total} samples in kernel code\n\nBy area:`);
for (const [a, n] of sorted(byArea, (n) => n)) console.log(`  ${pct(n)}  ${a}`);

console.log("\nTop functions:");
for (const [name, { count, file }] of sorted(byFunc, (v) => v.count).slice(0, 40)) {
  console.log(`  ${pct(count)}  ${name}  ${shorten(file)}`);
}

console.log("\nHottest lines:");
for (const [where, n] of sorted(byLine, (n) => n).slice(0, 30)) console.log(`  ${pct(n)}  ${where}`);

// ---------------------------------------------------------------------------
// Full breakdown: every sample in exactly one bucket, totalling 100%.
// Inlined helpers (read32, memcpy wrappers, ...) are charged to the outermost
// function they were inlined into, so polling loops land where they belong.
// ---------------------------------------------------------------------------

const inl = execFileSync(
  tool("addr2line"),
  ["-a", "-f", "-i", "-C", "-e", elfPath, ...samples.map(([a]) => "0x" + a.toString(16))],
  { encoding: "utf8", maxBuffer: 64 << 20 },
).split("\n");

// -a prints the address, then function/file pairs from innermost to outermost
const outer = new Map<number, { func: string; file: string }>();
{
  let addr = -1;
  for (let i = 0; i < inl.length; i++) {
    if (/^0x[0-9a-f]+$/.test(inl[i])) {
      addr = parseInt(inl[i], 16);
    } else if (addr >= 0 && inl[i] !== "") {
      outer.set(addr, { func: inl[i], file: (inl[i + 1] ?? "").replace(/:[^:]*$/, "") });
      i++;
    }
  }
}

function bucket(func: string, file: string): string {
  const core = /\/libgambatte\/(?:src\/)?(?:(mem|sound|video)\/)?([a-z0-9_]+)\.(?:cpp|h)$/.exec(file);
  if (core) {
    const unit: Record<string, string> = {
      sound: "sound (PSG)",
      video: "graphics (PPU)",
      ppu: "graphics (PPU)",
      cpu: "CPU",
      memory: "memory bus, DMA",
      mem: "cartridge, mapper, RTC",
      tima: "timers",
      interrupter: "interrupts",
      interruptrequester: "interrupts",
      gambatte: "main loop (runFor)",
    };
    return "gambatte: " + (unit[core[2]] ?? unit[core[1] ?? ""] ?? core[2]);
  }
  const gngeo = /\/gngeo\/(?:gngeo\/src\/|patched\/)?(?:(cyclone|drz80|ym2610)\/)?([A-Za-z0-9_]+)\.[cs]$/.exec(file);
  if (gngeo) {
    const unit: Record<string, string> = {
      cyclone: "68000 CPU (Cyclone)",
      drz80: "Z80 CPU (DrZ80)",
      ym2610: "sound (YM2610)",
      video: "graphics",
      video_arm: "graphics",
      memory: "memory bus",
      timer: "timers",
    };
    return "GnGeo: " + (unit[gngeo[1] ?? ""] ?? unit[gngeo[2]] ?? gngeo[2]);
  }
  if (/CBcmMailBox|CBcmFrameBuffer|CBcmPropertyTags/.test(func) || /bcm(mailbox|framebuffer|propertytags)/.test(file)) {
    return "idle: waiting for vsync";
  }
  if (/\/addon\/(SDCard|fatfs)\//.test(file) || /^f_|CEMMC|CMMC|CSDHost/.test(func)) return "SD card writes (log, profile)";
  if (/\/lib\/sound\//.test(file) || /dmachannel/.test(file)) return "Circle sound driver";
  if (/\/lib\/usb\//.test(file)) return "Circle USB";
  if (/(interrupt|timer|exceptionhandler|synchronize)\.cpp$/.test(file)) return "Circle interrupts, timer";
  if ((isFrontend(file) && /\/video\.cpp$/.test(file)) || func === "memcpy") return "frontend: picture copy";
  if (isFrontend(file)) return "frontend: other";
  if (/\/circle\//.test(file)) return "Circle other";
  if (/newlib/.test(file) || file === "??") return "C library (no debug info): " + func;
  return "unknown: " + func;
}

const outside = Number(/# outside (\d+)/.exec(header.join("\n"))?.[1] ?? 0);
const grand = total + outside;
const fps = Number(/# loop ([\d.]+) fps/.exec(header.join("\n"))?.[1] ?? 0);
const frameMs = fps > 0 ? 1000 / fps : 0;

const buckets = new Map<string, number>();
for (const [addr, count] of samples) {
  const o = outer.get(addr) ?? { func: "??", file: "??" };
  const b = bucket(o.func, o.file);
  buckets.set(b, (buckets.get(b) ?? 0) + count);
}
if (outside) buckets.set("outside kernel code", outside);

console.log(`\nFull breakdown (${grand} samples = 100%${frameMs ? `, ${frameMs.toFixed(1)} ms per frame` : ""}):`);
let sum = 0;
for (const [b, n] of sorted(buckets, (n) => n)) {
  sum += n;
  const share = (100 * n) / grand;
  const ms = frameMs ? `${((share / 100) * frameMs).toFixed(2).padStart(6)} ms` : "";
  console.log(`  ${share.toFixed(1).padStart(5)}%  ${ms}  ${b}`);
}
console.log(`  ${((100 * sum) / grand).toFixed(1).padStart(5)}%  ${frameMs ? frameMs.toFixed(2).padStart(6) + " ms" : ""}  total`);
