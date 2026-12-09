/*
 * Pebble Roon Face - Touch & Gesture Input Engine
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 */

#include <pebble.h>
#include <stdlib.h>
#include "app_state.h"

#define RECT_SCALE_Y(val, h) (((val) * (h)) / 168)
#define ROUND_SCALE_Y(val, h) (((val) * (h)) / 180)
#define NATIVE_Y(rect_y, round_y, h) PBL_IF_ROUND_ELSE(ROUND_SCALE_Y(round_y, h), RECT_SCALE_Y(rect_y, h))

static AppTimer *s_playpause_delay_timer = NULL;
static AppTimer *s_zone_revert_timer = NULL;
static AppTimer *s_btn_lock_timer = NULL;
static AppTimer *s_gesture_mode_timer = NULL;
static AppTimer *s_touch_hold_timer = NULL;
static AppTimer *s_vol_ready_timer = NULL;
static AppTimer *s_play_ignore_timer = NULL;
static AppTimer *s_check_cooldown_timer = NULL;

static bool s_check_cooldown = false;
static bool s_touch_subscribed = false;

#if ENABLE_VOLUME
static AppTimer *s_vol_ignore_timer = NULL;
static int16_t s_last_vol_y = -1;
static bool s_volume_mode_ready = false;
static bool s_volume_mode_active = false;
static int16_t s_touch_start_x = -1;
static int16_t s_touch_start_y = -1;
static int16_t s_touch_current_x = -1;
static int16_t s_touch_current_y = -1;
static bool s_touch_held = false;
#endif

static void touch_handler(const TouchEvent *event, void *context);

static void set_touch_subscription(bool subscribe) {
  if (!touch_service_is_enabled()) {
    s_touch_subscribed = false;
    return;
  }
  if (subscribe && !s_touch_subscribed) {
    touch_service_subscribe(touch_handler, NULL);
    s_touch_subscribed = true;
  } else if (!subscribe && s_touch_subscribed) {
    touch_service_unsubscribe();
    s_touch_subscribed = false;
  }
}

static void btn_unlock_cb(void *data) {
  g_state.btns_locked = false;
  s_btn_lock_timer = NULL;
}

static void lock_buttons_temporarily(int delay_ms) {
  g_state.btns_locked = true;
  if (s_btn_lock_timer) app_timer_cancel(s_btn_lock_timer);
  s_btn_lock_timer = app_timer_register(delay_ms, btn_unlock_cb, NULL);
}

static void zone_revert_callback(void *data) {
  s_zone_revert_timer = NULL;
  if (g_state.mode == MODE_ZONE) {
    g_state.mode = MODE_TRACK;
    ui_update();
  }
}

static void input_reset_zone_timer(void) {
  if (s_zone_revert_timer) app_timer_cancel(s_zone_revert_timer);
  s_zone_revert_timer = app_timer_register(8000, zone_revert_callback, NULL);
}

static void input_cancel_zone_timer(void) {
  if (s_zone_revert_timer) {
    app_timer_cancel(s_zone_revert_timer);
    s_zone_revert_timer = NULL;
  }
}

#if ENABLE_VOLUME
static void vol_ignore_cb(void *data) {
  g_state.ignore_vol_updates = false;
  s_vol_ignore_timer = NULL;
}

static void input_lock_volume_updates(void) {
  g_state.ignore_vol_updates = true;
  if (s_vol_ignore_timer) app_timer_cancel(s_vol_ignore_timer);
  s_vol_ignore_timer = app_timer_register(1500, vol_ignore_cb, NULL);
}
#endif

static void play_ignore_cb(void *data) {
  g_state.ignore_play_updates = false;
  s_play_ignore_timer = NULL;
}

static void send_playpause_cb(void *data) {
  s_playpause_delay_timer = NULL;
  comm_send_command("playpause");
}

static void input_trigger_optimistic_playpause(void) {
  g_state.is_playing = !g_state.is_playing;
  g_state.ignore_play_updates = true;
  if (s_play_ignore_timer) app_timer_cancel(s_play_ignore_timer);
  s_play_ignore_timer = app_timer_register(2000, play_ignore_cb, NULL);

  ui_update();
  vibes_short_pulse();
  if (s_playpause_delay_timer) app_timer_cancel(s_playpause_delay_timer);
  s_playpause_delay_timer = app_timer_register(100, send_playpause_cb, NULL);
}

