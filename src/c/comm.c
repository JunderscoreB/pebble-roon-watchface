/*
 * Pebble Roon Face - AppMessage & Networking
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 */

#include <pebble.h>
#include "app_state.h"

static AppTimer *s_watchdog_timer = NULL;

static int get_tuple_int(Tuple *t) {
  if (!t) return -1;
  switch (t->length) {
    case 1: return t->value->int8;
    case 2: return t->value->int16;
    case 4: return t->value->int32;
    default: return t->value->int32;
  }
}

void comm_send_command(const char *cmd) {
  if (!g_state.window_loaded) return;

  DictionaryIterator *iter;
  AppMessageResult result = app_message_outbox_begin(&iter);

  if (result == APP_MSG_OK) {
    dict_write_cstring(iter, KEY_COMMAND, cmd);
    result = app_message_outbox_send();
    if (result != APP_MSG_OK) {
      APP_LOG(APP_LOG_LEVEL_ERROR, "Outbox dispatch failed! Kernel Code: %d", (int)result);
    }
  }
}

static void watchdog_cb(void *data) {
  s_watchdog_timer = NULL;
  g_state.is_checking = false;
  g_state.error_kind = ERROR_KIND_BRIDGE;
  ui_update();
}

void comm_check_connection(void) {
  if (!connection_service_peek_pebble_app_connection()) {
    g_state.error_kind = ERROR_KIND_PHONE;
    g_state.is_checking = false;
    ui_update();
  } else {
    g_state.is_checking = true;
    ui_update();
    comm_send_command("retry_connection");
    if (s_watchdog_timer) app_timer_cancel(s_watchdog_timer);
    s_watchdog_timer = app_timer_register(6000, watchdog_cb, NULL);
  }
}

static void outbox_sent_handler(DictionaryIterator *iterator, void *context) {
  APP_LOG(APP_LOG_LEVEL_DEBUG, "AppMessage cleared link layer successfully.");
}

static void outbox_failed_handler(DictionaryIterator *iterator, AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Upstream AppMessage transmission dropped. Reason code: %d", (int)reason);
}

static void inbox_dropped_handler(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Inbox dropped: %d", (int)reason);
}

