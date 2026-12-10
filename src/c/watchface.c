/*
 * Pebble Roon Face - Watchface Clock & Date Module
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 */

#include <pebble.h>
#include "watchface.h"

static TextLayer *s_time_layer = NULL;
static TextLayer *s_date_layer = NULL;
static char s_time_buf[48] = "";
static char s_date_buf[64] = "";
static bool s_light_mode = false;
static GFont s_time_font = NULL;

// Inline Icon State
static Layer *s_icon_layer = NULL;
static GPath *s_play_path = NULL;
static bool s_has_music = false;
static bool s_is_playing = false;
static char s_hour_buf[8] = "";
static char s_min_buf[16] = "";

static int s_last_yday = -1;
static int s_last_content_size = -1;

// Optically centered play triangle around origin (0, 0) (fills [x-6..x+6])
static const GPoint s_wf_play_points[] = {{-7, -9}, {-7, 9}, {7, 0}};
static const GPathInfo s_wf_play_info = { .num_points = 3, .points = (GPoint *)s_wf_play_points };

// Comfortaa-Bold 42px bitmap digits always span [origin.y + 9 .. origin.y + 41] (center at +25)
#define CLOCK_FONT_INK_CENTER_Y_OFFSET 25

#define RECT_SCALE_Y_LOCAL(val, h) (((val) * (h)) / 168)
#define RECT_SCALE_H_LOCAL(val, h) (((val) * (h)) / 168)
#define ROUND_SCALE_Y_LOCAL(val, h) (((val) * (h)) / 180)
#define ROUND_SCALE_H_LOCAL(val, h) (((val) * (h)) / 180)
#define NATIVE_Y_LOCAL(rect_y, round_y, h) PBL_IF_ROUND_ELSE(ROUND_SCALE_Y_LOCAL(round_y, h), RECT_SCALE_Y_LOCAL(rect_y, h))
#define NATIVE_H_LOCAL(rect_h, round_h, h) PBL_IF_ROUND_ELSE(ROUND_SCALE_H_LOCAL(round_h, h), RECT_SCALE_H_LOCAL(rect_h, h))

