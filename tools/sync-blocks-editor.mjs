#!/usr/bin/env node
// Copies the shared parts of the Elxie Blocks editor from blocks/apps/studio into the web app
// (../elxie-ui/public/elxie-blocks): the block set, compiler, assembler, generated opcode table and the
// Blockly files. The app's own versions of index.html, css/app.css, js/app.js and js/link.js
// (they talk to the robot through the app's Bluetooth link) are never touched.
//
//   node tools/sync-blocks-editor.mjs           copy, and list what changed
//   node tools/sync-blocks-editor.mjs --check   only report differences (exit 1 if any)
//   node tools/sync-blocks-editor.mjs --ui-dir /path/to/elxie-ui
import { cpSync, existsSync, readFileSync, readdirSync, statSync } from "node:fs";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const src = join(root, "blocks", "apps", "studio");
const SHARED = ["js/blocks.js", "js/compiler.js", "js/assembler.js", "js/spec.gen.js", "vendor"];
const args = process.argv.slice(2);
let uiDir = resolve(root, "..", "elxie-ui");
let checkOnly = false;
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--check") checkOnly = true;
  else if (args[i] === "--ui-dir" && args[i + 1] && !args[i + 1].startsWith("--")) uiDir = resolve(args[++i]);
  else {
    console.error("Usage: node tools/sync-blocks-editor.mjs [--check] [--ui-dir /path/to/elxie-ui]");
    process.exit(2);
  }
}
const dst = join(uiDir, "public", "elxie-blocks");
if (!existsSync(join(uiDir, "package.json")) || !existsSync(join(dst, "index.html")) ||
    SHARED.some((item) => !existsSync(join(src, item)))) {
  console.error(`Missing UI editor or studio source: ${dst}. Use --ui-dir to select the UI repository.`);
  process.exit(2);
}

function files(p) {
  if (!existsSync(p)) return [];
  if (statSync(p).isFile()) return [p];
  return readdirSync(p).flatMap((n) => files(join(p, n)));
}

let changed = 0;
for (const item of SHARED) {
  for (const f of files(join(src, item))) {
    const rel = relative(src, f);
    const target = join(dst, rel);
    const same = existsSync(target) && readFileSync(f).equals(readFileSync(target));
    if (same) continue;
    changed++;
    console.log(`${checkOnly ? "differs" : "updated"}  ${rel}`);
    if (!checkOnly) cpSync(f, target);
  }
}
console.log(changed ? `${changed} file(s) ${checkOnly ? "differ" : "copied"}.` : "Blocks editor in the app is up to date.");
process.exit(checkOnly && changed ? 1 : 0);
