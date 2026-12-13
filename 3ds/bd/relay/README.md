# Blossom Drop relay (online play for the standalone 3DS game)

A tiny HTTP relay. The game POSTs a few text lines every 0.1–1.5 s and gets back "who is online" + "messages for you".
It never sees anything but friend ids, names, character numbers and match messages. Free tier of Cloudflare is plenty.

## Files
| file | what |
|---|---|
| `hub.js` | all the logic (pure JS): presence, mutual-friend rule, room codes, message queues, snapshot coalescing, anti-spoof key |
| `page.js` | the public status page (HTML) served at `/` |
| `worker-single.js` | hub.js + page.js + worker.js in one file (regenerate with `node build-single.js`) |
| `worker.js` | Cloudflare Worker + Durable Object wrapper (one global hub) |
| `wrangler.toml` | Worker config (Durable Object `BlossomHub`, binding `HUB`) |
| `server.js` | run the same hub locally: `node server.js [port]` (default 8787) |
| `test.js` | `node test.js` — hub unit tests |

## Deploy (once)
```sh
cd 3ds/bd/relay
npx wrangler login
npx wrangler deploy          # prints https://bdonlinerelay.<your-subdomain>.workers.dev (the game defaults to https://bdonlinerelay.codymkw.workers.dev/)
```
Opening that address in a browser should say "Blossom Drop relay is running."

## Point the game at it
* **Per console (no rebuild):** create `sdmc:/3ds/BlossomDrop/online.txt` containing one line, the URL (with `https://`, ending in `/`).
* **Or bake it in:** add `-DBD_RELAY_URL='"https://…/"'` to the CFLAGS in `3ds/bd/Makefile` (the CI build uses the default in `bd_net.c`).
* Desktop harness: `BD_RELAY=http://localhost:8787/`.
Both friends need the same relay.

## Wire format
Request = lines `key=value`:
`p` principal id · `k` per-install secret · `n` name · `c` character · `s` 0 menu/1 in match · `f` comma list of friend ids (sent every ~20th request) · `r` room code · `a` highest message seq received · `m=<to>|<type>|<data>` (repeatable).
Response = `H` hub epoch · `T` server ms · `E` error · `o=<pid>|<name>|<ch>|<st>` per online mutual friend · `i=<seq>|<from>|<type>|<data>` per queued message.
Message types used by the game: `ch` challenge (data = character) · `ok` accept (character) · `no` decline · `cx` cancel · `go` (`<start time on relay clock>|<host character>`) · `sn` jar snapshot · `at` stones to send · `ov` jar full · `fn` final score · `rm` rematch · `lv` leave.

## Rules the hub enforces
* You only see / can message players who are **mutual** friends (each other's friend ids are in each other's list) or who typed the **same room code**, and who polled within the last 12 s.
* Only the latest `sn` snapshot per sender is kept; queues are capped; messages and fields are length-limited.
* The first console to use a friend id binds it to its secret key while online; someone else claiming that id gets `E=id in use`. (Not real authentication — friend ids aren't secret — but it stops casual impersonation.)

## Testing without a 3DS
Two desktop instances against a local relay (see `3ds/tools/build_bd_sdl.sh`):
```sh
node server.js 8799 &
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy BD_RELAY=http://localhost:8799/ BD_REALTIME=1
BD_PID=1001 BD_NAME=Alice BD_FRIENDS=2002:Bob ../../build/bd_sdl --romfs romfs --gfx ../../build/bd/gfx --save /tmp/a --script "…" &
BD_PID=2002 BD_NAME=Bob   BD_FRIENDS=1001:Alice ../../build/bd_sdl … --save /tmp/b --script "…" &
```
Env vars (desktop only): `BD_PID`, `BD_NAME`, `BD_FRIENDS=id:Name,…`, `BD_KBD` (what the keyboard returns), `BD_NONET`, `BD_NOFRD`, `BD_REALTIME` (throttle scripted runs to real time), `BD_SECS` (match length).

## Dashboard-only deploy (no wrangler)
1. Workers & Pages -> Create -> Worker, name it `bdonlinerelay`, paste `worker-single.js`, Deploy.
2. Settings -> Bindings -> Add -> **Durable Object**: variable name `HUB`, class `BlossomHub`, (create the class via the migration: Settings -> Durable Objects, or just use `npx wrangler deploy` which does it from `wrangler.toml`).
Wrangler is the easier path because of the Durable Object migration (`new_sqlite_classes`).

## Status page
`GET /` shows a live page (online players with their characters, live matches with timers, recent activity feed, relay numbers: challenges, accept rate, finished matches, peak online, uptime). It reads `GET /api/status` (JSON) every 3 s. Only names and characters are exposed; friend ids and secret keys never leave the hub. Counters live in the Durable Object's memory, so they reset when it restarts.

## Why the game uses `http://` (not https)
The 3DS's SSL library rejects Cloudflare's certificates (Info screen shows `status D8A0A03C` = "failed to verify the HTTPS server's TLS certificate", even with verification switched off). workers.dev answers plain `http://` just fine, so the game's default relay URL is `http://bdonlinerelay.codymkw.workers.dev/`. Browsers and the status page still use https. Data on the wire is only names, character numbers and match state.
