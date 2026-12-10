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

// Wrist-flick wake verification & exit re-arm tuning
#define FLICK_POSTURE_PEEK1_MS 220
#define FLICK_POSTURE_PEEK2_DELAY_MS 140
#define FLICK_DOUBLE_MIN_MS 180
#define FLICK_DOUBLE_WINDOW_MS 1500
#define WAKE_COOLDOWN_AUTO_MS 1000
#define WAKE_COOLDOWN_DELIBERATE_MS 30

static AppTimer *s_playpause_delay_timer = NULL;
static AppTimer *s_zone_revert_timer = NULL;
static AppTimer *s_btn_lock_timer = NULL;
static AppTimer *s_gesture_mode_timer = NULL;
static AppTimer *s_touch_hold_timer = NULL;
static AppTimer *s_vol_ready_timer = NULL;
static AppTimer *s_play_ignore_timer = NULL;
static AppTimer *s_check_cooldown_timer = NULL;
static AppTimer *s_wake_cooldown_timer = NULL;
static AppTimer *s_double_flick_timer = NULL;
static AppTimer *s_posture_peek1_timer = NULL;
static AppTimer *s_posture_peek2_timer = NULL;

static bool s_check_cooldown = false;
static bool s_touch_subscribed = false;
static bool s_wake_cooldown = false;
static bool s_pending_double_flick = false;
static uint64_t s_first_flick_ms = 0;
static AccelData s_posture_peek1;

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

static void cancel_pending_flick_checks(void) {
  s_pending_double_flick = false;
  if (s_double_flick_timer) { app_timer_cancel(s_double_flick_timer); s_double_flick_timer = NULL; }
  if (s_posture_peek1_timer) { app_timer_cancel(s_posture_peek1_timer); s_posture_peek1_timer = NULL; }
  if (s_posture_peek2_timer) { app_timer_cancel(s_posture_peek2_timer); s_posture_peek2_timer = NULL; }
}

static void wake_cooldown_cb(void *data) {
  s_wake_cooldown = false;
  s_wake_cooldown_timer = NULL;
}

static void start_wake_cooldown(uint32_t ms) {
  s_wake_cooldown = true;
  if (s_wake_cooldown_timer) app_timer_cancel(s_wake_cooldown_timer);
  s_wake_cooldown_timer = app_timer_register(ms, wake_cooldown_cb, NULL);
}

static uint64_t now_epoch_ms(void) {
  time_t sec = 0;
  uint16_t ms = 0;
  time_ms(&sec, &ms);
  return ((uint64_t)sec * 1000ULL) + (uint64_t)ms;
}

static void posture_peek2_cb(void *data) {
  s_posture_peek2_timer = NULL;
  if (!g_state.app_in_focus || g_state.gesture_mode_active || s_wake_cooldown) return;
  if (g_state.respect_quiet_time && quiet_time_is_active()) return;

  AccelData peek2;
  if (accel_service_peek(&peek2) != 0) {
    input_enter_gesture_mode();
    return;
  }

  // Face-up viewing cone (~57 deg from horizontal); rejects angled/vertical/face-down motion.
  bool face_up = (peek2.z <= -550);
  int16_t dx = abs(peek2.x - s_posture_peek1.x);
  int16_t dy = abs(peek2.y - s_posture_peek1.y);
  int16_t dz = abs(peek2.z - s_posture_peek1.z);
  // Rotation-invariant L2^2 magnitude (~0.75g..1.30g) to reject ongoing scrubbing/impacts.
  int32_t mag_sq = (int32_t)peek2.x * peek2.x + (int32_t)peek2.y * peek2.y + (int32_t)peek2.z * peek2.z;
  bool settled = (dx < 300 && dy < 350 && dz < 250 && mag_sq >= 562500 && mag_sq <= 1690000);

  APP_LOG(APP_LOG_LEVEL_DEBUG, "Flick peek2: p1=(%d,%d,%d) p2=(%d,%d,%d) face=%d settled=%d",
          s_posture_peek1.x, s_posture_peek1.y, s_posture_peek1.z,
          peek2.x, peek2.y, peek2.z, face_up, settled);

  if (face_up && settled) {
    input_enter_gesture_mode();
  }
}

