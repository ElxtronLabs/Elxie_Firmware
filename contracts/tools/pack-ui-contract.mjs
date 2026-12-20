import { execFileSync } from "node:child_process";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const contracts = fileURLToPath(new URL("../", import.meta.url));
const version = readFileSync(join(contracts, "VERSION"), "utf8").trim();
const registry = JSON.parse(readFileSync(join(contracts, "product/messages.json"), "utf8"));
if (registry.version !== version) throw new Error("Contract VERSION and message registry version differ.");

execFileSync(process.execPath, [join(contracts, "tools/check-fixtures.mjs")], { stdio: "inherit" });

const files = {
  "./messages.json": "./product/messages.json",
  "./valid.json": "./fixtures/valid.json",
  "./invalid.json": "./fixtures/invalid.json",
  "./sync-fixture-0.1.0.frames.json": "./product/sync-fixture-0.1.0.frames.json",
};

const destination = resolve(process.argv[2] ?? ".");
const staging = mkdtempSync(join(tmpdir(), "elxie-product-contract-"));
try {
  for (const path of Object.values(files)) {
    const target = join(staging, path);
    mkdirSync(dirname(target), { recursive: true });
    copyFileSync(join(contracts, path), target);
  }
  writeFileSync(join(staging, "package.json"), JSON.stringify({
    name: "@elxie/product-contract",
    version,
    private: true,
    files: Object.values(files),
    exports: files,
  }, null, 2) + "\n");

  mkdirSync(destination, { recursive: true });
  execFileSync("npm", ["pack", "--ignore-scripts", "--pack-destination", destination], {
    cwd: staging,
    stdio: "inherit",
  });
} finally {
  rmSync(staging, { recursive: true });
}
