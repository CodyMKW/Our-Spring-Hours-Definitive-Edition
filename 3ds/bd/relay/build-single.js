// node build-single.js  -> rewrites worker-single.js from hub.js + page.js + worker.js
import fs from "node:fs"; const r = f => fs.readFileSync(new URL(f, import.meta.url), "utf8");
const hub = r("./hub.js").replace("export { Hub, TTL };", ""), page = r("./page.js").replace("export const PAGE", "const PAGE");
const wk = r("./worker.js").replace('import { Hub } from "./hub.js";\n', "").replace('import { PAGE } from "./page.js";\n', "");
fs.writeFileSync(new URL("./worker-single.js", import.meta.url), "// worker-single.js — hub.js + page.js + worker.js in ONE file (regenerate with: node build-single.js).\n// Needs the Durable Object binding HUB -> class BlossomHub (see wrangler.toml).\n" + hub + "\n" + page + "\n" + wk);
console.log("wrote worker-single.js");