static void posture_peek1_cb(void *data) {
  s_posture_peek1_timer = NULL;
  if (!g_state.app_in_focus || g_state.gesture_mode_active || s_wake_cooldown) return;
  if (g_state.respect_quiet_time && quiet_time_is_active()) return;

  if (accel_service_peek(&s_posture_peek1) != 0) {
    input_enter_gesture_mode();
    return;
  }

  // Bail early if watch is not yet tilted generally face-up (~70 deg cone) at +220ms.
  if (s_posture_peek1.z > -350) {
    APP_LOG(APP_LOG_LEVEL_DEBUG, "Flick peek1 angle reject: (%d,%d,%d)",
            s_posture_peek1.x, s_posture_peek1.y, s_posture_peek1.z);
    return;
  }

  if (s_posture_peek2_timer) app_timer_cancel(s_posture_peek2_timer);
  s_posture_peek2_timer = app_timer_register(FLICK_POSTURE_PEEK2_DELAY_MS, posture_peek2_cb, NULL);
}

static void schedule_posture_wake_check(void) {
  if (s_posture_peek1_timer) app_timer_cancel(s_posture_peek1_timer);
  if (s_posture_peek2_timer) { app_timer_cancel(s_posture_peek2_timer); s_posture_peek2_timer = NULL; }
  s_posture_peek1_timer = app_timer_register(FLICK_POSTURE_PEEK1_MS, posture_peek1_cb, NULL);
}

static void double_flick_timeout_cb(void *data) {
  s_double_flick_timer = NULL;
  s_pending_double_flick = false;
}

static void exit_gesture_mode_internal(uint32_t cooldown_ms) {
  cancel_pending_flick_checks();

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

  if (cooldown_ms > 0) {
    start_wake_cooldown(cooldown_ms);
  }
}

void input_enter_gesture_mode(void) {
  cancel_pending_flick_checks();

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
  exit_gesture_mode_internal(WAKE_COOLDOWN_AUTO_MS);
}

void input_exit_gesture_mode_deliberate(void) {
  exit_gesture_mode_internal(WAKE_COOLDOWN_DELIBERATE_MS);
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
        input_exit_gesture_mode_deliberate();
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
            input_exit_gesture_mode_deliberate();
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
          input_exit_gesture_mode_deliberate();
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

  APP_LOG(APP_LOG_LEVEL_DEBUG, "Tap: axis=%d dir=%ld mode=%d active=%d",
          (int)axis, (long)direction, g_state.flick_wake_mode, g_state.gesture_mode_active);

  if (!g_state.gesture_mode_active) {
    if (s_wake_cooldown) return;

    if (g_state.flick_wake_mode == 1) {
      uint64_t now = now_epoch_ms();
      if (s_pending_double_flick) {
        if ((now - s_first_flick_ms) >= FLICK_DOUBLE_MIN_MS) {
          s_pending_double_flick = false;
          if (s_double_flick_timer) {
            app_timer_cancel(s_double_flick_timer);
            s_double_flick_timer = NULL;
          }
          input_enter_gesture_mode();
        }
      } else {
        s_pending_double_flick = true;
        s_first_flick_ms = now;
        if (s_double_flick_timer) app_timer_cancel(s_double_flick_timer);
        s_double_flick_timer = app_timer_register(FLICK_DOUBLE_WINDOW_MS, double_flick_timeout_cb, NULL);
      }
    } else {
      schedule_posture_wake_check();
    }
  } else if (g_state.mode == MODE_ERROR) {
    input_trigger_check();
  } else if (!g_state.is_touching) {
    if (g_state.enable_flick_vibes) {
      vibes_double_pulse();
    }
    input_exit_gesture_mode();
  }
}

void input_init(Window *window) {
  (void)window;
}

void input_deinit(void) {
  set_touch_subscription(false);
  cancel_pending_flick_checks();
  if (s_wake_cooldown_timer) { app_timer_cancel(s_wake_cooldown_timer); s_wake_cooldown_timer = NULL; }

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
