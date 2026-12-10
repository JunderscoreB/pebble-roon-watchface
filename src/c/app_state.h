/*
 * Pebble Roon Face - Shared State
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 */

#pragma once
#include <pebble.h>

#define ENABLE_VOLUME 1
#define VOLUME_STEP 1

// Timing configurations
#define GLOW_FRAME_INTERVAL_MS 60
#define GESTURE_MODE_TIMEOUT_MS 5000
#define VOLUME_MODE_TIMEOUT_MS 5000

// AppMessage Keys (aligned with pebble-roon-remote)
#define KEY_COMMAND 0
#define KEY_ZONE_NAME 1
#define KEY_TRACK 2
#define KEY_ARTIST 3
#define KEY_IS_PLAYING 4
#define KEY_VOLUME_VAL 5
#define KEY_IS_FIXED 6
#define KEY_ERROR 7
#define KEY_FONT_SIZE 8
#define KEY_SCROLL_TEXT 9
#define KEY_ENABLE_TOUCH 12
#define KEY_THEME 14
#define KEY_RESPECT_QUIET_TIME 16
#define KEY_ENABLE_FLICK_VIBES 20
#define KEY_VOLUME_MAX 21
#define KEY_FLICK_WAKE_MODE 22

// Persistence Keys
#define PERSIST_KEY_FONT 0
#define PERSIST_KEY_SCROLL 1
#define PERSIST_KEY_TOUCH 4
#define PERSIST_KEY_QUIET_TIME 5
#define PERSIST_KEY_THEME 6
#define PERSIST_KEY_FLICK_VIBES 7
#define PERSIST_KEY_FLICK_WAKE_MODE 8

typedef enum {
  MODE_TRACK,
  MODE_ZONE,
  MODE_ERROR
} AppMode;

typedef enum {
  ERROR_KIND_NONE = 0,
  ERROR_KIND_BRIDGE,
  ERROR_KIND_PHONE
} ErrorKind;

typedef struct {
  AppMode mode;
  ErrorKind error_kind;
  bool is_checking;

  int font_size;
  int scroll_mode;
  bool enable_touch;
  bool respect_quiet_time;
  int theme;
  bool enable_flick_vibes;
  int flick_wake_mode;

  bool gesture_mode_active;
  bool btns_locked;
  bool is_touching;
  bool is_playing;
  bool is_fixed;
  bool app_in_focus;
  int volume;
  int volume_max;

  char track_buf[128];
  char artist_buf[128];
  char zone_buf[64];
  char vol_buf[32];

  bool ignore_play_updates;
  bool ignore_vol_updates;
  bool is_flashing_vol;

  Window *window;
  bool window_loaded;
} AppState;

extern AppState g_state;

// --- App Lifecycle (main.c) ---
void app_update_subscriptions(void);

// --- User Interface Engine (ui.c) ---
void ui_window_load(Window *window);
void ui_window_unload(Window *window);
void ui_update(void);
void ui_apply_theme(void);
void ui_apply_layout(void);
void ui_apply_fonts(void);
void ui_start_marquee(void);
void ui_stop_marquee(void);
bool ui_is_marquee_running(void);
void ui_set_glow_active(bool active);
void ui_flash_volume(int ms);
void ui_pause_vol_flash_timer(void);
void ui_cancel_vol_flash(void);
void ui_show_temporary_message(const char *track, const char *artist);
void ui_tick_handler(struct tm *tick_time);

// --- Bridge Communication (comm.c) ---
void comm_init(void);
void comm_deinit(void);
void comm_send_command(const char *cmd);
void comm_check_connection(void);

// --- Input & Gesture Engine (input.c) ---
void input_init(Window *window);
void input_deinit(void);
void input_enter_gesture_mode(void);
void input_extend_gesture_mode(void);
void input_exit_gesture_mode(void);
void input_exit_gesture_mode_deliberate(void);
void accel_tap_handler(AccelAxisType axis, int32_t direction);