static void icon_layer_update_proc(Layer *layer, GContext *ctx) {
  if (!s_time_font || !s_time_layer || layer_get_hidden(text_layer_get_layer(s_time_layer))) return;
  if (s_hour_buf[0] == '\0' || s_min_buf[0] == '\0') return;

  GRect bounds = layer_get_bounds(layer);
  GRect time_frame = layer_get_frame(text_layer_get_layer(s_time_layer));

  GSize hr_sz = graphics_text_layout_get_content_size(
      s_hour_buf, s_time_font, GRect(0, 0, bounds.size.w, 60), GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
  GSize min_sz = graphics_text_layout_get_content_size(
      s_min_buf, s_time_font, GRect(0, 0, bounds.size.w, 60), GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);

  int16_t min_gap = s_has_music ? 14 : 10;
  int16_t gap = s_has_music
      ? ((bounds.size.w <= 144) ? 18 : 24)
      : ((bounds.size.w <= 144) ? 12 : 16);
  if (hr_sz.w + min_sz.w + gap > bounds.size.w - 4) {
    gap = bounds.size.w - 4 - hr_sz.w - min_sz.w;
    if (gap < min_gap) gap = min_gap;
  }

  int16_t total_w = hr_sz.w + gap + min_sz.w;
  int16_t start_x = (bounds.size.w - total_w) / 2;
  int16_t min_x = start_x + hr_sz.w + gap;
  size_t hr_len = strlen(s_hour_buf);
  int16_t hr_trim = (hr_len > 0 && s_hour_buf[hr_len - 1] == '1') ? 2 : 1;
  int16_t icon_x = start_x + hr_sz.w - hr_trim + (gap / 2);
  int16_t icon_y = time_frame.origin.y + CLOCK_FONT_INK_CENTER_Y_OFFSET;

  GColor color = s_light_mode ? GColorBlack : GColorWhite;
  graphics_context_set_text_color(ctx, color);
  graphics_context_set_fill_color(ctx, color);

  graphics_draw_text(ctx, s_hour_buf, s_time_font,
                     GRect(start_x, time_frame.origin.y, hr_sz.w + 4, time_frame.size.h),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
  graphics_draw_text(ctx, s_min_buf, s_time_font,
                     GRect(min_x, time_frame.origin.y, min_sz.w + 4, time_frame.size.h),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);

  if (!s_has_music) {
    // Geometric Comfortaa-style colon optically centered on digit ink center
    graphics_fill_circle(ctx, GPoint(icon_x, icon_y - 7), 3);
    graphics_fill_circle(ctx, GPoint(icon_x, icon_y + 7), 3);
  } else if (s_is_playing) {
    // Pause bars (18px tall, 4px wide, 4px center gap -> 12px wide centered on icon_x)
    graphics_fill_rect(ctx, GRect(icon_x - 6, icon_y - 9, 4, 18), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(icon_x + 2, icon_y - 9, 4, 18), 0, GCornerNone);
  } else {
    // Play triangle centered on (icon_x, icon_y)
    if (s_play_path) {
      gpath_move_to(s_play_path, GPoint(icon_x, icon_y));
      gpath_draw_filled(ctx, s_play_path);
    }
  }
}

static void prv_update_date_font_and_size(int *out_date_h) {
  PreferredContentSize size = preferred_content_size();
  const char *font_key = FONT_KEY_GOTHIC_24_BOLD;
  int date_h = 28;

  switch (size) {
    case PreferredContentSizeSmall:
      font_key = FONT_KEY_GOTHIC_18_BOLD;
      date_h = 24;
      break;
    case PreferredContentSizeMedium:
      font_key = FONT_KEY_GOTHIC_24_BOLD;
      date_h = 28;
      break;
    case PreferredContentSizeLarge:
    case PreferredContentSizeExtraLarge:
      font_key = FONT_KEY_GOTHIC_28_BOLD;
      date_h = 34;
      break;
    default:
      font_key = FONT_KEY_GOTHIC_24_BOLD;
      date_h = 28;
      break;
  }

  if (s_date_layer) {
    text_layer_set_font(s_date_layer, fonts_get_system_font(font_key));
  }
  if (out_date_h) {
    *out_date_h = date_h;
  }
}

void watchface_init(Layer *root_layer, bool is_light_mode, GFont time_font) {
  s_light_mode = is_light_mode;
  s_time_font = time_font;
  s_has_music = false;
  s_is_playing = false;
  s_last_yday = -1;
  s_last_content_size = -1;
  GRect bounds = layer_get_bounds(root_layer);

  // Primary Clock Layer
  s_time_layer = text_layer_create(GRect(0, NATIVE_Y_LOCAL(24, 30, bounds.size.h), bounds.size.w, NATIVE_H_LOCAL(42, 42, bounds.size.h)));
  text_layer_set_background_color(s_time_layer, GColorClear);
  text_layer_set_text_color(s_time_layer, s_light_mode ? GColorBlack : GColorWhite);
  text_layer_set_font(s_time_layer, time_font);
  text_layer_set_text_alignment(s_time_layer, GTextAlignmentCenter);
  layer_add_child(root_layer, text_layer_get_layer(s_time_layer));

  // Icon Overlay Layer
  s_icon_layer = layer_create(bounds);
  layer_set_update_proc(s_icon_layer, icon_layer_update_proc);
  layer_add_child(root_layer, s_icon_layer);
  s_play_path = gpath_create(&s_wf_play_info);

  // Secondary Date Layer
  s_date_layer = text_layer_create(GRect(0, NATIVE_Y_LOCAL(58, 64, bounds.size.h), bounds.size.w, NATIVE_H_LOCAL(44, 44, bounds.size.h)));
  text_layer_set_background_color(s_date_layer, GColorClear);
  text_layer_set_text_color(s_date_layer, s_light_mode ? GColorBlack : GColorWhite);
  prv_update_date_font_and_size(NULL);
  text_layer_set_text_alignment(s_date_layer, GTextAlignmentCenter);
  text_layer_set_overflow_mode(s_date_layer, GTextOverflowModeWordWrap);
  layer_set_hidden(text_layer_get_layer(s_date_layer), true);
  layer_add_child(root_layer, text_layer_get_layer(s_date_layer));
}

void watchface_deinit(void) {
  if (s_time_layer) { text_layer_destroy(s_time_layer); s_time_layer = NULL; }
  if (s_date_layer) { text_layer_destroy(s_date_layer); s_date_layer = NULL; }
  if (s_icon_layer) { layer_destroy(s_icon_layer); s_icon_layer = NULL; }
  if (s_play_path) { gpath_destroy(s_play_path); s_play_path = NULL; }
  s_last_yday = -1;
  s_last_content_size = -1;
}

void watchface_set_playback_state(bool has_music, bool is_playing) {
  if (s_has_music != has_music || s_is_playing != is_playing) {
    s_has_music = has_music;
    s_is_playing = is_playing;

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    watchface_tick_handler(t);
  }
}

void watchface_tick_handler(struct tm *tick_time) {
  if (!tick_time) {
    time_t now = time(NULL);
    tick_time = localtime(&now);
  }

  if (clock_is_24h_style()) {
    strftime(s_hour_buf, sizeof(s_hour_buf), "%H", tick_time);
    strftime(s_min_buf, sizeof(s_min_buf), "%M", tick_time);
  } else {
    strftime(s_hour_buf, sizeof(s_hour_buf), "%I", tick_time);
    if (s_hour_buf[0] == '0') {
      s_hour_buf[0] = s_hour_buf[1];
      s_hour_buf[1] = '\0';
    }
    snprintf(s_min_buf, sizeof(s_min_buf), "%02d %s", tick_time->tm_min, tick_time->tm_hour < 12 ? "am" : "pm");
  }

  if (s_time_font && s_time_layer) {
    // Rendered with exact gap & optical center alignment inside icon_layer_update_proc
    s_time_buf[0] = '\0';
  } else {
    snprintf(s_time_buf, sizeof(s_time_buf), "%s:%s", s_hour_buf, s_min_buf);
  }

  if (s_time_layer) text_layer_set_text(s_time_layer, s_time_buf);
  if (s_icon_layer) layer_mark_dirty(s_icon_layer);

  if (s_last_yday != tick_time->tm_yday) {
    s_last_yday = tick_time->tm_yday;
    strftime(s_date_buf, sizeof(s_date_buf), "%a, %b %e", tick_time);
    if (s_date_layer) text_layer_set_text(s_date_layer, s_date_buf);
  }

  if (s_date_layer && !layer_get_hidden(text_layer_get_layer(s_date_layer))) {
    int current_size = (int)preferred_content_size();
    if (s_last_content_size != -1 && current_size != s_last_content_size) {
      watchface_show_centered();
    }
  }
}

void watchface_set_theme(bool is_light_mode) {
  s_light_mode = is_light_mode;
  GColor text_color = s_light_mode ? GColorBlack : GColorWhite;
  if (s_time_layer) text_layer_set_text_color(s_time_layer, text_color);
  if (s_date_layer) text_layer_set_text_color(s_date_layer, text_color);
  if (s_icon_layer) layer_mark_dirty(s_icon_layer);
}

void watchface_show(int16_t vertical_offset) {
  if (s_time_layer) {
    Layer *root_layer = window_get_root_layer(layer_get_window(text_layer_get_layer(s_time_layer)));
    GRect bounds = layer_get_bounds(root_layer);

    int time_h = NATIVE_H_LOCAL(42, 42, bounds.size.h);
    int default_y = NATIVE_Y_LOCAL(24, 30, bounds.size.h);
    int final_y = (vertical_offset >= 0) ? vertical_offset : default_y;

    layer_set_frame(text_layer_get_layer(s_time_layer), GRect(0, final_y, bounds.size.w, time_h));
    layer_set_hidden(text_layer_get_layer(s_time_layer), false);

    if (s_icon_layer) layer_mark_dirty(s_icon_layer);
    if (s_date_layer) layer_set_hidden(text_layer_get_layer(s_date_layer), true);
  }
}

void watchface_show_centered(void) {
  if (s_time_layer && s_date_layer) {
    int date_h = 28;
    prv_update_date_font_and_size(&date_h);
    s_last_content_size = (int)preferred_content_size();

    if (s_date_buf[0] == '\0') {
      time_t now = time(NULL);
      struct tm *t = localtime(&now);
      strftime(s_date_buf, sizeof(s_date_buf), "%a, %b %e", t);
      text_layer_set_text(s_date_layer, s_date_buf);
    }

    Layer *root_layer = window_get_root_layer(layer_get_window(text_layer_get_layer(s_time_layer)));
    GRect bounds = layer_get_bounds(root_layer);

    int time_h = NATIVE_H_LOCAL(42, 42, bounds.size.h);
    int total_h = time_h + date_h;
    int offset_y = (bounds.size.h - total_h) / 2;

    layer_set_frame(text_layer_get_layer(s_time_layer), GRect(0, offset_y - 6, bounds.size.w, time_h));
    layer_set_frame(text_layer_get_layer(s_date_layer), GRect(0, offset_y + time_h - 10, bounds.size.w, date_h));

    layer_set_hidden(text_layer_get_layer(s_time_layer), false);
    layer_set_hidden(text_layer_get_layer(s_date_layer), false);
    if (s_icon_layer) layer_mark_dirty(s_icon_layer);
  }
}

void watchface_hide(void) {
  if (s_time_layer) layer_set_hidden(text_layer_get_layer(s_time_layer), true);
  if (s_date_layer) layer_set_hidden(text_layer_get_layer(s_date_layer), true);
  if (s_icon_layer) layer_mark_dirty(s_icon_layer);
}

void watchface_set_date_visibility(bool visible) {
  if (s_date_layer) {
    if (visible) {
      prv_update_date_font_and_size(NULL);
    }
    layer_set_hidden(text_layer_get_layer(s_date_layer), !visible);
  }
}
