/* ============================================================================
   xplay.js — cross-play: web Versus <-> the standalone Blossom Drop 3DS game, through the online relay (3ds/bd/relay).
   (The relay speaks plain text lines; see 3ds/bd/relay/hub.js for the wire format.)

     const c = new BD.XPlay.Client({ name, room, ch, onMsg(from, type, data), onPeers(list), onState(state, text) });
     c.start() / c.stop()              join / leave the relay (polls every ~1.2 s, every 0.13 s while status is 1)
     c.setStatus(0|1)  c.setName(n)  c.setChar(idx)
     c.peers                           [{ pid, name, ch (index into BD.CHARS), st }]   everyone in the room (3DS and web players)
     c.send(toPid, type, data)         "sn" snapshots replace an unsent "sn"
     c.now()                           relay clock (ms) — the shared clock matches are timed on

   const link = BD.XPlay.makeLink(client, peerPid, { deliver(msg), getInc(), myChar() })
     A Versus "link" (same shape as BD.CPU): link.send(webMsg) translates to relay messages, link.handle(type, data) translates
     the other player's relay messages back into web Versus messages and calls deliver().

   Translation (web message <-> 3DS message):
     start {goInMs}  <->  go  "<goAt relay ms>|<host char idx>"      snap {o,sc,mt,h,px,w} <-> sn "score meter state inc pointer held warn*100|slot:tier:x:y:ang*10 ..."
     atk {n}  <->  at n     over  <->  ov     fin {score}  <->  fn score     rematch  <->  rm     leave  <->  lv
   Challenge handshake (outside the link):  ch <char idx>  ->  ok <char idx> | no <why>   (cx = challenger cancelled)
   Jar units, tiers (1..10, 0 = stone) and character order are the same in both games.
   ========================================================================== */
