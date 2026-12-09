## Project Overview

**Roon Face** (`roon-watchface`) is a Pebble watchface written in C with a PebbleKit JS companion (`src/pkjs/`) using `@rebble/clay` for configuration. It displays the time with an inline Play/Pause clock indicator, date (during Quiet Time or resting disconnect), and live Roon playback metadata, and wakes into a wrist-flick Gesture Control Mode with a pulsing perimeter glow and capacitive touch playback, zone, and volume controls.

It connects to the single shared **Pebble Roon Bridge** maintained in the companion `pebble-roon-remote` repository (`bridge/`, Node.js 24 Alpine Docker container, v2.0.0+). Do **not** duplicate the bridge server into this repository.

## Supported Platforms & SDK

The watchface targets capacitive touch Pebble platforms listed in `package.json` (`sdkVersion: "3"`, `manifestVersion: 2`):
- `emery` (Pebble Time 2 — 200×228 rectangular color, capacitive touch)
- `gabbro` (Pebble Round 2 — 260×260 round color, capacitive touch)

Check the active installed Pebble SDK version locally with `pebble sdk list`. Alloy (embedded JavaScript) is not used; this project is a C + PebbleKit JS watchface.

## Commands

```bash
# Check active Pebble SDK version
pebble sdk list

# Build the watchface for all targetPlatforms (emery, gabbro)
pebble build

# Clean build artifacts
pebble clean

# Install on a specific emulator
pebble install --emulator emery
pebble install --emulator gabbro

# Capture a screenshot of the running emulator
pebble screenshot --emulator emery --scale 6 --no-open screenshot.png
pebble screenshot --emulator gabbro --scale 6 --no-open screenshot.png

# Recover from a stuck or stale emulator state
pebble kill
pebble wipe

# Validate PKJS syntax locally
node --check src/pkjs/index.js
```

If you need more information on the `pebble` command or a sub-command, append `--help`.

## Verify Your Work

After every watchface change, build, install on both `emery` and `gabbro` emulators, visually inspect screenshots, and check logs. Do not stop at a successful build.

```bash
pebble build
pebble install --emulator emery --logs   # streams APP_LOG output; Ctrl-C once the watchface is up
pebble screenshot --emulator emery --scale 6 --no-open screenshot.png   # inspect screenshot.png
pebble install --emulator gabbro
pebble screenshot --emulator gabbro --scale 6 --no-open screenshot.png  # verify round layout too
```

`pebble logs --emulator emery` streams until Ctrl-C, so run it in a second terminal or in the background while interacting with the watchface, and stop it before moving on.

Only keep a connection open (`pebble logs`, `--logs`) while you actually need its output. On a physical watch (`--phone` / `--cloudpebble`), an open log stream keeps Bluetooth active and drains both watch and phone battery. Leave out `--logs` when you only need to install, and stop any log stream as soon as you have what you need.

If an emulator locks up or serves stale state, run `pebble kill` (and `pebble wipe` if needed) before retrying.

### Headless Environments

If running without a window server (headless Linux, Docker, CI), pass `--vnc` to **all commands that interact with the emulator** (installs, screenshots, and any `emu-*` commands):

```bash
pebble install --emulator emery --vnc
pebble screenshot --emulator emery --vnc --scale 6 --no-open screenshot.png
```

## Project Structure

```
src/c/
  app_state.h        - Shared AppState struct, AppMessage keys, persist keys, module prototypes
  main.c             - Entry point, lifecycle, persistence, focus/Bluetooth/tick subscriptions
  comm.c             - AppMessage inbox/outbox handlers, connection check & 6s watchdog
  input.c            - Wrist-flick Gesture Mode, dynamic touch subscription, touch gestures & volume
  ui.c               - Layout engine, themes, fonts, 1s-paused marquee, word wrap, glow border, volume overlay
  watchface.c/.h     - Clock with inline Play/Pause icon and dynamic-size centered date
src/pkjs/
  index.js           - PebbleKit JS HTTP/HTTPS bridge client, delta diffing, adaptive polling, AppMessage queue
  config.js          - Clay settings schema (Bridge Host/IP, Port, Use HTTPS, UI, Long Text, Quiet Time, Vibes)
resources/           - Dark/light Roon logos, menu icon, Comfortaa-Bold clock font
package.json         - Pebble watchface manifest (`manifestVersion: 2`, `usesPermissions`, `messageKeys`, resources)
wscript              - Waf build script
```

