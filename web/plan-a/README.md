# Plan A HUD prototype

Static DOM/Canvas2D HUD for the Emscripten client (Plan A). No framework, no
build step, plain ES modules. It renders the frozen bridge state from
`docs/web/contracts.md` and can run before the wasm bridge exists.

## Run

```sh
cd EmptyEpsilon/web/plan-a
python3 -m http.server 8123 --bind 127.0.0.1
# open http://127.0.0.1:8123/index.html?mock=1&server=ws://127.0.0.1:35666/ee&position=helms
```

Query parameters: `server`, `position`, `wasm=1` (load the real Emscripten
bridge), `assets=1` (load the core asset group), and `mock=1` (deterministic
demo state). Without `mock=1` and without a native bridge the HUD shows
`disconnected`. The server password is read from the `ee.server_password`
sessionStorage key, never from the URL; the launcher writes it there before
navigating to `render.html`.

The WASM GUI client also accepts `lang=<locale>`, mapped to the `language`
preference (for example `&lang=fr`). This is the only URL parameter allowed to
override `options.ini`; other preference-like parameters are ignored.

In WASM GUI mode the real game menus are unreachable. The client stays on the
selected crew screen, or on a client-owned `Connecting...` status screen while
it reconnects. Server disconnects and ship destruction both reconnect
automatically.

For LAN clients, serve the packaged client over HTTPS and proxy the WebSocket
as WSS. The repository's Caddy setup is documented in `docs/web/lan-clients.md`.

`launcher.html` is the PWA start page. It accepts server, optional port, crew
screen, optional password, ship callsign, optional language, and an
auto-connect toggle. It stores non-password settings in `localStorage` and the
optional password in `sessionStorage` (never the URL), lists public servers
through `/master-list`, and launches `render.html`. The manifest, icons, and
service worker make the launcher installable in Chrome.

Without auto-connect, the client uses the native ship/crew selection screens.
With `autoconnect=1`, it claims the requested ship, stays on the selected crew
screen, and reconnects automatically without exposing ship selection.

The radar has a **Heading up / North up** toggle, matching the native game's
radar auto-rotate option. Plan A implements Helm, Weapons and Power control
panels; other crew positions are disabled. Energy is raw reactor units, impulse
is -1..1, system power is 0..3 (0–300%), and the missile-tube list comes from
the ship's replicated mounts.

## Bridge hooks

`window.EE`:

- `EE.getState()` — returns a bridge state object (parsed JSON).
- `EE.sendCommand(envelopeOrJson)` — validates against the contract whitelist
  and forwards it; returns the bridge response (`{ ok: false, error: ... }` on
  rejection).
- `EE.onCommand((envelope, response) => ...)` — observe dispatched commands.
- `EE.history`, `EE.mode` (`native` | `mock` | `offline`), `EE.bridgeVersion`.

Native bridge detection order (`app.js`):

1. `Module.eeBridge = { getState(), sendCommand(json) }` (JS glue).
2. `Module.ccall('ee_bridge_get_state', 'string', [], [])` and
   `Module.ccall('ee_bridge_send_command', 'string', ['string'], [json])`.
3. Aliases `ee_get_state_json` / `ee_send_command`.

If the wasm build exports different symbol names, update
`GET_STATE_EXPORTS` / `SEND_COMMAND_EXPORTS` in `app.js`.

## Tests

```sh
cd EmptyEpsilon/tests/e2e/plan-a
npm install
npx playwright install chromium   # once, if no browser cache exists
npx playwright test
```

The Playwright config starts `python3 -m http.server` on port 8123 serving
`EmptyEpsilon/web/plan-a` (override with `EE_E2E_PORT` / `EE_STATIC_SERVER`).

## Notes

- `heading` is compass degrees (0 = north, clockwise); the bridge converts to
  EmptyEpsilon's rotation convention for `commandTargetRotation`.
- `energy`/`energy_max` are raw reactor units.
- `impulse` is -1..1; negative values are reverse thrust.
- `systems.*` is raw `power_level` 0..3; the server may clamp or disable
  overpowering.
- `tubes` is the replicated missile-mount list; the tube selector is generated
  from it.
- Crew selection sends `{ "cmd": "position", "value": "weapons" }`; supported
  positions are Helm (`helms`/`singlepilot`), Weapons (`weapons`/`tactical`/
  `beamweapons`/`missileweapons`), and Power (`engineering`/`engineering+`/
  `damagecontrol`/`powermanagement`). Other pills are disabled.
- Ship selection (`{ "cmd": "ship" }`) is supported by the bridge but not yet
  exposed in the HUD.