(function (BD) {
  "use strict";
  const DEFAULT_RELAY = "https://bdonlinerelay.codymkw.workers.dev/";
  const MAXO = 110, MATCH_SECS = 120;
  const rid = (n) => { const a = "abcdefghijklmnopqrstuvwxyz0123456789"; let s = ""; for (let i = 0; i < n; i++) s += a[(Math.random() * a.length) | 0]; return s; };
  const store = { get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } }, set(k, v) { try { localStorage.setItem(k, v); } catch (e) { /* ignore */ } } };
  const clean = (s, n) => String(s || "").replace(/[|\r\n=]/g, " ").trim().slice(0, n);
  function relayUrl() { try { const q = new URLSearchParams(location.search).get("relay"); if (q && /^https?:\/\//.test(q)) return q; } catch (e) { /* ignore */ } return DEFAULT_RELAY; }

  class Client {
    constructor(o) {
      Object.assign(this, { name: "Player", room: "", ch: 0 }, o);
      let pid = store.get("osh-de:xplay-id"); if (!/^\d{10}$/.test(pid || "") || +pid < 3e9) { pid = String(3000000000 + Math.floor(Math.random() * 900000000)); store.set("osh-de:xplay-id", pid); }
      let key = store.get("osh-de:xplay-key"); if (!/^[a-z0-9]{16}$/.test(key || "")) { key = rid(16); store.set("osh-de:xplay-key", key); }
      this.pid = pid; this.key = key; this.url = relayUrl(); this.st = 0; this.seq = 0; this.epoch = ""; this.off = 0; this.out = []; this.peers = [];
      this.running = false; this.busy = false; this.fails = 0; this.timer = 0; this.last = 0; this.state = "idle"; this.error = ""; this.polls = 0;
    }
    now() { return Date.now() + this.off; }
    start() { if (this.running) return; this.running = true; this.setState("connecting", "Connecting…"); this.kick(0); }
    stop() { this.running = false; clearTimeout(this.timer); this.peers = []; this.out = []; this.setState("idle", ""); }
    setState(s, t) { if (s === this.state && t === this.error) return; this.state = s; this.error = t || ""; if (this.onState) this.onState(s, this.error); }
    setStatus(s) { this.st = s ? 1 : 0; this.kick(40); }
    setName(n) { this.name = clean(n, 16) || "Player"; }
    setChar(i) { this.ch = Math.max(0, Math.min(13, i | 0)); }
    setRoom(r) { this.room = clean(r, 8).toUpperCase(); }
    send(to, type, data) {
      if (type === "sn") this.out = this.out.filter(m => !(m.to === to && m.type === "sn" && !m.fl));
      this.out.push({ to: String(to), type, data: String(data == null ? "" : data), fl: false }); if (this.out.length > 40) this.out.shift();
      if (this.st === 0 && type !== "sn") this.kick(120);
    }
    kick(ms) { if (!this.running || this.busy) return; clearTimeout(this.timer); this.timer = setTimeout(() => this.poll(), Math.max(0, ms)); }
    async poll() {
      if (!this.running || this.busy) return; this.busy = true;
      const batch = this.out.slice(0, 20); batch.forEach(m => m.fl = true);
      const lines = ["p=" + this.pid, "k=" + this.key, "n=" + clean(this.name, 16), "c=" + this.ch, "s=" + this.st, "a=" + this.seq, "r=" + this.room, "d=web", "f="];
      batch.forEach(m => lines.push("m=" + m.to + "|" + m.type + "|" + m.data));
      const t0 = performance.now(); let text = null;
      try { const r = await fetch(this.url, { method: "POST", body: lines.join("\n"), cache: "no-store", mode: "cors" }); if (r.ok) text = await r.text(); else this.error = "relay answered HTTP " + r.status; }
      catch (e) { this.error = "can't reach the relay"; }
      this.busy = false; if (!this.running) return;
      if (text !== null && /^H=/.test(text)) { this.fails = 0; this.out = this.out.filter(m => !batch.includes(m)); this.polls++; this.parse(text, performance.now() - t0); }
      else { batch.forEach(m => m.fl = false); this.fails++; if (this.fails >= 2) this.setState("error", this.error || "relay reply not understood"); }
      const wait = this.st === 1 ? 130 : (this.fails ? 2500 : 1200); this.timer = setTimeout(() => this.poll(), Math.max(0, wait - (performance.now() - t0)));
    }
    parse(text, rtt) {
      const peers = [], msgs = []; let err = "";
      for (const ln of text.split("\n")) {
        if (ln[1] !== "=") continue; const k = ln[0], v = ln.slice(2);
        if (k === "H") { if (v !== this.epoch) { this.epoch = v; this.seq = 0; } }
        else if (k === "T") { const t = +v; if (t > 0) this.off = t + rtt / 2 - Date.now(); }
        else if (k === "E") err = v;
        else if (k === "o") { const p = v.split("|"); if (p.length >= 4 && p[0] !== this.pid) peers.push({ pid: p[0], name: p[1] || "Player", ch: Math.max(0, Math.min(13, +p[2] || 0)), st: +p[3] || 0 }); }
        else if (k === "i") { const a = v.indexOf("|"), b = v.indexOf("|", a + 1), c = v.indexOf("|", b + 1); if (c < 0) continue; const seq = +v.slice(0, a); if (seq <= this.seq) continue; this.seq = seq; msgs.push({ from: v.slice(a + 1, b), type: v.slice(b + 1, c), data: v.slice(c + 1) }); }
      }
      if (err) { this.setState("error", "relay: " + err); return; }
      this.setState("ok", ""); this.peers = peers; if (this.onPeers) this.onPeers(peers);
      for (const m of msgs) { try { if (this.onMsg) this.onMsg(m.from, m.type, m.data); } catch (e) { console.error(e); } }
    }
  }

  function makeLink(client, peer, hooks) {
    const slots = new Map(), free = []; let next = 0;
    const slotFor = (id) => { if (slots.has(id)) return slots.get(id); const s = free.length ? free.pop() : (next < MAXO ? next++ : -1); if (s >= 0) slots.set(id, s); return s; };
    const encode = (m) => {
      const alive = new Set((m.o || []).map(r => r[0])); for (const [id, s] of slots) if (!alive.has(id)) { slots.delete(id); free.push(s); }
      const inc = hooks.getInc ? Math.min(12, hooks.getInc() | 0) : 0, h = Math.max(1, Math.min(10, m.h | 0 || 1));
      let s = `${m.sc | 0} ${m.mt | 0} 0 ${inc} ${m.px | 0} ${h} ${Math.round((m.w || 0) * 100)}|`;
      for (const r of m.o || []) { const sl = slotFor(r[0]); if (sl < 0) continue; s += `${sl}:${r[1] | 0}:${Math.round(r[2])}:${Math.round(r[3])}:${Math.round(r[4] * 10)} `; if (s.length > 2050) break; }
      return s;
    };
    const link = {
      isOpen: true, xplay: true, cpu: false, peer,
      on() { return link; }, close() { link.isOpen = false; },
      send(m) {
        if (!m || !link.isOpen) return;
        switch (m.t) {
          case "start": client.send(peer, "go", (client.now() + (m.goInMs || 4500)) + "|" + hooks.myChar()); break;
          case "snap": client.send(peer, "sn", encode(m)); break;
          case "atk": client.send(peer, "at", String(m.n | 0)); break;
          case "over": client.send(peer, "ov", ""); break;
          case "fin": client.send(peer, "fn", String(m.score | 0)); break;
          case "rematch": client.send(peer, "rm", ""); break;
          case "leave": client.send(peer, "lv", ""); break;
        }
      },
      handle(type, data) {
        if (!link.isOpen) return;
        switch (type) {
          case "sn": {
            const bar = data.indexOf("|"); if (bar < 0) return; const h = data.slice(0, bar).trim().split(/\s+/).map(Number); if (h.length < 7 || h.some(x => !isFinite(x))) return;
            const o = []; for (const tok of data.slice(bar + 1).trim().split(/\s+/)) { if (!tok) continue; const p = tok.split(":").map(Number); if (p.length === 5 && p.every(isFinite)) o.push([p[0], p[1], p[2], p[3], p[4] / 10]); }
            hooks.deliver({ t: "snap", o, sc: h[0], mt: h[1], h: h[5], px: h[4], w: h[6] / 100 }); break;
          }
          case "at": hooks.deliver({ t: "atk", n: Math.max(1, Math.min(12, parseInt(data, 10) || 1)) }); break;
          case "ov": hooks.deliver({ t: "over" }); break;
          case "fn": hooks.deliver({ t: "fin", score: parseInt(data, 10) || 0 }); break;
          case "rm": hooks.deliver({ t: "rematch" }); break;
          case "lv": hooks.deliver({ t: "leave" }); break;
          case "go": { const goAt = parseInt(data, 10); hooks.deliver({ t: "start", seed: (Math.random() * 4294967296) >>> 0, dur: MATCH_SECS, goInMs: Math.max(0, Math.min(9000, goAt - client.now())) }); break; }
        }
      },
    };
    return link;
  }
  BD.XPlay = { Client, makeLink, MATCH_SECS };
})(window.BD);
