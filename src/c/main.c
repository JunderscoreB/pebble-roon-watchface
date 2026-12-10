/*
 * Pebble Roon Face - Entry & Watchface Lifecycle
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 */

#include <pebble.h>
#include "app_state.h"

AppState g_state;

static void bluetooth_callback(bool connected) {
  if (connected) {
    if (g_state.mode == MODE_ERROR) {
      g_state.error_kind = ERROR_KIND_NONE;
      comm_check_connection();
    } else if (g_state.window_loaded) {
      comm_send_command("launch");
    }
  } else {
    g_state.mode = MODE_ERROR;
    g_state.error_kind = ERROR_KIND_PHONE;
    g_state.is_checking = false;
    ui_update();
  }
}

static void focus_handler(bool in_focus) {
  g_state.app_in_focus = in_focus;
  if (in_focus) {
    if (g_state.scroll_mode == 1 && g_state.gesture_mode_active) {
      ui_start_marquee();
    }
    ui_update();
  } else {
    ui_stop_marquee();
  }
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  if (units_changed & (MINUTE_UNIT | DAY_UNIT)) {
    app_update_subscriptions();
    ui_tick_handler(tick_time);
  }
}

void app_update_subscriptions(void) {
  bool quiet_time_enforced = g_state.respect_quiet_time && quiet_time_is_active();
  bool should_enable = g_state.enable_touch && !quiet_time_enforced;

  if (should_enable) {
    // Only subscribe to the accelerometer at rest; touch subscribes dynamically in Gesture Mode.
    accel_tap_service_subscribe(accel_tap_handler);
  } else {
    accel_tap_service_unsubscribe();
    if (g_state.gesture_mode_active) {
      input_exit_gesture_mode();
    }
  }
}

static int read_persisted_int_or_bool(uint32_t key, int default_val) {
  if (!persist_exists(key)) return default_val;
  if (persist_get_size(key) == (int)sizeof(bool)) {
    return persist_read_bool(key) ? 1 : 0;
  }
  return persist_read_int(key);
}

static void init(void) {
  g_state.mode = MODE_TRACK;
  g_state.error_kind = ERROR_KIND_NONE;
  g_state.is_checking = false;
  g_state.font_size = 1;
  g_state.scroll_mode = 0;
  g_state.enable_touch = true;
  g_state.respect_quiet_time = true;
  g_state.theme = 0;
  g_state.enable_flick_vibes = true;
  g_state.flick_wake_mode = 0;
  g_state.app_in_focus = true;
  g_state.volume = -1;
  g_state.volume_max = 100;
  snprintf(g_state.track_buf, sizeof(g_state.track_buf), "Loading...");

  if (persist_exists(PERSIST_KEY_FONT)) g_state.font_size = persist_read_int(PERSIST_KEY_FONT);
  g_state.scroll_mode = read_persisted_int_or_bool(PERSIST_KEY_SCROLL, 0);
  if (persist_exists(PERSIST_KEY_TOUCH)) g_state.enable_touch = persist_read_bool(PERSIST_KEY_TOUCH);
  if (persist_exists(PERSIST_KEY_QUIET_TIME)) g_state.respect_quiet_time = persist_read_bool(PERSIST_KEY_QUIET_TIME);
  g_state.theme = read_persisted_int_or_bool(PERSIST_KEY_THEME, 0);
  if (persist_exists(PERSIST_KEY_FLICK_VIBES)) g_state.enable_flick_vibes = persist_read_bool(PERSIST_KEY_FLICK_VIBES);
  if (persist_exists(PERSIST_KEY_FLICK_WAKE_MODE)) g_state.flick_wake_mode = persist_read_int(PERSIST_KEY_FLICK_WAKE_MODE);

  g_state.window = window_create();
  window_set_window_handlers(g_state.window, (WindowHandlers) {
    .load = ui_window_load,
    .unload = ui_window_unload
  });

  app_focus_service_subscribe_handlers((AppFocusHandlers){
    .will_focus = focus_handler,
    .did_focus = focus_handler
  });

  tick_timer_service_subscribe(MINUTE_UNIT | DAY_UNIT, tick_handler);
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = bluetooth_callback
  });

  input_init(g_state.window);
  comm_init();

  app_update_subscriptions();

  window_stack_push(g_state.window, true);

  if (!connection_service_peek_pebble_app_connection()) {
    g_state.mode = MODE_ERROR;
    g_state.error_kind = ERROR_KIND_PHONE;
    g_state.is_checking = false;
    ui_update();
  } else {
    comm_send_command("launch");
  }
}

static void deinit(void) {
  app_focus_service_unsubscribe();
  tick_timer_service_unsubscribe();
  accel_tap_service_unsubscribe();
  connection_service_unsubscribe();

  input_deinit();
  comm_deinit();

  window_destroy(g_state.window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