static void check_cooldown_cb(void *data) {
  s_check_cooldown = false;
  s_check_cooldown_timer = NULL;
}

static void input_trigger_check(void) {
  if (g_state.is_checking || s_check_cooldown) return;
  s_check_cooldown = true;
  if (s_check_cooldown_timer) app_timer_cancel(s_check_cooldown_timer);
  s_check_cooldown_timer = app_timer_register(2000, check_cooldown_cb, NULL);
  comm_check_connection();
  input_extend_gesture_mode();
}

static void end_gesture_mode_cb(void *data) {
  s_gesture_mode_timer = NULL;
  input_exit_gesture_mode();
}

void input_extend_gesture_mode(void) {
  if (!g_state.is_touching && g_state.gesture_mode_active) {
    if (s_gesture_mode_timer) {
      app_timer_reschedule(s_gesture_mode_timer, GESTURE_MODE_TIMEOUT_MS);
    } else {
      s_gesture_mode_timer = app_timer_register(GESTURE_MODE_TIMEOUT_MS, end_gesture_mode_cb, NULL);
    }
  }
}

void input_enter_gesture_mode(void) {
  if (!g_state.gesture_mode_active) {
    light_enable_interaction();

    g_state.gesture_mode_active = true;
    if (g_state.enable_flick_vibes) {
      vibes_short_pulse();
    }

    if (g_state.enable_touch) {
      set_touch_subscription(true);
    }

    ui_set_glow_active(true);
    ui_stop_marquee();
    ui_apply_layout();
    ui_update();

    if (g_state.mode == MODE_ERROR) {
      input_trigger_check();
    } else {
      comm_send_command("idle_false");
      if (g_state.scroll_mode == 1) {
        ui_start_marquee();
      }
    }
  }
  input_extend_gesture_mode();
}

void input_exit_gesture_mode(void) {
  if (s_gesture_mode_timer) {
    app_timer_cancel(s_gesture_mode_timer);
    s_gesture_mode_timer = NULL;
  }
  if (s_touch_hold_timer) {
    app_timer_cancel(s_touch_hold_timer);
    s_touch_hold_timer = NULL;
  }
  if (s_vol_ready_timer) {
    app_timer_cancel(s_vol_ready_timer);
    s_vol_ready_timer = NULL;
  }

  g_state.gesture_mode_active = false;
  g_state.is_touching = false;
  if (g_state.mode == MODE_ZONE) {
    input_cancel_zone_timer();
    g_state.mode = MODE_TRACK;
  }

  ui_cancel_vol_flash();
  set_touch_subscription(false);
  ui_set_glow_active(false);

  ui_stop_marquee();
  ui_apply_layout();
  ui_update();

  if (g_state.mode != MODE_ERROR) {
    comm_send_command("idle_true");
  }
}

#if ENABLE_VOLUME
static void touch_hold_cb(void *data) {
  s_touch_hold_timer = NULL;
  s_touch_held = true;
  vibes_long_pulse();
}

static void vol_drag_ready_cb(void *data) {
  s_vol_ready_timer = NULL;
  s_volume_mode_ready = true;
}

