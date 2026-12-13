// test.js — node test.js : exercises hub.js (presence, mutual-friend rule, rooms, messaging, ack, coalescing, spoofing).
import { Hub } from "./hub.js"; import assert from "node:assert/strict";
const h = new Hub(); let t = 1000;
const call = (o, now = t) => { const l = []; for (const k of Object.keys(o)) { if (k === "m") for (const m of o.m) l.push("m=" + m); else l.push(k + "=" + o[k]); } const r = h.handle(l.join("\n"), now); const g = x => r.split("\n").filter(s => s.startsWith(x + "=")).map(s => s.slice(2)); return { raw: r, o: g("o"), i: g("i"), E: g("E")[0] }; };
const A = { p: "100", k: "aaaaaaaa", n: "Alice", c: 3, s: 0, f: "200,300" }, B = { p: "200", k: "bbbbbbbb", n: "Bob", c: 5, s: 0, f: "100" }, C = { p: "300", k: "cccccccc", n: "Cy", c: 1, s: 0, f: "" };
call(A); call(C);
assert.deepEqual(call(A).o, [], "nobody else online yet / C does not list A (not mutual)");
call(B);
assert.deepEqual(call(A).o, ["200|Bob|5|0"], "A sees B (mutual)");
assert.deepEqual(call(B).o, ["100|Alice|3|0"], "B sees A");
assert.deepEqual(call(C).o, [], "C sees nobody (one-sided friend)");
// messaging
call({ ...A, m: ["200|ch|3"] });
let r = call(B); assert.equal(r.i.length, 1); assert.match(r.i[0], /^\d+\|100\|ch\|3$/);
const seq = +r.i[0].split("|")[0];
assert.equal(call(B).i.length, 1, "unacked messages are re-delivered");
assert.equal(call({ ...B, a: seq }).i.length, 0, "acked messages are dropped");
// data may contain |
call({ ...B, m: ["100|go|123|x|y"] }); assert.match(call(A).i[0], /\|200\|go\|123\|x\|y$/);
// strangers cannot be messaged
call({ ...C, m: ["100|ch|0"] }); assert.equal(call({ ...A, a: 99999 }).i.filter(s => s.includes("|300|")).length, 0);
// coalescing of snapshots
call({ ...A, m: ["200|sn|1", "200|sn|2", "200|sn|3"] }); r = call(B); assert.equal(r.i.filter(s => s.includes("|sn|")).length, 1); assert.ok(r.i.find(s => s.endsWith("|sn|3")));
// spoofing: same pid with a different key is refused while the real one is online
assert.equal(call({ ...A, k: "evil-evil" }).E, "id in use");
// presence expires
assert.deepEqual(call(A, t + 20000).o, [], "B timed out");
assert.equal(call({ ...A, k: "evil-evil" }, t + 40000).E, undefined, "stale id can be taken over");
// rooms
const R1 = { p: "501", k: "r1r1r1r1", n: "Ann", c: 0, r: "abc12" }, R2 = { p: "502", k: "r2r2r2r2", n: "Ben", c: 2, r: "ABC12" };
t += 50000; call(R1, t); r = call(R2, t); assert.deepEqual(r.o, ["501|Ann|0|0"]); assert.deepEqual(call(R1, t).o, ["502|Ben|2|0"]);
// bad input
assert.equal(call({ p: "x", k: "short" }).E, "bad request");
console.log("relay hub: all tests passed");
// status page data
{ const g = new Hub(); let n = 5000; const c = (o) => { const l = []; for (const k of Object.keys(o)) { if (k === "m") for (const m of o.m) l.push("m=" + m); else l.push(k + "=" + o[k]); } return g.handle(l.join("\n"), n); };
  const a = { p: "1", k: "aaaaaaaa", n: "Ann", c: 1, s: 0, f: "2" }, b = { p: "2", k: "bbbbbbbb", n: "Ben", c: 2, s: 0, f: "1" };
  c(a); c(b); c({ ...a, m: ["2|ch|1"] }); c({ ...b, m: ["1|ok|2"] }); c({ ...a, s: 1, m: ["2|go|9|1"] }); c({ ...b, s: 1, m: ["1|sn|x"] });
  let s = g.status(n); assert.equal(s.online, 2); assert.equal(s.matches.length, 1); assert.equal(s.players.filter(p => p.state === "playing").length, 2); assert.equal(s.stats.challenges, 1); assert.equal(s.stats.matches, 1);
  assert.ok(!JSON.stringify(s).includes("aaaaaaaa"), "keys are never exposed"); assert.ok(!("pid" in s.players[0]));
  c({ ...a, m: ["2|fn|5"] }); s = g.status(n); assert.equal(s.matches.length, 0); assert.equal(s.stats.finished, 1);
  n += 30000; s = g.status(n); assert.equal(s.online, 0, "everyone timed out"); console.log("status page data: ok"); }

{ const g = new Hub(); const c = (o) => g.handle(Object.entries(o).map(([k, v]) => k + "=" + v).join("\n"), 9000);
  c({ p: "10", k: "aaaaaaaa", n: "Dee", c: 1, r: "ROOM" }); c({ p: "3000000001", k: "bbbbbbbb", n: "Web", c: 2, r: "ROOM", d: "web" });
  const s = g.status(9000); assert.equal(s.players.find(p => p.name === "Dee").plat, "3ds"); assert.equal(s.players.find(p => p.name === "Web").plat, "web"); console.log("platform badges data: ok"); }
