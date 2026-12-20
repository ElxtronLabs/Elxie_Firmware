// Checks contracts/fixtures against contracts/product/messages.json. No dependencies.
// Usage: node contracts/tools/check-fixtures.mjs [--emitted frames.json]
//   no option: exit 0 = all fixtures behave as labelled; --emitted: every frame the robot produced is valid
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const here = dirname(fileURLToPath(import.meta.url));
const reg = JSON.parse(readFileSync(join(here, "../product/messages.json"), "utf8"));
const valid = JSON.parse(readFileSync(join(here, "../fixtures/valid.json"), "utf8"));
const invalid = JSON.parse(readFileSync(join(here, "../fixtures/invalid.json"), "utf8"));
const byName = new Map(reg.messages.map((m) => [m.name, m]));
const TYPES = ["cmd", "query", "res", "event", "stream"];

function checkField(spec, v, path, errs) {
  if (v === null) { if (!spec.nullable) errs.push(`${path}: null not allowed`); return; }
  if (spec.const !== undefined && v !== spec.const) errs.push(`${path}: must equal ${spec.const}`);
  switch (spec.type) {
    case "int":
      if (!Number.isInteger(v)) return errs.push(`${path}: not an integer`);
      if (spec.min !== undefined && v < spec.min) errs.push(`${path}: below ${spec.min}`);
      if (spec.max !== undefined && v > spec.max) errs.push(`${path}: above ${spec.max}`);
      break;
    case "bool": if (typeof v !== "boolean") errs.push(`${path}: not a boolean`); break;
    case "string":
      if (typeof v !== "string") return errs.push(`${path}: not a string`);
      if (spec.minLen !== undefined && v.length < spec.minLen) errs.push(`${path}: too short`);
      if (spec.maxLen !== undefined && v.length > spec.maxLen) errs.push(`${path}: too long`);
      if (spec.format === "uint64" && (!/^(0|[1-9][0-9]{0,19})$/.test(v) || BigInt(v) > 18446744073709551615n)) {
        errs.push(`${path}: not a canonical uint64 string`);
      }
      break;
    case "enum":
      if (!reg.enums[spec.enum].includes(v)) errs.push(`${path}: '${v}' not in ${spec.enum}`);
      break;
    case "array":
      if (!Array.isArray(v)) return errs.push(`${path}: not an array`);
      if (spec.minItems !== undefined && v.length < spec.minItems) errs.push(`${path}: too few items`);
      if (spec.maxItems !== undefined && v.length > spec.maxItems) errs.push(`${path}: too many items`);
      v.forEach((x, i) => checkField(spec.items, x, `${path}[${i}]`, errs));
      break;
    case "object":
      if (typeof v !== "object" || Array.isArray(v)) return errs.push(`${path}: not an object`);
      checkFields(spec.fields, v, path, errs);
      break;
    default: errs.push(`${path}: unknown spec type ${spec.type}`);
  }
}
// Unknown fields in received data are ignored (minor-version additions are compatible).
function checkFields(fields, obj, path, errs) {
  if (obj === null || typeof obj !== "object" || Array.isArray(obj)) {
    errs.push(`${path}: not an object`);
    return;
  }
  for (const [k, spec] of Object.entries(fields)) {
    if (obj[k] === undefined) { if (!spec.optional) errs.push(`${path}.${k}: missing`); continue; }
    checkField(spec, obj[k], `${path}.${k}`, errs);
  }
}

function validate(item) {
  const errs = [];
  let f = item.frame;
  if (item.raw !== undefined) {
    const text = item.raw === "@OVERSIZE" ? "x".repeat(reg.limits.maxAppToRobotFrameBytes + 1) : item.raw;
    if (Buffer.byteLength(text) > reg.limits.maxAppToRobotFrameBytes) return ["frame too large"];
    try { f = JSON.parse(text); } catch { return ["malformed JSON"]; }
  }
  if (f === null || typeof f !== "object" || Array.isArray(f)) return ["not an object"];
  if (Buffer.byteLength(JSON.stringify(f) + "\n") > reg.limits.maxAppToRobotFrameBytes) return ["frame too large"];
  if (f.v !== 1) errs.push("v must be 1");
  if (!TYPES.includes(f.type)) errs.push("unknown type");
  if (errs.length) return errs;
  if (f.type === "res") {
    const m = byName.get(item.to);
    if (!m || !m.res) return [`no response defined for '${item.to}'`];
    if (typeof f.id !== "string" || !f.id) errs.push("res needs id");
    if (typeof f.ok !== "boolean") return [...errs, "res needs ok"];
    if (f.ok) {
      if (f.data === undefined) errs.push("ok response needs data");
      else checkFields(m.res, f.data, "data", errs);
    } else {
      const e = f.error;
      if (!e || typeof e !== "object") return [...errs, "error needs object"];
      if (!reg.enums.errorCode.includes(e.code)) errs.push(`unknown error code '${e.code}'`);
      else if (!["INVALID_MESSAGE", "UNKNOWN_COMMAND", ...m.errors].includes(e.code)) errs.push(`'${e.code}' not allowed for ${m.name}`);
      if (typeof e.retryable !== "boolean") errs.push("error.retryable missing");
    }
    return errs;
  }
  const m = byName.get(f.name);
  if (!m) return [`unknown name '${f.name}'`];
  if (m.type !== f.type) return [`${m.name} must be type '${m.type}'`];
  if ((f.type === "cmd" || f.type === "query") && (typeof f.id !== "string" || !f.id)) errs.push("id required");
  if (f.data === undefined || typeof f.data !== "object") errs.push("data required");
  else checkFields(m.data, f.data, "data", errs);
  return errs;
}

// --emitted <file>: frames the robot produced (JSON array of {to?, frame}); every one must be valid.
const ei = process.argv.indexOf("--emitted");
if (ei > 0) {
  const emitted = JSON.parse(readFileSync(process.argv[ei + 1], "utf8"));
  let wrong = 0;
  for (const it of emitted) { const e = validate(it); if (e.length) { wrong++; console.log(`FAIL emitted ${JSON.stringify(it.frame)}: ${e.join("; ")}`); } }
  console.log(`${emitted.length} emitted frames, ${wrong} wrong`);
  process.exit(wrong || emitted.length === 0 ? 1 : 0);
}

let bad = 0;
for (const it of valid) { const e = validate(it); if (e.length) { bad++; console.log(`FAIL valid   '${it.note}': ${e.join("; ")}`); } }
for (const it of invalid) { const e = validate(it); if (!e.length) { bad++; console.log(`FAIL invalid '${it.note}': accepted`); } }
console.log(`${valid.length} valid, ${invalid.length} invalid fixtures, ${bad} wrong`);
process.exit(bad ? 1 : 0);
