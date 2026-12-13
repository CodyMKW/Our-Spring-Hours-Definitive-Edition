// worker.js — Cloudflare Worker + Durable Object wrapper around hub.js. One global hub instance ("main").
import { Hub } from "./hub.js";
export class BlossomHub {
  constructor() { this.hub = new Hub(); }
  async fetch(req) {
    const body = await req.text();
    return new Response(this.hub.handle(body.slice(0, 20000), Date.now()), { headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" } });
  }
}
export default {
  async fetch(req, env) {
    const u = new URL(req.url);
    if (req.method === "GET") return new Response("Blossom Drop relay is running.\n", { headers: { "content-type": "text/plain" } });
    if (req.method !== "POST" || u.pathname !== "/") return new Response("no", { status: 404 });
    return env.HUB.get(env.HUB.idFromName("main")).fetch(req);
  },
};
