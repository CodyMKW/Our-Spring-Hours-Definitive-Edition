// worker-single.js — hub.js + worker.js in ONE file (paste into the Cloudflare dashboard editor, or deploy with wrangler).
// Needs the Durable Object binding HUB -> class BlossomHub (see wrangler.toml).
// hub.js — the Blossom Drop online relay logic (pure JS, no platform code; used by worker.js and server.js).
//
// A client POSTs a small text body every ~0.15-1.5 s; the hub answers with a text body. One line per field, "key=value".
//
// REQUEST                                   RESPONSE
//   p=<principalId>   (decimal, required)     H=<hub epoch>            changes when the hub restarted (client resets its seq)
//   k=<secret 8..32 chars, required>          T=<server ms>            used by the clients to agree on a start time
//   n=<name, max 16>                          E=<error text>           (only on refusal)
//   c=<character 0..13>                       o=<pid>|<name>|<ch>|<st> one per ONLINE mutual friend
//   s=<0 menu | 1 in match>                   i=<seq>|<from>|<type>|<data>   one per queued message for you
//   f=<pid,pid,...>  your friend list (optional; replaces the stored one)
//   r=<room code A-Z0-9, max 8> (optional; two players with the same code count as friends)
//   a=<highest seq you have received>   (hub drops everything <= it)
//   m=<to>|<type>|<data>    (repeat; data may contain '|' but no newline)
//
// Rules: you only see / reach players who are mutual friends (both lists contain each other) or share a room code,
// and who polled within TTL ms. Snapshots (type "sn") are coalesced: only the latest per sender is kept.
const TTL = 12000, MAXQ = 160, MAXM = 24, MAXDATA = 4000;
const clean = (s, n) => String(s || "").replace(/[|\r\n=]/g, " ").trim().slice(0, n);

class Hub {
  constructor() { this.players = new Map(); this.seq = 0; this.epoch = String(Date.now() % 1000000007); }
  _online(p, now) { return p && now - p.seen <= TTL; }
  _mutual(a, b) {
    if (a.pid === b.pid) return false;
    if (a.room && a.room === b.room) return true;
    return a.friends.has(b.pid) && b.friends.has(a.pid);
  }
  sweep(now) { for (const [id, p] of this.players) if (now - p.seen > TTL * 5) this.players.delete(id); }

  handle(body, now = Date.now()) {
    const req = { m: [] };
    for (const line of String(body || "").split("\n")) {
      const i = line.indexOf("="); if (i < 1) continue;
      const k = line.slice(0, i), v = line.slice(i + 1).replace(/\r$/, "");
      if (k === "m") { if (req.m.length < MAXM) req.m.push(v); } else req[k] = v;
    }
    const out = [`H=${this.epoch}`, `T=${now}`];
    if (!/^\d{1,10}$/.test(req.p || "") || +req.p < 1 || +req.p > 4294967295 || !/^[\w-]{8,32}$/.test(req.k || "")) return out.concat("E=bad request").join("\n");
    this.sweep(now);
    let me = this.players.get(req.p);
    if (me && me.key !== req.k && this._online(me, now)) return out.concat("E=id in use").join("\n");
    if (!me || me.key !== req.k) { me = { pid: req.p, key: req.k, name: "", ch: 0, st: 0, friends: new Set(), room: "", seen: 0, q: [] }; this.players.set(req.p, me); }
    me.seen = now;
    if (req.n !== undefined) me.name = clean(req.n, 16);
    me.ch = Math.max(0, Math.min(13, parseInt(req.c, 10) || 0)); me.st = req.s === "1" ? 1 : 0;
    if (req.f !== undefined) me.friends = new Set(req.f.split(",").filter(x => /^\d{1,10}$/.test(x)).slice(0, 120));
    if (req.r !== undefined) me.room = clean(req.r, 8).toUpperCase();
    const ack = parseInt(req.a, 10) || 0; if (ack) me.q = me.q.filter(m => m.seq > ack);
    for (const raw of req.m) {                                      // outgoing messages
      const a = raw.indexOf("|"), b = raw.indexOf("|", a + 1); if (a < 1) continue;
      const to = raw.slice(0, a), type = clean(raw.slice(a + 1, b < 0 ? raw.length : b), 4), data = b < 0 ? "" : raw.slice(b + 1, b + 1 + MAXDATA);
      const dst = this.players.get(to); if (!dst || !this._online(dst, now) || !this._mutual(me, dst) || !type) continue;
      if (type === "sn") dst.q = dst.q.filter(m => !(m.type === "sn" && m.from === me.pid));
      dst.q.push({ seq: ++this.seq, from: me.pid, type, data });
      if (dst.q.length > MAXQ) dst.q.splice(0, dst.q.length - MAXQ);
    }
    for (const p of this.players.values()) if (this._online(p, now) && this._mutual(me, p)) out.push(`o=${p.pid}|${p.name}|${p.ch}|${p.st}`);
    for (const m of me.q) out.push(`i=${m.seq}|${m.from}|${m.type}|${m.data}`);
    return out.join("\n");
  }
}


// worker.js — Cloudflare Worker + Durable Object wrapper around hub.js. One global hub instance ("main").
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
