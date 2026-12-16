#!/usr/bin/env node
// Copies the shared parts of the Elxie Blocks editor from blocks/apps/studio into the web app
// (app/public/elxie-blocks): the block set, compiler, assembler, generated opcode table and the
// Blockly files. The app's own versions of index.html, css/app.css, js/app.js and js/link.js
// (they talk to the robot through the app's Bluetooth link) are never touched.
//
//   node tools/sync-blocks-editor.mjs           copy, and list what changed
//   node tools/sync-blocks-editor.mjs --check   only report differences (exit 1 if any)
//   (from app/: npm run sync:blocks)
import { cpSync, existsSync, readFileSync, readdirSync, statSync } from "node:fs";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const src = join(root, "blocks", "apps", "studio");
const dst = join(root, "app", "public", "elxie-blocks");
const SHARED = ["js/blocks.js", "js/compiler.js", "js/assembler.js", "js/spec.gen.js", "vendor"];
const checkOnly = process.argv.includes("--check");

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
