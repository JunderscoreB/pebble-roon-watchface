module.exports = [
  {
    "type": "heading",
    "defaultValue": "Roon Face Config"
  },
  {
    "type": "section",
    "items": [
      {
        "type": "heading",
        "defaultValue": "Bridge Connection"
      },
      {
        "type": "input",
        "messageKey": "bridge_ip",
        "defaultValue": "192.168.1.50",
        "label": "Bridge Host / IP",
        "description": "IP address or hostname (e.g. 192.168.1.50 or roon.example.com).",
        "attributes": {
          "placeholder": "e.g. 192.168.1.50 or roon.example.com"
        }
      },
      {
        "type": "input",
        "messageKey": "bridge_port",
        "defaultValue": "3000",
        "label": "Bridge Port",
        "description": "Leave blank to use the standard port (80 for HTTP, 443 for HTTPS).",
        "attributes": {
          "placeholder": "3000 (or blank for 80/443)",
          "type": "number"
        }
      },
      {
        "type": "toggle",
        "messageKey": "bridge_https",
        "defaultValue": false,
        "label": "Use HTTPS",
        "description": "Connect over HTTPS (required by some clients such as Gravel on GrapheneOS)."
      }
    ]
  },
  {
    "type": "section",
    "items": [
      {
        "type": "heading",
        "defaultValue": "Watchface UI"
      },
      {
        "type": "select",
        "messageKey": "theme",
        "defaultValue": "0",
        "label": "Theme",
        "options": [
          { "label": "Dark", "value": "0" },
          { "label": "Light", "value": "1" }
        ]
      },
      {
        "type": "select",
        "messageKey": "font_size",
        "defaultValue": "1",
        "label": "Font Size",
        "options": [
          { "label": "Small", "value": "0" },
          { "label": "Normal", "value": "1" },
          { "label": "Large", "value": "2" }
        ]
      },
      {
        "type": "select",
        "messageKey": "scroll_text",
        "defaultValue": "0",
        "label": "Long Text Handling",
        "options": [
          { "label": "Truncate (Ellipsis)", "value": "0" },
          { "label": "Marquee (Scroll)", "value": "1" },
          { "label": "Word Wrap (Multi-line)", "value": "2" }
        ]
      },
      {
        "type": "toggle",
        "messageKey": "enable_touch",
        "defaultValue": true,
        "label": "Enable Touch Gestures"
      },
      {
        "type": "select",
        "messageKey": "flick_wake_mode",
        "defaultValue": "0",
        "label": "Wrist Flick Wake",
        "description": "Smart verifies the watch is held face-up; Double Flick requires two quick flicks to prevent accidental wakes.",
        "options": [
          { "label": "Single Flick (Smart)", "value": "0" },
          { "label": "Double Flick", "value": "1" }
        ]
      },
      {
        "type": "toggle",
        "messageKey": "enable_flick_vibes",
        "defaultValue": true,
        "label": "Vibrate on Wrist Flick",
        "description": "Provide a tactile vibration when entering or exiting Gesture Mode."
      },
      {
        "type": "toggle",
        "messageKey": "respect_quiet_time",
        "defaultValue": true,
        "label": "Respect Quiet Time"
      }
    ]
  },
  {
    "type": "submit",
    "defaultValue": "Save Settings"
  }
];
