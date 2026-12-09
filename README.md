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

1. **Install the Shared Bridge:** Set up the single unified Roon Bridge (v2.0.0+, Node.js 24 Alpine Docker container) from the [`pebble-roon-remote` repository](https://github.com/JunderscoreB/pebble-roon-remote#1-install-the-bridge). The same bridge serves both **Roon Remote** and **Roon Face**.
2. **Install Roon Face:** Build with `pebble build` and install (`pebble install --phone <ip>` or sideload the `.pbw` release).
3. **Configure Settings:**
   * Open the **Pebble App** (or **Gravel**) on your phone, find **Roon Face**, and open **Settings**.
   * Enter your **Bridge Host / IP**, **Bridge Port** (default `3000`, or leave blank for standard port `80`/`443` behind an HTTPS reverse proxy), and toggle **Use HTTPS** if connecting over TLS.
   * Customize Font Size, Marquee Scrolling, Touch Gestures, Quiet Time, and Theme, then tap **Save Settings**.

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

* **Project Instructions:** [AGENTS.md](AGENTS.md), [CLAUDE.md](CLAUDE.md) (`@AGENTS.md`), and [.cursor/rules/pebble.mdc](.cursor/rules/pebble.mdc).
* **Pebble Docs for Agents:** Use the machine-readable documentation index at [developer.repebble.com/llms.txt](https://developer.repebble.com/llms.txt), the C API index at [developer.repebble.com/api-index.json](https://developer.repebble.com/api-index.json), and append `.md` to any guide URL (e.g., `https://developer.repebble.com/guides/user-interfaces/layers.md`) for clean Markdown documentation.
* **Official Pebble Agent Skill:** See Core Devices' [pebble-watchface-agent-skill](https://github.com/coredevices/pebble-watchface-agent-skill).
* **AI-Assisted Development Disclosure:** Portions of this codebase were developed and refined with the assistance of generative AI coding tools and verified using the Pebble SDK (`pebble build`, emulator testing, and hardware verification).
