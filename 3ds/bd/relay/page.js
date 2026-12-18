// page.js — the public status page served at GET / (live data from GET /api/status).
export const PAGE = String.raw`<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Blossom Drop Online - Status</title>
<meta name="description" content="Live status of the Blossom Drop online relay: who is online and who is playing.">
<style>
:root{--bg:#160a24;--bg2:#1f1033;--card:#2a1743;--card2:#33204f;--line:#46306a;--tx:#fbeaf3;--mut:#b9a3cc;--pink:#ff8fb4;--pink2:#ff5f98;--gold:#ffe9a0;--ok:#6ee7a8;--warn:#ffc46b;--bad:#ff8a8a;--blue:#8fc9ff}
@media (prefers-color-scheme:light){:root[data-auto]{--bg:#fff4f8;--bg2:#ffe9f1;--card:#ffffff;--card2:#fff4f8;--line:#f0cfde;--tx:#3a1d33;--mut:#8a6b80;--gold:#b7791f;--ok:#12805a;--warn:#b7791f;--bad:#c53030;--blue:#2b6cb0}}
*{box-sizing:border-box}html,body{margin:0}
body{font:15px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;color:var(--tx);background:radial-gradient(1100px 500px at 80% -10%,#4b2370 0,transparent 60%),radial-gradient(900px 500px at -10% 10%,#7a2a5e 0,transparent 55%),var(--bg);min-height:100vh}
.wrap{max-width:1040px;margin:0 auto;padding:28px 16px 60px}
header{display:flex;align-items:center;gap:16px;flex-wrap:wrap;margin-bottom:22px}
.logo{width:56px;height:56px;border-radius:16px;background:linear-gradient(135deg,var(--pink),var(--pink2));display:grid;place-items:center;font-size:30px;box-shadow:0 8px 24px #ff5f9855}
h1{font-size:26px;line-height:1.15;margin:0;letter-spacing:.2px}h1 small{display:block;font-size:13px;font-weight:500;color:var(--mut);margin-top:3px}
.pill{margin-left:auto;display:flex;align-items:center;gap:8px;padding:7px 14px;border-radius:99px;background:var(--card);border:1px solid var(--line);font-weight:600;font-size:13px}
.dot{width:10px;height:10px;border-radius:50%;background:var(--mut)}.pill.ok .dot{background:var(--ok);box-shadow:0 0 0 0 #6ee7a888;animation:p 2s infinite}.pill.bad .dot{background:var(--bad)}
@keyframes p{70%{box-shadow:0 0 0 9px #6ee7a800}100%{box-shadow:0 0 0 0 #6ee7a800}}
.grid{display:grid;gap:14px}.stats{grid-template-columns:repeat(4,1fr);margin-bottom:18px}
@media(max-width:760px){.stats{grid-template-columns:repeat(2,1fr)}}
.card{background:linear-gradient(180deg,var(--card2),var(--card));border:1px solid var(--line);border-radius:18px;padding:16px 18px;box-shadow:0 6px 22px #0003}
.stat .n{font-size:34px;font-weight:800;line-height:1.1;background:linear-gradient(90deg,var(--gold),var(--pink));-webkit-background-clip:text;background-clip:text;color:transparent}
.stat .l{font-size:12px;text-transform:uppercase;letter-spacing:.9px;color:var(--mut);margin-top:4px}.stat .s{font-size:12px;color:var(--mut);margin-top:2px}
.cols{grid-template-columns:1.5fr 1fr}@media(max-width:860px){.cols{grid-template-columns:1fr}}
h2{font-size:14px;text-transform:uppercase;letter-spacing:1px;color:var(--mut);margin:0 0 12px;display:flex;align-items:center;gap:8px}h2 b{background:var(--line);color:var(--tx);border-radius:99px;padding:1px 9px;font-size:12px;letter-spacing:0}
.row{display:flex;align-items:center;gap:12px;padding:10px 0;border-top:1px solid var(--line)}.row:first-of-type{border-top:0}
.av{width:42px;height:42px;border-radius:13px;background:#ffffff14;border:1px solid var(--line);flex:none;overflow:hidden;display:grid;place-items:center;font-weight:800;color:#fff}
.av img{width:100%;height:100%;object-fit:cover}
.plat{display:inline-flex;align-items:center;gap:4px;font-size:10.5px;font-weight:800;letter-spacing:.6px;text-transform:uppercase;padding:2px 8px 2px 6px;border-radius:99px;margin-left:8px;vertical-align:2px;border:1px solid transparent}.plat svg{width:12px;height:12px}.p-3ds{color:#ff9aa8;background:#e6002b26;border-color:#ff5f7a66}.p-wiiu{color:#7fe3e0;background:#13c4c022;border-color:#4fd6d266}.p-web{color:#8fd0ff;background:#2b8cff22;border-color:#5fb0ff66}.xp{display:inline-block;font-size:10.5px;font-weight:800;letter-spacing:.6px;text-transform:uppercase;color:var(--gold);background:#ffe9a01c;border:1px solid #ffe9a055;border-radius:99px;padding:1px 9px;margin-top:3px}
.nm{font-weight:700}.sub{font-size:12.5px;color:var(--mut)}
.badge{margin-left:auto;font-size:12px;font-weight:700;padding:3px 10px;border-radius:99px;border:1px solid transparent;white-space:nowrap}
.b-menu{color:var(--ok);background:#6ee7a81c;border-color:#6ee7a844}.b-playing{color:var(--warn);background:#ffc46b1f;border-color:#ffc46b55}.b-starting{color:var(--blue);background:#8fc9ff1c;border-color:#8fc9ff55}
.vs{display:grid;grid-template-columns:1fr auto 1fr;align-items:center;gap:10px;padding:12px 0;border-top:1px solid var(--line)}.vs:first-of-type{border-top:0}
.side{display:flex;align-items:center;gap:10px;min-width:0}.side.r{flex-direction:row-reverse;text-align:right}.side div{min-width:0}.side .nm{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.mid{text-align:center;font-weight:800;color:var(--gold)}.mid small{display:block;font-weight:500;color:var(--mut);font-size:11.5px}
.ev{display:flex;gap:10px;padding:8px 0;border-top:1px solid var(--line);font-size:13.5px}.ev:first-of-type{border-top:0}.ev time{margin-left:auto;color:var(--mut);font-size:12px;white-space:nowrap}
.ico{width:22px;flex:none;text-align:center}
.empty{color:var(--mut);padding:18px 4px;text-align:center}
.kv{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:10px}.kv div{background:#ffffff0d;border:1px solid var(--line);border-radius:12px;padding:10px 12px}.kv b{display:block;font-size:20px}.kv span{font-size:12px;color:var(--mut)}
footer{margin-top:26px;color:var(--mut);font-size:12.5px;text-align:center}footer a{color:var(--pink)}
</style></head><body><div class="wrap">
<header><div class="logo">🌸</div><h1>Blossom Drop Online<small>Live relay status &middot; updates every few seconds</small></h1><div id="pill" class="pill"><span class="dot"></span><span id="pt">Connecting...</span></div></header>
<section class="grid stats">
 <div class="card stat"><div class="n" id="s-on">-</div><div class="l">Online now</div><div class="s" id="s-on2">&nbsp;</div></div>
 <div class="card stat"><div class="n" id="s-pl">-</div><div class="l">Matches live</div><div class="s" id="s-pl2">&nbsp;</div></div>
 <div class="card stat"><div class="n" id="s-m">-</div><div class="l">Matches started</div><div class="s" id="s-m2">&nbsp;</div></div>
 <div class="card stat"><div class="n" id="s-pk">-</div><div class="l">Peak online</div><div class="s">since relay start</div></div>
</section>
<section class="grid cols">
 <div class="grid" style="align-content:start">
  <div class="card"><h2>Players online <b id="c-on">0</b></h2><div id="players"></div></div>
  <div class="card"><h2>Live matches <b id="c-m">0</b></h2><div id="matches"></div></div>
 </div>
 <div class="grid" style="align-content:start">
  <div class="card"><h2>Recent activity</h2><div id="events"></div></div>
  <div class="card"><h2>Relay numbers</h2><div class="kv" id="kv"></div></div>
 </div>
</section>
<footer>Names and characters only &mdash; no friend codes are shown. Counters reset when the relay restarts. &middot; <a href="/api/status">JSON</a> &middot; Blossom Drop by CodyMKW</footer>
</div>
<script>
var CH=[["cody","Cody","#6fbf8a"],["uraraka","Uraraka","#f08fb0"],["joseph","Joseph","#7fb0e8"],["falcon","Falcon","#e8b04a"],["cementoss","Cementoss","#a89a8a"],["maki","Maki","#8fb85a"],["light","Light Yagami","#c97a5a"],["shigaraki","Tomura Shigaraki","#8aa0c0"],["allforone","All For One","#9a6ab8"],["bigbird","Big Bird","#f0c030"],["nagant","Lady Nagant","#6a8a9a"],["mrtim","Mr Tim","#7a6a5a"],["minion","The Hollow","#8a5a8a"],["aiboss","CORTEX-9","#4ad0c0"],["una","Una","#4a8fd8"],["aqua","Aqua","#2fb7c4"]];
var IMG="https://raw.githubusercontent.com/CodyMKW/Our-Spring-Hours-Definitive-Edition/main/assets/blossom/chibi/";
function $(i){return document.getElementById(i)}
function esc(s){return String(s).replace(/[&<>"]/g,function(c){return{"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]})}
var ICON={wiiu:'<svg viewBox="0 0 24 24" fill="currentColor"><path d="M3 5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5zm2 0v9h14V5H5zM8 18h8v2H8z"/></svg>',"3ds":'<svg viewBox="0 0 24 24" fill="currentColor"><path d="M5 2h14a2 2 0 0 1 2 2v7H3V4a2 2 0 0 1 2-2zm1 2v5h12V4H6zM3 12h18v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-8zm4 2a1.5 1.5 0 1 0 0 3 1.5 1.5 0 0 0 0-3zm9 0v1.5h-1.5V17H16v1.5h1.5V17H19v-1.5h-1.5V14H16z"/></svg>',web:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3c3 3.2 3 14.8 0 18M12 3c-3 3.2-3 14.8 0 18"/></svg>'};
function badge(p){p=p==="web"||p==="wiiu"?p:"3ds";var T={web:["Web","Playing in a web browser"],wiiu:["Wii U","Playing on a Nintendo Wii U"],"3ds":["3DS","Playing on a Nintendo 3DS"]}[p];return '<span class="plat p-'+p+'" title="'+T[1]+'">'+ICON[p]+T[0]+'</span>'}
function ch(i){return CH[i]||CH[0]}
function av(i){var c=ch(i);return '<div class="av" style="background:'+c[2]+'33"><img src="'+IMG+c[0]+'.png" alt="" onerror="this.remove()"><span style="position:absolute"></span></div>'}
function dur(s){s=Math.max(0,s|0);if(s<60)return s+"s";if(s<3600)return Math.floor(s/60)+"m "+s%60+"s";var h=Math.floor(s/3600);if(h<48)return h+"h "+Math.floor(s%3600/60)+"m";return Math.floor(h/24)+"d "+h%24+"h"}
function ago(t,now){return dur((now-t)/1000)+" ago"}
var STATE={menu:["In menu","b-menu"],playing:["In a match","b-playing"],starting:["Starting a match","b-starting"]};
var EV={join:["👋","joined"],challenge:["⚔️","challenged"],declined:["🚫","declined"],match:["🎮","started a match with"],finished:["🏁","finished a match with"],left:["🚪","left a match with"]};
function render(d){
 $("pill").className="pill ok";$("pt").textContent="Relay online";
 var pl=d.players.slice().sort(function(a,b){return b.since-a.since}),S=d.stats;
 $("s-on").textContent=d.online;var nw=pl.filter(function(p){return p.plat=="web"}).length,nu=pl.filter(function(p){return p.plat=="wiiu"}).length,n3=pl.length-nw-nu;$("s-on2").innerHTML=n3+" on 3DS &middot; "+nu+" on Wii U &middot; "+nw+" on web";
 $("s-pl").textContent=d.matches.length;$("s-pl2").textContent=d.matches.length*2+" players battling";
 $("s-m").textContent=S.matches;$("s-m2").textContent=S.finished+" finished";$("s-pk").textContent=S.peak;
 $("c-on").textContent=d.online;$("c-m").textContent=d.matches.length;
 $("players").innerHTML=pl.length?pl.map(function(p){var st=STATE[p.state]||STATE.menu;return '<div class="row">'+av(p.ch)+'<div><div class="nm">'+esc(p.name)+badge(p.plat)+'</div><div class="sub">'+esc(ch(p.ch)[1])+' &middot; online '+dur(p.since)+(p.room?' &middot; room code':'')+'</div><div class="sub">friend list: '+p.friends+' &middot; sees '+p.sees+' online'+(p.oneWay?' &middot; <span style="color:var(--warn)">'+p.oneWay+' online friend(s) not mutual</span>':'')+'</div></div><span class="badge '+st[1]+'">'+st[0]+'</span></div>'}).join(""):'<div class="empty">Nobody is online right now.<br>Open Blossom Drop &rarr; Online on your 3DS to show up here.</div>';
 $("matches").innerHTML=d.matches.length?d.matches.map(function(m){return '<div class="vs"><div class="side">'+av(m.a.ch)+'<div><div class="nm">'+esc(m.a.name)+'</div><div>'+badge(m.a.plat)+'</div><div class="sub">'+esc(ch(m.a.ch)[1])+'</div></div></div><div class="mid">VS<small>'+dur(m.secs)+'</small>'+(m.a.plat!==m.b.plat?'<span class="xp">Cross-play</span>':'')+'</div><div class="side r">'+av(m.b.ch)+'<div><div class="nm">'+esc(m.b.name)+'</div><div>'+badge(m.b.plat)+'</div><div class="sub">'+esc(ch(m.b.ch)[1])+'</div></div></div></div>'}).join(""):'<div class="empty">No matches in progress.</div>';
 $("events").innerHTML=d.events.length?d.events.map(function(e){var x=EV[e.kind]||["•",e.kind];return '<div class="ev"><span class="ico">'+x[0]+'</span><span><b>'+esc(e.a||"Someone")+'</b> '+x[1]+(e.b?' <b>'+esc(e.b)+'</b>':'')+'</span><time>'+ago(e.t,d.now)+'</time></div>'}).join(""):'<div class="empty">Nothing yet.</div>';
 var rate=S.challenges?Math.round(S.accepted*100/S.challenges)+"%":"-";
 var kv=[["Uptime",dur(d.uptimeSecs)],["Challenges",S.challenges],["Accept rate",rate],["Declined",S.declined],["Matches finished",S.finished],["Forfeits",S.forfeits],["Players seen",S.joins],["Requests handled",S.polls.toLocaleString()]];
 $("kv").innerHTML=kv.map(function(k){return '<div><b>'+k[1]+'</b><span>'+k[0]+'</span></div>'}).join("");
}
function tick(){fetch("/api/status",{cache:"no-store"}).then(function(r){return r.json()}).then(render).catch(function(){$("pill").className="pill bad";$("pt").textContent="Can't reach the relay"})}
tick();setInterval(tick,3000);
</script></body></html>`;