static void inbox_received_callback(DictionaryIterator *iterator, void *context) {
  if (!g_state.window_loaded) return;
  Tuple *t;
  bool needs_update = false;
  bool layout_dirty = false;
  bool subs_dirty = false;

  if ((t = dict_find(iterator, KEY_THEME))) {
    int requested_theme = get_tuple_int(t);
    if (g_state.theme != requested_theme) {
      g_state.theme = requested_theme;
      persist_write_int(PERSIST_KEY_THEME, g_state.theme);
      ui_apply_theme();
      needs_update = true;
    }
  }

  if ((t = dict_find(iterator, KEY_RESPECT_QUIET_TIME))) {
    bool new_qt = (get_tuple_int(t) == 1);
    if (g_state.respect_quiet_time != new_qt) {
      g_state.respect_quiet_time = new_qt;
      persist_write_bool(PERSIST_KEY_QUIET_TIME, g_state.respect_quiet_time);
      subs_dirty = true;
      needs_update = true;
    }
  }

  if ((t = dict_find(iterator, KEY_ENABLE_TOUCH))) {
    bool requested_touch = (get_tuple_int(t) == 1);
    if (g_state.enable_touch != requested_touch) {
      g_state.enable_touch = requested_touch;
      persist_write_bool(PERSIST_KEY_TOUCH, g_state.enable_touch);
      subs_dirty = true;
    }
  }

  if ((t = dict_find(iterator, KEY_ENABLE_FLICK_VIBES))) {
    bool new_vibes = (get_tuple_int(t) == 1);
    if (g_state.enable_flick_vibes != new_vibes) {
      g_state.enable_flick_vibes = new_vibes;
      persist_write_bool(PERSIST_KEY_FLICK_VIBES, g_state.enable_flick_vibes);
    }
  }

  if ((t = dict_find(iterator, KEY_FLICK_WAKE_MODE))) {
    int new_wake_mode = get_tuple_int(t);
    if (g_state.flick_wake_mode != new_wake_mode) {
      g_state.flick_wake_mode = new_wake_mode;
      persist_write_int(PERSIST_KEY_FLICK_WAKE_MODE, g_state.flick_wake_mode);
    }
  }

  if ((t = dict_find(iterator, KEY_FONT_SIZE))) {
    int requested_size = get_tuple_int(t);
    if (g_state.font_size != requested_size) {
      g_state.font_size = requested_size;
      persist_write_int(PERSIST_KEY_FONT, g_state.font_size);
      ui_stop_marquee();
      ui_apply_fonts();
      layout_dirty = true;
      needs_update = true;
    }
  }

  if ((t = dict_find(iterator, KEY_SCROLL_TEXT))) {
    int requested_scroll = get_tuple_int(t);
    if (g_state.scroll_mode != requested_scroll) {
      g_state.scroll_mode = requested_scroll;
      persist_write_int(PERSIST_KEY_SCROLL, g_state.scroll_mode);
      ui_stop_marquee();
      ui_apply_fonts();
      layout_dirty = true;
      needs_update = true;
    }
  }

  if ((t = dict_find(iterator, KEY_ERROR))) {
    if (get_tuple_int(t) == 1) {
      g_state.error_kind = ERROR_KIND_BRIDGE;
      if (g_state.mode != MODE_ERROR) {
        g_state.mode = MODE_ERROR;
        needs_update = true;
      } else if (g_state.is_checking) {
        g_state.is_checking = false;
        if (s_watchdog_timer) { app_timer_cancel(s_watchdog_timer); s_watchdog_timer = NULL; }
        if (g_state.gesture_mode_active) input_extend_gesture_mode();
        needs_update = true;
      }
      if (subs_dirty) app_update_subscriptions();
      if (needs_update) ui_update();
      return;
    } else {
      if (g_state.mode == MODE_ERROR) {
        g_state.mode = MODE_TRACK;
        g_state.error_kind = ERROR_KIND_NONE;
        g_state.is_checking = false;
        if (s_watchdog_timer) { app_timer_cancel(s_watchdog_timer); s_watchdog_timer = NULL; }
        if (g_state.gesture_mode_active) input_extend_gesture_mode();
        layout_dirty = true;
        needs_update = true;
      }
    }
  }

  if (g_state.mode == MODE_ERROR) {
    if (subs_dirty) app_update_subscriptions();
    if (needs_update) ui_update();
    return;
  }

  if ((t = dict_find(iterator, KEY_ZONE_NAME))) {
    snprintf(g_state.zone_buf, sizeof(g_state.zone_buf), "%s", t->value->cstring);
    needs_update = true;
  }

  if ((t = dict_find(iterator, KEY_TRACK))) {
    if (strcmp(g_state.track_buf, t->value->cstring) != 0) {
      snprintf(g_state.track_buf, sizeof(g_state.track_buf), "%s", t->value->cstring);
      layout_dirty = true;
      needs_update = true;
    }
  }

  if ((t = dict_find(iterator, KEY_ARTIST))) {
    if (strcmp(g_state.artist_buf, t->value->cstring) != 0) {
      snprintf(g_state.artist_buf, sizeof(g_state.artist_buf), "%s", t->value->cstring);
      layout_dirty = true;
      needs_update = true;
    }
  }

  if ((t = dict_find(iterator, KEY_IS_PLAYING))) {
    if (!g_state.ignore_play_updates) {
      bool is_playing = (get_tuple_int(t) == 1);
      if (g_state.is_playing != is_playing) {
        g_state.is_playing = is_playing;
        needs_update = true;

        if (g_state.is_playing && g_state.scroll_mode == 1 && g_state.gesture_mode_active) {
          ui_start_marquee();
        } else if (!g_state.is_playing) {
          ui_stop_marquee();
        }
      }
    }
  }

  if ((t = dict_find(iterator, KEY_VOLUME_MAX))) {
    g_state.volume_max = get_tuple_int(t);
  }

  #if ENABLE_VOLUME
  if ((t = dict_find(iterator, KEY_VOLUME_VAL))) {
    if (!g_state.ignore_vol_updates) {
      g_state.volume = get_tuple_int(t);
      if (g_state.is_flashing_vol) needs_update = true;
    }
  }
  #endif

  if ((t = dict_find(iterator, KEY_IS_FIXED))) {
    g_state.is_fixed = (get_tuple_int(t) == 1);
  }

  if (subs_dirty) {
    app_update_subscriptions();
  }

  if (layout_dirty) {
    ui_stop_marquee();
    ui_apply_layout();
    if (g_state.scroll_mode == 1 && g_state.gesture_mode_active) {
      ui_start_marquee();
    }
  }

  if (needs_update) {
    ui_update();
  }
}

void comm_init(void) {
  app_message_register_inbox_received(inbox_received_callback);
  app_message_register_inbox_dropped(inbox_dropped_handler);
  app_message_register_outbox_sent(outbox_sent_handler);
  app_message_register_outbox_failed(outbox_failed_handler);
  app_message_open(1024, 256);
}

void comm_deinit(void) {
  if (s_watchdog_timer) {
    app_timer_cancel(s_watchdog_timer);
    s_watchdog_timer = NULL;
  }
  app_message_deregister_callbacks();
}
