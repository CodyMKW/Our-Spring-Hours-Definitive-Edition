// server.js — run the relay locally for testing:  node server.js [port]   (default 8787)  → http://localhost:8787/
import http from "node:http"; import { Hub } from "./hub.js"; import { PAGE } from "./page.js";
const hub = new Hub(), port = +process.argv[2] || 8787;
http.createServer((req, res) => {
  if (req.method === "GET" && req.url === "/api/status") { res.setHeader("content-type", "application/json"); res.end(JSON.stringify(hub.status())); return; }
  if (req.method !== "POST") { res.setHeader("content-type", "text/html; charset=utf-8"); res.end(PAGE); return; }
  let b = ""; req.on("data", d => { b += d; if (b.length > 20000) req.destroy(); });
  req.on("end", () => { res.setHeader("content-type", "text/plain"); res.setHeader("access-control-allow-origin", "*"); res.end(hub.handle(b)); });
}).listen(port, () => console.log("relay on http://localhost:" + port + "/"));
