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
  constructor() {
    this.players = new Map(); this.seq = 0; this.epoch = String(Date.now() % 1000000007);
    this.stats = { since: Date.now(), polls: 0, challenges: 0, accepted: 0, declined: 0, matches: 0, finished: 0, forfeits: 0, peak: 0, joins: 0 };
    this.events = [];      // newest last: { t, kind, a, b }
    this.pairs = new Map(); // "lo-hi" -> { a, b, start, last } matches in progress (built from go / sn messages)
    this.wasOnline = new Set();
  }
  _ev(kind, a, b, now) { this.events.push({ t: now, kind, a: a || "", b: b || "" }); if (this.events.length > 40) this.events.shift(); }
  _pk(x, y) { return +x < +y ? x + "-" + y : y + "-" + x; }
  _online(p, now) { return p && now - p.seen <= TTL; }
  _mutual(a, b) {
    if (a.pid === b.pid) return false;
    if (a.room && a.room === b.room) return true;
    return a.friends.has(b.pid) && b.friends.has(a.pid);
  }
  _track(me, dst, type, data, now) {   // statistics + "who is playing whom" (the hub does not look at game data otherwise)
    const k = this._pk(me.pid, dst.pid), S = this.stats;
    if (type === "ch") { S.challenges++; this._ev("challenge", me.name, dst.name, now); }
    else if (type === "ok") { S.accepted++; }
    else if (type === "no") { S.declined++; this._ev("declined", me.name, dst.name, now); }
    else if (type === "go") { S.matches++; this.pairs.set(k, { a: dst.pid, b: me.pid, host: me.pid, start: now, last: now }); this._ev("match", me.name, dst.name, now); }
    else if (type === "sn") { const m = this.pairs.get(k); if (m) m.last = now; else this.pairs.set(k, { a: me.pid, b: dst.pid, host: "", start: now, last: now }); }
    else if (type === "fn" || type === "ov") { if (this.pairs.delete(k)) { S.finished++; this._ev("finished", me.name, dst.name, now); } }
    else if (type === "lv") { if (this.pairs.delete(k)) { S.forfeits++; this._ev("left", me.name, dst.name, now); } }
  }
  status(now = Date.now()) {   // public numbers for the status page: names, characters, no ids / keys
    const on = [...this.players.values()].filter(p => this._online(p, now));
    if (on.length > this.stats.peak) this.stats.peak = on.length;
    for (const [k, m] of this.pairs) if (now - m.last > 15000) this.pairs.delete(k);
    const by = new Map(on.map(p => [p.pid, p]));
    const inMatch = new Set(); const matches = [];
    for (const m of this.pairs.values()) { const a = by.get(m.a), b = by.get(m.b); if (!a || !b) continue; inMatch.add(a.pid); inMatch.add(b.pid); matches.push({ a: { name: a.name, ch: a.ch, plat: a.plat }, b: { name: b.name, ch: b.ch, plat: b.plat }, secs: Math.round((now - m.start) / 1000) }); }
    const players = on.map(p => ({ name: p.name || "Player", ch: p.ch, plat: p.plat, state: inMatch.has(p.pid) ? "playing" : p.st ? "starting" : "menu", room: !!p.room, friends: p.friends.size, sees: on.filter(q => this._mutual(p, q)).length, oneWay: on.filter(q => q.pid !== p.pid && p.friends.has(q.pid) && !q.friends.has(p.pid)).length, since: Math.round((now - (p.joined || p.seen)) / 1000) }));
    return { now, ttl: TTL, uptimeSecs: Math.round((now - this.stats.since) / 1000), online: on.length, players, matches, stats: { ...this.stats }, events: this.events.slice(-20).reverse() };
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
    if (!me || me.key !== req.k) { me = { pid: req.p, key: req.k, name: "", ch: 0, st: 0, friends: new Set(), room: "", plat: "3ds", seen: 0, joined: 0, q: [] }; this.players.set(req.p, me); }
    this.stats.polls++; const wasOn = this.wasOnline.has(me.pid) && this._online(me, now) && me.seen > 0;
    me.seen = now;
    me.plat = req.d === "web" ? "web" : req.d === "wiiu" ? "wiiu" : "3ds";   // clients that do not say (older 3DS builds) count as 3DS
    if (req.n !== undefined) me.name = clean(req.n, 16);
    me.ch = Math.max(0, Math.min(13, parseInt(req.c, 10) || 0)); me.st = req.s === "1" ? 1 : 0;
    if (req.f !== undefined) me.friends = new Set(req.f.split(",").filter(x => /^\d{1,10}$/.test(x)).slice(0, 120));
    if (req.r !== undefined) me.room = clean(req.r, 8).toUpperCase();
    const ack = parseInt(req.a, 10) || 0; if (ack) me.q = me.q.filter(m => m.seq > ack);
    if (!wasOn) { this.stats.joins++; this._ev("join", me.name || "Someone", "", now); }
    this.wasOnline.add(me.pid); if (!wasOn) me.joined = now;
    for (const raw of req.m) {                                      // outgoing messages
      const a = raw.indexOf("|"), b = raw.indexOf("|", a + 1); if (a < 1) continue;
      const to = raw.slice(0, a), type = clean(raw.slice(a + 1, b < 0 ? raw.length : b), 4), data = b < 0 ? "" : raw.slice(b + 1, b + 1 + MAXDATA);
      const dst = this.players.get(to); if (!dst || !this._online(dst, now) || !this._mutual(me, dst) || !type) continue;
      this._track(me, dst, type, data, now);
      if (type === "sn") dst.q = dst.q.filter(m => !(m.type === "sn" && m.from === me.pid));
      dst.q.push({ seq: ++this.seq, from: me.pid, type, data });
      if (dst.q.length > MAXQ) dst.q.splice(0, dst.q.length - MAXQ);
    }
    for (const p of this.players.values()) if (this._online(p, now) && this._mutual(me, p)) out.push(`o=${p.pid}|${p.name}|${p.ch}|${p.st}`);
    for (const m of me.q) out.push(`i=${m.seq}|${m.from}|${m.type}|${m.data}`);
    return out.join("\n");
  }
}
export { Hub, TTL };
