// Usage: node tools/playtest_bonus2.js [runs] [shots]
// Random playthroughs of Bonus Story II (random "who died in Part III" each run). Prints the ending distribution,
// console errors, and saves a few screenshots to /tmp/b2_*.png when [shots] is given.
const { chromium } = require("playwright");
const path = require("path");
(async () => {
  const runs = +process.argv[2] || 30, shots = +process.argv[3] || 0;
  const b = await chromium.launch();
  const url = "file://" + path.join(__dirname, "..", "index.html") + "?test=1&debug";
  const seen = {}; let errors = 0; const flagsAtEnd = [];
  for (let r = 0; r < runs; r++) {
    const pg = await b.newPage({ viewport: { width: 1280, height: 720 } });
    pg.on("console", m => { if (["error", "warning"].includes(m.type()) && !/ERR_TUNNEL|ERR_NAME|ERR_INTERNET/.test(m.text())) { errors++; console.log("[console]", m.text()); } });
    pg.on("pageerror", e => { errors++; console.log("[pageerror]", e.message); });
    await pg.goto(url); await pg.waitForTimeout(250);
    await pg.evaluate((seed) => {
      const st = VN_CORE.newState(5); st.label = "p5_start";
      ["joseph", "cementoss", "falcon", "maki", "uraraka", "light"].forEach((k, i) => { if (((seed >> i) & 1) && seed % 3 === 0) st.dead[k] = true; });
      st.flags.lightPath = "renounced"; st.flags.sparedShigaraki = seed % 2 === 0;
      Game.startFromState(st, false);
    }, r);
    let steps = 0, shot = 0;
    while (steps++ < 3000) {
      const st = await pg.evaluate(() => ({ end: !!Game.mode.ending, ch: !!Game.mode.choosing }));
      if (st.end) { const o = await pg.evaluate(() => ({ id: Game.S.hist.p5, f: { e: Game.S.flags.edge, h: Game.S.flags.heart } })); seen[o.id] = (seen[o.id] || 0) + 1; flagsAtEnd.push(o); break; }
      if (st.ch) {
        const k = await pg.evaluate(() => document.querySelectorAll("#choices button:not([disabled])").length);
        if (shots && r === 0 && shot++ < shots) await pg.screenshot({ path: `/tmp/b2_choice${shot}.png` });
        await pg.evaluate((i) => { const bs = [...document.querySelectorAll("#choices button")].filter(x => !x.disabled); bs[i].click(); }, Math.floor(Math.random() * k));
      } else {
        if (shots && r === 0 && steps % 40 === 0 && shot < shots + 6) { await pg.screenshot({ path: `/tmp/b2_scene${steps}.png` }); }
        await pg.evaluate(() => Game.advance());
      }
      await pg.waitForTimeout(6);
    }
    if (steps >= 3000) { console.log("run", r, "did not finish"); errors++; }
    await pg.close();
  }
  console.log("endings:", seen, "errors:", errors);
  console.log("edge/heart at end (first 12):", JSON.stringify(flagsAtEnd.slice(0, 12)));
  await b.close();
})();
