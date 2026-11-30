#!/usr/bin/env node
// Concept images come from ChatGPT's image model (or Meshy's free daily design images, 2026-11-16), never
// paid Meshy credits (owner, 2026-11-05: asked which
// generator the industry uses most -- ChatGPT, 74% of game pros who use AI -- "yeah make that a overarching
// rule for concept images"). It runs through Codex, which ships inside the ChatGPT app and is signed in on
// his ChatGPT plan, so a picture costs no credits. One picture a call, ~40-60 s.
//
//   node scripts/concept-image.mjs --out <file.png> [--ref <img>]... "<prompt>"
//
// --ref feeds a reference picture (a game frame, his photo, a picked concept for a turnaround); repeat it
// for several. The PNG lands at --out (1536x1024 unless the prompt asks for another shape). Exit 0 only
// when the file exists and is a PNG. Run several in parallel for a round of three.
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync } from "node:fs";
import path from "node:path";

const args = process.argv.slice(2);
let out = null;
const refs = [];
const words = [];
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--out") out = args[++i];
  else if (args[i] === "--ref") refs.push(path.resolve(args[++i]));
  else words.push(args[i]);
}
const prompt = words.join(" ").trim();
if (!out || !prompt) {
  console.error('usage: node scripts/concept-image.mjs --out <file.png> [--ref <img>]... "<prompt>"');
  process.exit(2);
}
for (const r of refs) if (!existsSync(r)) { console.error(`no such reference: ${r}`); process.exit(2); }

const codex = [process.env.CODEX_BIN, "/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex"]
  .concat((spawnSync("sh", ["-c", "command -v codex"], { encoding: "utf8" }).stdout || "").trim() || [])
  .find((p) => p && existsSync(p));
if (!codex) { console.error("no Codex on this machine: install the ChatGPT app (it ships codex) or set CODEX_BIN"); process.exit(1); }

out = path.resolve(out);
const dir = path.dirname(out);
mkdirSync(dir, { recursive: true });
const ask = `Use your image generation tool to make exactly one image${refs.length ? ", using the attached image(s) as the reference" : ""}: ${prompt}\n\nThen copy the generated PNG to ${out} and print that path. Do nothing else.`;
// The prompt goes BEFORE -i: -i takes every value after it, and swallowed the prompt in the first try.
const cli = ["exec", ...(process.env.CODEX_MODEL ? ["-m", process.env.CODEX_MODEL] : []), "--skip-git-repo-check", "-s", "workspace-write", "-C", dir, ask];
for (const r of refs) cli.push("-i", r);
const run = spawnSync(codex, cli, { encoding: "utf8", maxBuffer: 64 << 20 });
const png = existsSync(out) && readFileSync(out).subarray(0, 8).equals(Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]));
if (!png) {
  console.error(`no PNG at ${out}; codex exit ${run.status}`);
  console.error((run.stdout || "").split("\n").slice(-15).join("\n"), run.stderr || "");
  // owner, 2026-11-07: "there should be a rule to use browser pane chatgpt" -- a limit here is never a blocked round
  // 2026-11-15: ~/.codex/config.toml named a model a ChatGPT sign-in may not use ("not supported when using Codex with a ChatGPT
  // account"), and the models that did answer had no image tool in Codex ("Image generation tool unavailable"): the pane, same as a limit
  if (/usage limit|not supported when using Codex with a ChatGPT account|image generation tool (is )?(isn.t |un)available/i.test((run.stdout || "") + (run.stderr || ""))) console.error("Codex cannot draw right now (a usage limit, or a model with no image tool): make the pictures in chatgpt.com in the app's browser pane instead (CLAUDE.md; how: docs/rules/pictures.md, \"Concept pictures in the browser pane\").");
  process.exit(1);
}
console.log(out);
