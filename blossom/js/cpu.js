/* ============================================================================
   cpu.js — a CPU rival for Blossom Drop Versus.
   The CPU plays in a hidden BD.Game (same physics, same abilities, same rules) and talks to the match controller through
   the exact same messages a human opponent would send (snap / atk / over / fin / rematch), so versus.js needs no special rules.

     const link = BD.CPU.create({ level: 5, char: "uraraka", deliver: (msg) => onMsg(msg) });
     link.begin(seed, goAt, endAt)   start a match (performance.now() timestamps)
     link.update(dt, now)            call every frame while the match runs
     link.send(msg)                  messages from the player: "atk" {n} adds incoming stones, "rematch" is accepted, the rest is ignored
     link.close()                    stop

   Levels 1..10.  Difficulty presets used by the lobby: Easy = 2, Normal = 5, Hard = 7, Insane = 10.
   Per level (DF table):
     react    seconds it "thinks" between pieces        noise   random score noise when picking a column (higher = sloppier)
     jitter   aim error in jar units                    speed   how fast it slides its dropper (jar units / s)
     blunder  chance of a completely random drop        abdelay seconds it sits on a full power meter before using it
                                                        (it fires sooner when its jar gets dangerously high, from level 3)
   Choosing a column: 26 candidates are scored by where the piece would land (lower is better; touching a same-tier orb is a
   big bonus; landing on a smaller orb or near the danger line is penalised; big pieces prefer the walls).
   ========================================================================== */