static void touch_handler(const TouchEvent *event, void *context) {
  if (!g_state.gesture_mode_active || !g_state.app_in_focus || !g_state.enable_touch) return;

  Layer *root_layer = window_get_root_layer(g_state.window);
  GRect bounds = layer_get_bounds(root_layer);

  if (g_state.mode == MODE_ERROR) {
    if (event->type == TouchEvent_Touchdown) {
      light_enable_interaction();
      if (event->y < NATIVE_Y(50, 60, bounds.size.h)) {
        if (g_state.enable_flick_vibes) {
          vibes_double_pulse();
        }
        input_exit_gesture_mode();
      } else {
        input_trigger_check();
      }
    }
    return;
  }

  if (g_state.btns_locked) return;

  if (event->type == TouchEvent_Touchdown) {
    light_enable_interaction();

    g_state.is_touching = true;
    s_touch_start_x = event->x;
    s_touch_start_y = event->y;
    s_touch_current_x = event->x;
    s_touch_current_y = event->y;
    s_last_vol_y = event->y;

    s_touch_held = false;
    s_volume_mode_ready = false;
    s_volume_mode_active = false;

    if (s_gesture_mode_timer) {
      app_timer_cancel(s_gesture_mode_timer);
      s_gesture_mode_timer = NULL;
    }
    ui_pause_vol_flash_timer();

    if (s_touch_hold_timer) app_timer_cancel(s_touch_hold_timer);
    s_touch_hold_timer = app_timer_register(600, touch_hold_cb, NULL);

    if (s_vol_ready_timer) app_timer_cancel(s_vol_ready_timer);
    s_vol_ready_timer = app_timer_register(400, vol_drag_ready_cb, NULL);

  } else if (event->type == TouchEvent_PositionUpdate) {
    g_state.is_touching = true;
    s_touch_current_x = event->x;
    s_touch_current_y = event->y;

    int16_t dx = abs(s_touch_current_x - s_touch_start_x);
    int16_t dy = abs(s_touch_current_y - s_touch_start_y);

    if (s_volume_mode_ready && dy > 15 && dy > dx * 2) {
      if (!s_volume_mode_active) {
        s_volume_mode_active = true;
        if (s_touch_hold_timer) {
          app_timer_cancel(s_touch_hold_timer);
          s_touch_hold_timer = NULL;
        }
        s_touch_held = false;
        vibes_double_pulse();
      }

      int16_t step_dy = s_touch_current_y - s_last_vol_y;
      if (step_dy <= -10 || step_dy >= 10) {
        if (!g_state.is_fixed) {
          if (step_dy <= -10) {
            if (g_state.volume != -1) {
              g_state.volume += VOLUME_STEP;
              if (g_state.volume > g_state.volume_max) g_state.volume = g_state.volume_max;
            }
            comm_send_command("vol_up");
            input_lock_volume_updates();
          } else {
            if (g_state.volume != -1) {
              g_state.volume -= VOLUME_STEP;
              if (g_state.volume < 0) g_state.volume = 0;
            }
            comm_send_command("vol_down");
            input_lock_volume_updates();
          }
          ui_flash_volume(3000);
        } else {
          ui_flash_volume(1000);
        }
        s_last_vol_y = s_touch_current_y;
      }
    } else if (dx > 15 || dy > 15) {
      if (s_touch_hold_timer) {
        app_timer_cancel(s_touch_hold_timer);
        s_touch_hold_timer = NULL;
      }
      if (s_vol_ready_timer) {
        app_timer_cancel(s_vol_ready_timer);
        s_vol_ready_timer = NULL;
      }
    }

  } else if (event->type == TouchEvent_Liftoff) {
    g_state.is_touching = false;

    if (s_touch_hold_timer) { app_timer_cancel(s_touch_hold_timer); s_touch_hold_timer = NULL; }
    if (s_vol_ready_timer) { app_timer_cancel(s_vol_ready_timer); s_vol_ready_timer = NULL; }

    if (s_volume_mode_active) {
      s_volume_mode_active = false;
      s_touch_start_x = -1;
      s_touch_start_y = -1;

      if (g_state.gesture_mode_active) {
        input_extend_gesture_mode();
        if (g_state.is_flashing_vol) {
          ui_flash_volume(VOLUME_MODE_TIMEOUT_MS);
        }
      }
      return;
    }

    if (s_touch_held) {
      s_touch_held = false;
      s_touch_start_x = -1;
      s_touch_start_y = -1;

      ui_stop_marquee();
      ui_show_temporary_message("Pausing All...", "");
      g_state.track_buf[0] = '\0';
      g_state.artist_buf[0] = '\0';
      comm_send_command("pause_all");

      if (g_state.gesture_mode_active) {
        input_extend_gesture_mode();
      }
      return;
    }

    if (s_touch_start_x != -1) {
      int16_t delta_x = s_touch_current_x - s_touch_start_x;
      int16_t delta_y = s_touch_current_y - s_touch_start_y;
      int16_t abs_dx = abs(delta_x);
      int16_t abs_dy = abs(delta_y);

      if (g_state.is_flashing_vol) {
        if (!g_state.is_fixed && abs_dy > 20 && abs_dy > abs_dx) {
          vibes_short_pulse();
          if (delta_y < 0) {
            if (g_state.volume != -1) {
              g_state.volume += VOLUME_STEP;
              if (g_state.volume > g_state.volume_max) g_state.volume = g_state.volume_max;
            }
            comm_send_command("vol_up");
            input_lock_volume_updates();
          } else {
            if (g_state.volume != -1) {
              g_state.volume -= VOLUME_STEP;
              if (g_state.volume < 0) g_state.volume = 0;
            }
            comm_send_command("vol_down");
            input_lock_volume_updates();
          }
          ui_flash_volume(3000);
        } else if (abs_dx < 10 && abs_dy < 10) {
          if (s_touch_current_y < NATIVE_Y(50, 60, bounds.size.h)) {
            if (g_state.enable_flick_vibes) vibes_double_pulse();
            input_exit_gesture_mode();
          } else {
            ui_cancel_vol_flash();
            ui_update();
          }
        } else {
          ui_flash_volume(VOLUME_MODE_TIMEOUT_MS);
        }
      } else if (abs_dx > 30 && abs_dx > abs_dy) {
        if (g_state.mode == MODE_TRACK) {
          vibes_short_pulse();
          comm_send_command(delta_x > 0 ? "previous" : "next");
          lock_buttons_temporarily(300);
        }
      } else if (abs_dy > 30 && abs_dy > abs_dx) {
        vibes_short_pulse();
        input_reset_zone_timer();
        ui_stop_marquee();
        comm_send_command(delta_y > 0 ? "prev_zone" : "next_zone");
        lock_buttons_temporarily(300);
      } else if (abs_dx < 10 && abs_dy < 10) {
        if (s_touch_current_y < NATIVE_Y(50, 60, bounds.size.h)) {
          if (g_state.enable_flick_vibes) {
            vibes_double_pulse();
          }
          input_exit_gesture_mode();
        } else {
          if (g_state.mode == MODE_TRACK) {
            input_trigger_optimistic_playpause();
          } else if (g_state.mode == MODE_ZONE) {
            input_reset_zone_timer();
          }
        }
      }
    }

    s_touch_start_x = -1;
    s_touch_start_y = -1;

    if (g_state.gesture_mode_active) {
      input_extend_gesture_mode();
      if (g_state.is_flashing_vol) {
        ui_flash_volume(VOLUME_MODE_TIMEOUT_MS);
      }
    }
  }
}
#endif

