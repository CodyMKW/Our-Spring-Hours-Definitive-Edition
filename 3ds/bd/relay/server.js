// server.js — run the relay locally for testing:  node server.js [port]   (default 8787)  → http://localhost:8787/
import http from "node:http"; import { Hub } from "./hub.js";
const hub = new Hub(), port = +process.argv[2] || 8787;
http.createServer((req, res) => {
  if (req.method !== "POST") { res.end("Blossom Drop relay (local)\n"); return; }
  let b = ""; req.on("data", d => { b += d; if (b.length > 20000) req.destroy(); });
  req.on("end", () => { res.setHeader("content-type", "text/plain"); res.end(hub.handle(b)); });
}).listen(port, () => console.log("relay on http://localhost:" + port + "/"));
