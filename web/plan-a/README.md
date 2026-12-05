# Plan A station client

Headless wasm + HTML/CSS/Canvas2D browser client. It never creates an SDL
window or GPU device, so it works without WebGPU. The native desktop client and
the legacy WebGPU browser GUI are separate and unchanged.

## Build and package

```sh
./scripts/build-plan-a.sh
./scripts/package-plan-a.sh
```

The wasm build uses `WITH_WEBGPU=0` and the stable SDL3 release. The package
contains only the `core` and `gui` asset groups: stock theme files, fonts, GUI
images, radar images, and locale data. Mesh, skybox, and mode packs are omitted.

## Run

Serve `EmptyEpsilon/_build_web_plan_a` over HTTP/HTTPS and open
`client.html?server=ws://host:port/ee`. The PWA launcher uses the same page.
Without `autoconnect=1`, the client lists the server's player ships and crew
positions; with `autoconnect=1` it claims the requested ship and station.

The frontend loads `resources/gui/<theme>.theme.txt` unchanged at runtime and
maps the EE theme elements (`button`, `panel`, `slider`, `progressbar`,
`keyvalue`, `radar`, etc.) to DOM controls. It also supports the
`default-bebas` theme.

Implemented station surfaces:

- Helms, single pilot, tactical
- Weapons, beam weapons, missile weapons
- Science, target analysis (3D model omitted)
- Engineering, engineering+, power management, damage control
- Relay, operations, comms, ship's log
- Database (3D preview omitted)
- Docking bay (docked entities shown as radar traces)
- Strategic map, spectator map, radar
- Briefing pages, drone operations

The main-screen viewport and probe camera are intentionally not part of this
client. Docking bay and target analysis omit their 3D views while keeping their
2D controls and data.

### Example

Use Plan A with two processes: a native game server, and a static server for the packaged browser client.

1. Build the native server

From the repo root:

```
cd ~/git/emptyepsilon-compile
cmake -S EmptyEpsilon -B EmptyEpsilon/_build -G Ninja \
  -DCMAKE_INSTALL_PREFIX=. \
  -DCPACK_GENERATOR=DragNDrop \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build EmptyEpsilon/_build --target install
```

Start a server and load a scenario:

```
EmptyEpsilon/_build/EmptyEpsilon.app/Contents/MacOS/EmptyEpsilon \
  server_port=35666 \
  websocket_port=35667
```

In the native window, start or load a scenario as usual. The browser client joins over ws://127.0.0.1:35667/ee.

2. Build and package Plan A

```
source ~/emsdk/emsdk_env.sh
./scripts/build-plan-a.sh
./scripts/package-plan-a.sh
```

Output goes to:

```
EmptyEpsilon/_build_web_plan_a
```

This is the headless/no-WebGPU build. It uses the stock EmptyEpsilon themes and GUI assets.

3. Serve the packaged client

For local testing, plain HTTP on localhost is fine:

```
python3 -m http.server 8123 \
  --bind 127.0.0.1 \
  --directory EmptyEpsilon/_build_web_plan_a
```

Open:

```
http://127.0.0.1:8123/launcher.html
```

Or connect directly:

```
http://127.0.0.1:8123/client.html?server=ws://127.0.0.1:35667/ee
```

4. Using the launcher

In the launcher:

- Server: 127.0.0.1
- Port: 35667
- Crew position: helms, weapons, engineering, etc.
- Ship callsign: optional, for example TEST-1
- Password: server password if one is set
- Language: optional
- Auto-connect: skips ship/crew selection and stays on the selected station
- Click Launch to open client.html.

Without auto-connect, the client shows the ship list and crew-position picker. Choose a ship, then a station.

5. Useful URL parameters

```
client.html?server=ws://127.0.0.1:35667/ee&position=helms
client.html?server=ws://127.0.0.1:35667/ee&ship=TEST-1&position=helms&autoconnect=1
```

The launcher stores the server password in per-tab sessionStorage; it is not put in the URL.

#### Notes

- client.html is the Plan A station client.
- launcher.html is the PWA start page.
- index.html redirects to client.html.
- For LAN/HTTPS use Caddy. The Caddy default currently serves the WebGPU package, so for Plan A set:

  ```
  EE_WEB_ROOT="$PWD/EmptyEpsilon/_build_web_plan_a" \
      ./scripts/caddy/run-caddy.sh
  ```

  or serve `_build_web_plan_a` with any HTTPS static server.

## Bridge

`window.EE` exposes `getState()`, `getDatabase()`, `sendCommand(envelope)`,
`onCommand(listener)`, `history`, and `mode`. The native bridge is discovered
through `Module.eeBridge`, `Module.ccall`, or the legacy `ee_get_state_json`
aliases. Per-frame state is version 2; database entries are fetched separately
with `ee_bridge_get_database()`.

## Tests

```sh
./scripts/test-web.sh
```

Chromium, Firefox, and WebKit run against a native server fixture. The test
covers pre-main asset installation, connection, ship/crew selection, station
rendering, reconnect, and bridge commands.