(function (BD) {
  "use strict";
  const T = BD.TIERS, W = BD.JAR_W, LINE = BD.LINE_Y;
  const rand = (a, b) => a + Math.random() * (b - a);
  const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
  const DF = [
    null,
    { react: 1.15, noise: 130, jitter: 70, speed: 160, blunder: 0.22, abdelay: 99 },
    { react: 0.95, noise: 105, jitter: 55, speed: 190, blunder: 0.17, abdelay: 12 },
    { react: 0.78, noise: 82, jitter: 42, speed: 230, blunder: 0.13, abdelay: 8 },
    { react: 0.62, noise: 62, jitter: 32, speed: 280, blunder: 0.09, abdelay: 5.5 },
    { react: 0.48, noise: 46, jitter: 24, speed: 330, blunder: 0.07, abdelay: 4 },
    { react: 0.36, noise: 32, jitter: 17, speed: 400, blunder: 0.05, abdelay: 2.8 },
    { react: 0.27, noise: 22, jitter: 11, speed: 470, blunder: 0.03, abdelay: 1.8 },
    { react: 0.19, noise: 13, jitter: 7, speed: 560, blunder: 0.02, abdelay: 1.0 },
    { react: 0.12, noise: 6, jitter: 4, speed: 700, blunder: 0.008, abdelay: 0.5 },
    { react: 0.06, noise: 2, jitter: 1.5, speed: 950, blunder: 0, abdelay: 0.15 },
  ];
  const STONE_DELAY_MS = 2600, MAX_PENDING = 12;
  const attackFor = (i) => { let n = 0; if (i.combo >= 2) n += Math.min(i.combo - 1, 4); if (i.full) n += 6; else if (i.nt >= 6) n += i.nt - 5; return Math.min(n, 8); };

  function create(opt) {
    const lvl = clamp(opt.level | 0 || 5, 1, 10), d = DF[lvl], deliver = opt.deliver;
    const st = { live: false, goAt: 0, endAt: 0, has: false, target: W / 2, wait: 0.8, ab: 0, dec: 0, decAt: 0, lastSnap: 0, fin: false, over: false, incoming: [], rematch: 0 };
    const hush = (fn) => { const s = BD.sfx, was = s.hush; s.hush = true; try { return fn(); } finally { s.hush = was; } };
    const hooks = {
      quip() {}, toast() {},
      over(sum) { st.over = true; deliver({ t: "over", score: sum.score }); },
      decree(open) { if (open) st.decAt = performance.now() + 700; },
      merged(info) {
        if (!st.live) return;
        let n = attackFor(info);
        while (n > 0 && st.incoming.length) { const it = st.incoming[0], c = Math.min(n, it.n); it.n -= c; n -= c; if (!it.n) st.incoming.shift(); }
        if (n > 0) deliver({ t: "atk", n });
      },
    };
    const g = hush(() => new BD.Game(document.createElement("canvas"), hooks));
    const orbsT = () => g.orbs.filter(o => o.orb && !o.orb.dead);
    const topmost = () => { let t = null; for (const o of orbsT()) if (!t || o.position.y - o.orb.r < t.position.y - t.orb.r) t = o; return t; };

    function chooseX() {
      const h = g.held, r = T[h - 1].r; let best = -1e9, bx = W / 2; const orbs = orbsT();
      if (Math.random() < d.blunder) return rand(r + 3, W - r - 3);
      for (let k = 0; k < 26; k++) {
        const x = r + 3 + (W - 2 * r - 6) * k / 25, yl = g.landingY(x, h); let s = yl * 0.12;
        if (yl - r < LINE + 40) s -= 300; else if (yl - r < LINE + 120) s -= 60;
        let sup = null, by = 1e9;
        for (const o of orbs) { const dx = Math.abs(o.position.x - x), rr = r + o.orb.r; if (dx < rr) { const y = o.position.y - Math.sqrt(rr * rr - dx * dx); if (y < by) { by = y; sup = o; } } }
        if (sup) { const t = sup.orb.tier; if (t === h) s += 140; else if (t && t < h) s -= (h - t) * 22; else if (!t) s -= 10; }
        for (const o of orbs) if (o.orb.tier === h) { const dist = Math.hypot(o.position.x - x, o.position.y - yl) - (o.orb.r + r); if (dist < 30) s += 120 - dist * 2.5; }
        if (h >= 6) s += (60 - Math.min(60, Math.min(x - r, W - x - r))) * 0.5;
        s += rand(-1, 1) * d.noise;
        if (s > best) { best = s; bx = x; }
      }
      return clamp(bx + rand(-1, 1) * d.jitter, r + 3, W - r - 3);
    }
    function think(dt, now) {
      const s = g.state;
      if (s === "over" || s === "done" || s === "idle" || s === "paused") return;
      if (s === "decree") { if (now >= st.decAt) { let bt = 0; for (const o of orbsT()) { const t = o.orb.tier; if (t >= 1 && t <= 5 && t > bt) bt = t; } g.decree(bt || 2); } return; }
      if (s === "decay") { st.dec += dt; if (st.dec > 0.7) { st.dec = 0; const o = topmost(); if (o) g.pointerDown(o.position.x, o.position.y); else { g.snipe = false; g.state = "play"; } } return; }
      if (!st.has && g.t >= g.dropReady && g.held != null) { st.wait -= dt; if (st.wait <= 0) { st.target = chooseX(); st.has = true; } }
      if (st.has) {
        const dx = st.target - g.pointerX, step = d.speed * dt;
        if (Math.abs(dx) <= step) { g.setPointer(st.target); if (g.t >= g.dropReady) { g.drop(); st.has = false; st.wait = d.react * rand(0.6, 1.4); } }
        else g.setPointer(g.pointerX + (dx > 0 ? step : -step));
      }
      if (g.abilityReady) {
        st.ab += dt; const t = topmost(), danger = g.warn > 0.2 || (t && t.position.y - t.orb.r < LINE + 150);
        if (st.ab > d.abdelay || (danger && lvl >= 3 && st.ab > 0.35)) st.ab = g.useAbility() ? 0 : -3;
      } else st.ab = 0;
    }
    return {
      cpu: true, isOpen: true, level: lvl, game: g,
      on() {}, close() { st.live = false; g.state = "done"; clearTimeout(st.rematch); },
      begin(seed, goAt, endAt) {
        Object.assign(st, { live: false, goAt, endAt, has: false, wait: 0.9, ab: 0, dec: 0, fin: false, over: false, incoming: [], lastSnap: 0 });
        hush(() => { g.start(opt.char, ((seed ^ 0x9e3779b9) >>> 0)); g.state = "idle"; });
      },
      send(m) {
        if (!m) return;
        if (m.t === "atk") { const pending = st.incoming.reduce((a, b) => a + b.n, 0), n = Math.min(Math.max(1, Math.min(12, m.n | 0)), MAX_PENDING - pending); if (n > 0) st.incoming.push({ n, at: performance.now() + STONE_DELAY_MS }); }
        else if (m.t === "rematch") { clearTimeout(st.rematch); st.rematch = setTimeout(() => deliver({ t: "rematch" }), 700); }
      },
      update(dt, now) {
        if (!st.live && now >= st.goAt) { st.live = true; g.state = "play"; }
        hush(() => {
          if (st.live) {
            while (st.incoming.length && st.incoming[0].at <= now && g.state !== "over") g.addJunk(st.incoming.shift().n);
            g.update(dt); think(dt, now);
          }
        });
        if (st.live && !st.fin && now >= st.endAt && !st.over) { st.fin = true; if (g.state !== "over") g.state = "done"; deliver({ t: "fin", score: g.score }); }
        if (now - st.lastSnap >= 100) { st.lastSnap = now; deliver({ t: "snap", o: g.snapshot(), sc: g.score, mt: Math.round(g.meter), h: g.held || 0, px: Math.round(g.pointerX), w: Math.round(g.warn * 10) / 10 }); }
      },
    };
  }
  BD.CPU = { create, LEVELS: { easy: 2, normal: 5, hard: 7, insane: 10 } };
})(window.BD);
