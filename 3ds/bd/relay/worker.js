// worker.js — Cloudflare Worker + Durable Object wrapper around hub.js. One global hub instance ("main").
import { Hub } from "./hub.js";
import { PAGE } from "./page.js";
export class BlossomHub {
  constructor() { this.hub = new Hub(); }
  async fetch(req) {
    try { return await this.run(req); }
    catch (e) { return new Response("relay error: " + (e && e.stack || e), { status: 500, headers: { "content-type": "text/plain", "access-control-allow-origin": "*" } }); }
  }
  async run(req) {
    const body = await req.text();
    if (new URL(req.url).pathname === "/api/status") return new Response(JSON.stringify(this.hub.status(Date.now())), { headers: { "content-type": "application/json", "cache-control": "no-store", "access-control-allow-origin": "*" } });
    return new Response(this.hub.handle(body.slice(0, 20000), Date.now()), { headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store", "access-control-allow-origin": "*" } });   // CORS: the web Versus page (cross-play) talks to the relay from a browser
  }
}
export default {
  async fetch(req, env) {
    const u = new URL(req.url);
    if (req.method === "GET" && u.pathname === "/api/status") { try { return await env.HUB.get(env.HUB.idFromName("main")).fetch(req); } catch (e) { return new Response("relay error (worker -> durable object): " + (e && e.message || e), { status: 500, headers: { "content-type": "text/plain" } }); } }   // the Durable Object holds the live numbers
    if (req.method === "GET" && u.pathname === "/") return new Response(PAGE, { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });
    if (req.method === "GET") return new Response("not found", { status: 404 });
    if (req.method !== "POST" || u.pathname !== "/") return new Response("no", { status: 404 });
    try { return await env.HUB.get(env.HUB.idFromName("main")).fetch(req); }
    catch (e) { return new Response("relay error (worker -> durable object): " + (e && e.message || e), { status: 500, headers: { "content-type": "text/plain" } }); }
  },
};
