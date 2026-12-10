# Roon Face (Pebble Roon Watchface)

A Pebble watchface for **Pebble Time 2 (`emery`)** and **Pebble Round 2 (`gabbro`)** that displays the time, live Roon playback metadata, and wrist-flick capacitive touch controls via the shared [Pebble Roon Bridge](https://github.com/JunderscoreB/pebble-roon-remote/tree/main/bridge).

### ⌚ Features
* **Live Roon Metadata on Your Watchface:** View the time with an inline Play/Pause clock indicator alongside live Track and Artist metadata, plus the active Zone pill in Gesture Mode.
* **Wrist-Flick Gesture Mode & Touch Controls:** Flick your wrist to wake Gesture Mode (indicated by a glowing border), then tap to Play/Pause, hold (600ms) to Pause All, hold and drag vertically for Volume, swipe left/right for Previous/Next Track, or swipe up/down to switch Zones.
* **Smart Active-Zone Selection:** Automatically jumps to the first actively playing Roon endpoint (alphabetically if multiple zones are playing) when the watchface opens, reconnects, or wakes into Gesture Mode, while preserving manual zone selection during normal polling.
* **Quiet Time & Theme Support:** Respects Quiet Time (hiding music metadata, showing centered clock + dynamic-size date, and pausing hardware wake listeners), supports Dark and Light themes, configurable font sizes, Truncate/Marquee/Word Wrap long-text handling, and optional wrist-flick vibration.
* **Flexible Networking & HTTPS:** Supports custom bridge ports, HTTPS via reverse proxy or native Docker TLS (compatible with Gravel on GrapheneOS), and modern Pebble SDK manifest v2 permissions (`LocalNetwork`, `Internet`).

---

### How to Install & Configure

1. **Install the Shared Bridge:** Set up the single unified Roon Bridge (v2.0.0+, Node.js 24 Alpine Docker container) from the [`pebble-roon-remote/bridge` folder](https://github.com/JunderscoreB/pebble-roon-remote/tree/main/bridge) (see full [Bridge setup instructions](https://github.com/JunderscoreB/pebble-roon-remote#1-install-the-bridge)). The same bridge serves both **Roon Remote** and **Roon Face**.
2. **Install Roon Face:**
   * **[Download from the Pebble App Store](https://apps.repebble.com/6f5adb17452d4cd8ade10c6f)**, sideload the latest `.pbw` from [GitHub Releases](https://github.com/JunderscoreB/pebble-roon-watchface/releases/latest), or build locally with `pebble build && pebble install --phone <ip>`.
3. **Configure Settings:**
   * Open the **Pebble App** (or **Gravel**) on your phone, find **Roon Face**, and open **Settings**.
   * Enter your **Bridge Host / IP**, **Bridge Port** (default `3000`, or leave blank for standard port `80`/`443` behind an HTTPS reverse proxy), and toggle **Use HTTPS** if connecting over TLS.
   * Customize Font Size, Long Text Handling, Touch Gestures, Wrist Flick Wake (`Single Flick (Smart)` or `Double Flick`), Quiet Time, and Theme, then tap **Save Settings**.

> **Note on Touchscreen Controls (Stock vs. Patched PebbleOS):** On stock PebbleOS, Roon Face displays live Now Playing metadata, inline Play/Pause/Colon status, Quiet Time date view, and wrist-flick zone peek, but direct touchscreen playback controls require patched PebbleOS (stock firmware blocks raw watchface touch input). You can install a [pre-built patched PebbleOS release](https://github.com/JunderscoreB/PebbleOS/releases/latest), [patch PebbleOS yourself](https://forum.repebble.com/t/guide-enabling-touchscreen-support-for-watchfaces-on-pebbleos/1741), or stay on stock PebbleOS and assign the companion **[Roon Remote](https://apps.repebble.com/roon-remote-for-pebble_696edc515cd4fc0009ce6f5c)** watchapp to a Pebble **Quick Launch** button for instant controls from the watchface.

---

### 🕹️ Gesture Controls (Emery & Gabbro)
* **Wrist Flick:** Wake / dismiss Gesture Mode (jumps to the first actively playing Roon zone on wake).
* **Tap Screen (lower area):** Play / Pause.
* **Tap Top Area:** Exit Gesture Mode.
* **Touch & Hold (600ms) & Release:** Pause All Zones.
* **Hold (400ms) & Drag Up / Down:** Adjust Volume (then swipe up/down while volume is shown for follow-up steps, or tap to dismiss).
* **Swipe Left / Right:** Next / Previous Track.
* **Swipe Up / Down:** Next / Previous Zone.

---

### 🛠 Building & Developing

```sh
pebble build                          # build for emery and gabbro
pebble install --emulator emery       # install on Pebble Time 2 emulator
pebble install --emulator gabbro      # install on Pebble Round 2 emulator
pebble install --phone <ip>           # install to a paired phone
```

#### 🤖 Building with AI Agents
This repository follows the official [RePebble Building with AI Agents Guide](https://developer.repebble.com/guides/ai-agents/) and includes preconfigured project instructions for AI coding assistants (such as Claude Code, Cursor, Codex, and Antigravity):

* **Project Instructions:** [AGENTS.md](AGENTS.md) and [CLAUDE.md](CLAUDE.md) (`@AGENTS.md`).
* **Pebble Docs for Agents:** Use the machine-readable documentation index at [developer.repebble.com/llms.txt](https://developer.repebble.com/llms.txt), the C API index at [developer.repebble.com/api-index.json](https://developer.repebble.com/api-index.json), and append `.md` to any guide URL (e.g., `https://developer.repebble.com/guides/user-interfaces/layers.md`) for clean Markdown documentation.
* **Official Pebble Agent Skill:** See Core Devices' [pebble-watchface-agent-skill](https://github.com/coredevices/pebble-watchface-agent-skill).
* **AI-Assisted Development Disclosure:** Portions of this codebase were developed and refined with the assistance of generative AI coding tools and verified using the Pebble SDK (`pebble build`, emulator testing, and hardware verification).