## Architecture & Important Invariants

1. **Manifest v2 Permissions (`package.json`):** This watchface uses `"manifestVersion": 2` with `"usesPermissions": ["LocalNetwork", "Internet"]` so PebbleKit JS can reach both local LAN IPs (`.local`, RFC1918, Tailscale) and user-configured HTTPS reverse proxy domains.
2. **Patched PebbleOS Touch Caveat:** Stock PebbleOS blocks `touch_service_subscribe()` and all hardware button events on watchfaces. Raw touch gestures on this watchface rely on custom patched PebbleOS firmware (which unblocks raw watchface touch subscriptions); hardware buttons remain intercepted by the PebbleOS watchface shell and are not available to the watchface. Standard emulators run stock firmware, so verify touch interactions on patched hardware.
3. **Unified Bridge & Key Alignment:** The watchface talks to the shared `pebble-roon-remote` bridge (`v2.0.0+`, volume step `±1`). Keep XHR request headers limited to `Cache-Control`, keep `bridge_ip`/`bridge_port`/`bridge_https` Clay-only in `localStorage` (not in `messageKeys`), and keep `bridge_port` blank-safe in `src/pkjs/index.js` so reverse proxies on standard `80`/`443` work without appending `:3000`.
4. **Active-Zone Jump on Launch / Gesture Wake:** Opening the watchface (`ready`), reconnecting Bluetooth (`bluetooth_callback`), or waking into Gesture Mode (`idle_false` via wrist flick) triggers `GET /launch`, which jumps to the first actively playing Roon zone in alphabetical order. Normal polling and `status` commands use `GET /status` to preserve manually selected zones.
5. **Power Conservation:** Touch listeners are subscribed only while Gesture Mode is active (`input.c`), accelerometer tap listeners are unsubscribed whenever Touch Gestures are disabled or Quiet Time is enforced, marquee animations only run in active Gesture Mode while focused, and PKJS delta-diffs payloads and throttles/pauses polling when resting.

## SDK Documentation

The official Pebble SDK documentation is available at https://developer.repebble.com.

- **Agent Index:** https://developer.repebble.com/llms.txt — machine-readable index of every documentation page with summaries, SDK versions, and platforms. Use this to discover relevant guides.
- **API Symbol Index:** https://developer.repebble.com/api-index.json — structured C/SDK symbol index for verifying exact function signatures, types, and platform availability.
- **Markdown Pages:** Append `.md` to any documentation URL (replacing the trailing `/` or `/index.html`) to fetch clean Markdown without HTML navigation clutter, e.g. `https://developer.repebble.com/guides/user-interfaces/layers.md`. Prefer `.md` when fetching docs.
- **AI Agents Guide:** https://developer.repebble.com/guides/ai-agents/ (`https://developer.repebble.com/guides/ai-agents.md`)
- **Official Pebble Agent Skill:** https://github.com/coredevices/pebble-watchface-agent-skill

Key Entry Points:
- https://developer.repebble.com/tutorials/watchface-tutorial/part1.md — Watchface fundamentals
- https://developer.repebble.com/guides/user-interfaces/layers.md — UI foundations
- https://developer.repebble.com/guides/communication/using-pebblekit-js.md — PebbleKit JS & AppMessage

## AI Interaction & Code Review Guidelines

- Cross-check Pebble C APIs against the live SDK headers, `https://developer.repebble.com/api-index.json`, and `https://developer.repebble.com/llms.txt` (`.md` docs) rather than guessing function signatures or platform macros.
- After UI changes, inspect screenshots on both `emery` (rectangular) and `gabbro` (round) in both Dark and Light themes, and verify Quiet Time / resting clock centering.
- When changing PKJS networking behavior, verify HTTP and HTTPS URL construction (blank ports, custom ports, subpaths) against the shared bridge's CORS headers.
- Do not commit temporary screenshots, `node_modules/`, or `build/` outputs.