void accel_tap_handler(AccelAxisType axis, int32_t direction) {
  if (!g_state.app_in_focus) return;

  if (axis == ACCEL_AXIS_Z) {
    if (!g_state.gesture_mode_active) {
      input_enter_gesture_mode();
    } else if (g_state.mode == MODE_ERROR) {
      input_trigger_check();
    } else {
      if (g_state.enable_flick_vibes) {
        vibes_double_pulse();
      }
      input_exit_gesture_mode();
    }
  }
}

void input_init(Window *window) {
  (void)window;
}

void input_deinit(void) {
  set_touch_subscription(false);

  if (s_playpause_delay_timer) { app_timer_cancel(s_playpause_delay_timer); s_playpause_delay_timer = NULL; }
  if (s_btn_lock_timer) { app_timer_cancel(s_btn_lock_timer); s_btn_lock_timer = NULL; }
  if (s_gesture_mode_timer) { app_timer_cancel(s_gesture_mode_timer); s_gesture_mode_timer = NULL; }
  if (s_touch_hold_timer) { app_timer_cancel(s_touch_hold_timer); s_touch_hold_timer = NULL; }
  if (s_vol_ready_timer) { app_timer_cancel(s_vol_ready_timer); s_vol_ready_timer = NULL; }
  if (s_zone_revert_timer) { app_timer_cancel(s_zone_revert_timer); s_zone_revert_timer = NULL; }
  if (s_play_ignore_timer) { app_timer_cancel(s_play_ignore_timer); s_play_ignore_timer = NULL; }
  if (s_check_cooldown_timer) { app_timer_cancel(s_check_cooldown_timer); s_check_cooldown_timer = NULL; }
  #if ENABLE_VOLUME
  if (s_vol_ignore_timer) { app_timer_cancel(s_vol_ignore_timer); s_vol_ignore_timer = NULL; }
  #endif
}
