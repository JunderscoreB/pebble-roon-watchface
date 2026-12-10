/*
 * Pebble Roon Face - UI Engine & Layers
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 */

#include <pebble.h>
#include "app_state.h"
#include "watchface.h"

#define RECT_SCALE_Y(val, h) (((val) * (h)) / 168)
#define RECT_SCALE_H(val, h) (((val) * (h)) / 168)
#define ROUND_SCALE_Y(val, h) (((val) * (h)) / 180)
#define ROUND_SCALE_H(val, h) (((val) * (h)) / 180)
#define NATIVE_Y(rect_y, round_y, h) PBL_IF_ROUND_ELSE(ROUND_SCALE_Y(round_y, h), RECT_SCALE_Y(rect_y, h))
#define NATIVE_H(rect_h, round_h, h) PBL_IF_ROUND_ELSE(ROUND_SCALE_H(round_h, h), RECT_SCALE_H(rect_h, h))

static BitmapLayer *s_logo_layer = NULL;
static GBitmap *s_logo_bitmap = NULL;
static TextLayer *s_track_layer = NULL;
static TextLayer *s_artist_layer = NULL;
static Layer *s_zone_layer = NULL;
static Layer *s_glow_layer = NULL;

static GFont s_time_font = NULL;
static GFont s_zone_font = NULL;

static Animation *s_marquee_spawn_anim = NULL;
static AppTimer *s_glow_pulse_timer = NULL;
static uint8_t s_glow_step = 0;

static const GColor GLOW_PALETTE[][2] = {
  { GColorCobaltBlue,     GColorMidnightGreen },
  { GColorVividCerulean,  GColorCobaltBlue },
  { GColorPictonBlue,     GColorVividCerulean },
  { GColorCyan,           GColorPictonBlue },
  { GColorElectricBlue,   GColorCyan },
  { GColorWhite,          GColorElectricBlue },
  { GColorElectricBlue,   GColorCyan },
  { GColorCyan,           GColorPictonBlue },
  { GColorPictonBlue,     GColorVividCerulean },
  { GColorVividCerulean,  GColorCobaltBlue },
};
#define GLOW_PALETTE_STEPS (sizeof(GLOW_PALETTE) / sizeof(GLOW_PALETTE[0]))

#if ENABLE_VOLUME
static TextLayer *s_vol_layer = NULL;
static AppTimer *s_vol_flash_timer = NULL;
#endif

static void safe_set_text(TextLayer *layer, const char *text) {
  if (g_state.window_loaded && layer && text) text_layer_set_text(layer, text);
}

static GFont get_track_font(void) {
  if (g_state.font_size == 2) return fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  if (g_state.font_size == 1) return fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  return fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
}

static GFont get_artist_font(void) {
  if (g_state.font_size == 2) return fonts_get_system_font(FONT_KEY_GOTHIC_28);
  if (g_state.font_size == 1) return fonts_get_system_font(FONT_KEY_GOTHIC_24);
  return fonts_get_system_font(FONT_KEY_GOTHIC_18);
}

// --- GLOW BORDER ---
static void glow_layer_update_proc(Layer *layer, GContext *ctx) {
  if (!g_state.gesture_mode_active && !g_state.is_touching) return;

  GRect bounds = layer_get_bounds(layer);
  GColor fallback_color = (g_state.theme == 1) ? GColorBlack : GColorWhite;
  (void)fallback_color;

  GColor outer_color = COLOR_FALLBACK(GLOW_PALETTE[s_glow_step][0], fallback_color);
  GColor inner_color = COLOR_FALLBACK(GLOW_PALETTE[s_glow_step][1], fallback_color);

  graphics_context_set_stroke_width(ctx, 1);

  #if PBL_ROUND
  GPoint center = grect_center_point(&bounds);
  uint16_t radius = (bounds.size.w / 2) - 3;
  graphics_context_set_stroke_color(ctx, outer_color);
  graphics_draw_circle(ctx, center, radius);
  graphics_context_set_stroke_color(ctx, inner_color);
  graphics_draw_circle(ctx, center, radius - 1);
  #else
  GRect glow_bounds = grect_inset(bounds, GEdgeInsets(2));
  graphics_context_set_stroke_color(ctx, outer_color);
  graphics_draw_round_rect(ctx, glow_bounds, 4);

  GRect inner_bounds = grect_inset(glow_bounds, GEdgeInsets(1));
  graphics_context_set_stroke_color(ctx, inner_color);
  graphics_draw_round_rect(ctx, inner_bounds, 3);
  #endif
}

static void glow_pulse_timer_cb(void *data) {
  if (!g_state.gesture_mode_active) {
    s_glow_pulse_timer = NULL;
    return;
  }
  s_glow_step = (s_glow_step + 1) % GLOW_PALETTE_STEPS;
  if (s_glow_layer) layer_mark_dirty(s_glow_layer);
  s_glow_pulse_timer = app_timer_register(GLOW_FRAME_INTERVAL_MS, glow_pulse_timer_cb, NULL);
}

void ui_set_glow_active(bool active) {
  if (!s_glow_layer) return;

  if (active) {
    layer_set_hidden(s_glow_layer, false);
    layer_mark_dirty(s_glow_layer);
    if (!s_glow_pulse_timer) {
      s_glow_pulse_timer = app_timer_register(GLOW_FRAME_INTERVAL_MS, glow_pulse_timer_cb, NULL);
    }
  } else {
    layer_set_hidden(s_glow_layer, true);
    if (s_glow_pulse_timer) {
      app_timer_cancel(s_glow_pulse_timer);
      s_glow_pulse_timer = NULL;
    }
  }
}

// --- LAYOUT, THEME & FONTS ---
void ui_apply_layout(void) {
  if (!g_state.window_loaded || s_marquee_spawn_anim) return;

  Layer *root = window_get_root_layer(g_state.window);
  GRect bounds = layer_get_bounds(root);

  int16_t max_width = PBL_IF_ROUND_ELSE(bounds.size.w - 24, bounds.size.w);
  int16_t offset_x = (bounds.size.w - max_width) / 2;

  layer_set_frame(bitmap_layer_get_layer(s_logo_layer), GRect(0, NATIVE_Y(4, 10, bounds.size.h), bounds.size.w, NATIVE_H(20, 20, bounds.size.h)));
  layer_set_frame(s_zone_layer, GRect(0, bounds.size.h - NATIVE_H(26, 32, bounds.size.h), bounds.size.w, NATIVE_H(26, 26, bounds.size.h)));

  int16_t clock_bottom = NATIVE_Y(24, 30, bounds.size.h) + NATIVE_H(42, 42, bounds.size.h);
  int16_t start_y = clock_bottom + 4;
  int16_t zone_top = bounds.size.h - NATIVE_H(26, 32, bounds.size.h) - 2;
  int16_t zone_budget_h = zone_top - start_y;
  if (zone_budget_h < 0) zone_budget_h = 0;

  GTextOverflowMode overflow_mode = (g_state.scroll_mode == 2)
      ? GTextOverflowModeWordWrap
      : GTextOverflowModeTrailingEllipsis;

  int line_h = (g_state.font_size == 2) ? 28 : (g_state.font_size == 1) ? 24 : 18;
  int16_t base_track_h = line_h + 8;
  int16_t base_artist_h = line_h + 6;
  int16_t pair_h = base_track_h + base_artist_h;

  // Keep track/artist anchored inside the zone-safe window so entering Gesture Mode
  // never shifts text vertically unless wrapped long text actually needs extra room.
  int16_t fixed_track_y = start_y;
  if (zone_budget_h > pair_h) {
    fixed_track_y = start_y + (zone_budget_h - pair_h) / 3;
  }

  int16_t track_y = fixed_track_y;
  int16_t track_h = base_track_h;
  int16_t artist_y = track_y + track_h;
  int16_t artist_h = base_artist_h;

  if (g_state.scroll_mode == 2) {
    int max_track_h = (line_h * 2) + 8;
    int16_t bottom_limit = g_state.gesture_mode_active ? zone_top : (bounds.size.h - 4);
    int16_t full_budget_h = bottom_limit - start_y;
    if (full_budget_h < 0) full_budget_h = 0;

    int16_t needed_track_h = base_track_h;
    int16_t needed_artist_h = base_artist_h;

    const char *track_text = text_layer_get_text(s_track_layer);
    if (track_text && strlen(track_text) > 0) {
      GSize t_size = graphics_text_layout_get_content_size(
          track_text, get_track_font(), GRect(0, 0, max_width, max_track_h), overflow_mode, GTextAlignmentCenter);
      if (t_size.h + 8 > needed_track_h) needed_track_h = t_size.h + 8;
      if (needed_track_h > max_track_h) needed_track_h = max_track_h;
    }

    const char *artist_text = text_layer_get_text(s_artist_layer);
    if (artist_text && strlen(artist_text) > 0) {
      GSize a_size = graphics_text_layout_get_content_size(
          artist_text, get_artist_font(), GRect(0, 0, max_width, full_budget_h), overflow_mode, GTextAlignmentCenter);
      if (a_size.h + 6 > needed_artist_h) needed_artist_h = a_size.h + 6;
    }

    if (fixed_track_y + needed_track_h + needed_artist_h <= bottom_limit) {
      track_y = fixed_track_y;
      track_h = needed_track_h;
      artist_y = track_y + track_h;
      artist_h = bottom_limit - artist_y;
    } else {
      track_y = start_y;
      track_h = needed_track_h;
      if (track_h > full_budget_h) track_h = full_budget_h;
      artist_y = track_y + track_h;
      artist_h = full_budget_h - track_h;
      if (artist_h < 0) artist_h = 0;
    }
  }

  layer_set_frame(text_layer_get_layer(s_track_layer), GRect(offset_x, track_y, max_width, track_h));
  layer_set_frame(text_layer_get_layer(s_artist_layer), GRect(offset_x, artist_y, max_width, artist_h));

  text_layer_set_overflow_mode(s_track_layer, overflow_mode);
  text_layer_set_overflow_mode(s_artist_layer, overflow_mode);
}

void ui_apply_theme(void) {
  if (!g_state.window_loaded) return;

  GColor bg_color = (g_state.theme == 1) ? GColorWhite : GColorBlack;
  GColor fg_color = (g_state.theme == 1) ? GColorBlack : GColorWhite;

  window_set_background_color(g_state.window, bg_color);
  text_layer_set_text_color(s_track_layer, fg_color);
  text_layer_set_text_color(s_artist_layer, fg_color);

  watchface_set_theme(g_state.theme == 1);

  if (s_logo_bitmap) {
    gbitmap_destroy(s_logo_bitmap);
    s_logo_bitmap = NULL;
  }
  s_logo_bitmap = gbitmap_create_with_resource(
      (g_state.theme == 1) ? RESOURCE_ID_ROON_LOGO_TINY_LIGHT : RESOURCE_ID_ROON_LOGO_TINY_DARK);
  if (s_logo_layer && s_logo_bitmap) {
    bitmap_layer_set_bitmap(s_logo_layer, s_logo_bitmap);
    bitmap_layer_set_compositing_mode(s_logo_layer, GCompOpSet);
  }

  #if ENABLE_VOLUME
  if (s_vol_layer) {
    text_layer_set_background_color(s_vol_layer, bg_color);
    text_layer_set_text_color(s_vol_layer, fg_color);
  }
  #endif

  if (s_zone_layer) layer_mark_dirty(s_zone_layer);
  if (s_glow_layer) layer_mark_dirty(s_glow_layer);
}

void ui_apply_fonts(void) {
  if (!s_track_layer || !s_artist_layer) return;

  text_layer_set_font(s_track_layer, get_track_font());
  text_layer_set_font(s_artist_layer, get_artist_font());

  if (g_state.font_size == 2) {
    s_zone_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  } else if (g_state.font_size == 1) {
    s_zone_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  } else {
    s_zone_font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  }

  GTextOverflowMode overflow_mode = (g_state.scroll_mode == 2)
      ? GTextOverflowModeWordWrap
      : GTextOverflowModeTrailingEllipsis;
  text_layer_set_overflow_mode(s_track_layer, overflow_mode);
  text_layer_set_overflow_mode(s_artist_layer, overflow_mode);

  if (s_zone_layer) layer_mark_dirty(s_zone_layer);
}

// --- MARQUEE (Watchapp-style 1s pause, active only in Gesture Mode) ---
bool ui_is_marquee_running(void) {
  return s_marquee_spawn_anim != NULL;
}

void ui_stop_marquee(void) {
  if (s_marquee_spawn_anim) {
    animation_unschedule(s_marquee_spawn_anim);
    s_marquee_spawn_anim = NULL;
  }

  if (s_track_layer && g_state.window_loaded) {
    ui_apply_layout();
    text_layer_set_text_alignment(s_track_layer, GTextAlignmentCenter);
    text_layer_set_text_alignment(s_artist_layer, GTextAlignmentCenter);
  }
}

void ui_start_marquee(void) {
  if (s_marquee_spawn_anim) return;
  ui_stop_marquee();

  if (!g_state.window_loaded || !s_track_layer || !s_artist_layer) return;
  if (!g_state.gesture_mode_active) return;
  if (!g_state.app_in_focus) return;

  bool is_no_core = (strcmp(g_state.track_buf, "No Core") == 0);
  if (!is_no_core && g_state.scroll_mode != 1) return;

  const char *track_text = text_layer_get_text(s_track_layer);
  const char *artist_text = text_layer_get_text(s_artist_layer);
  if (!track_text || strlen(track_text) == 0) return;

  GFont font_track = is_no_core ? get_artist_font() : get_track_font();
  GFont font_artist = get_artist_font();

  Layer *root = window_get_root_layer(g_state.window);
  GRect bounds = layer_get_bounds(root);
  int16_t max_width = PBL_IF_ROUND_ELSE(bounds.size.w - 24, bounds.size.w);
  int16_t offset_x = (bounds.size.w - max_width) / 2;

  GSize track_size = graphics_text_layout_get_content_size(
      track_text, font_track, GRect(0, 0, 2000, 60), GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
  GSize artist_size = graphics_text_layout_get_content_size(
      artist_text, font_artist, GRect(0, 0, 2000, 60), GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);

  bool scroll_track = (track_size.w > max_width);
  bool scroll_artist = (artist_size.w > max_width) || is_no_core;

  if (!scroll_track && !scroll_artist) return;

  int max_w = track_size.w > artist_size.w ? track_size.w : artist_size.w;
  int layer_width = max_w + 20;
  if (layer_width < bounds.size.w) layer_width = bounds.size.w;

  GRect t_frame = layer_get_frame(text_layer_get_layer(s_track_layer));
  GRect a_frame = layer_get_frame(text_layer_get_layer(s_artist_layer));

  GRect start_track = GRect(offset_x, t_frame.origin.y, layer_width, t_frame.size.h);
  GRect end_track = GRect(-max_w - 20, t_frame.origin.y, layer_width, t_frame.size.h);

  GRect start_artist = GRect(offset_x, a_frame.origin.y, layer_width, a_frame.size.h);
  GRect end_artist = GRect(-max_w - 20, a_frame.origin.y, layer_width, a_frame.size.h);

  int duration = (max_w + 20) * (is_no_core ? 25 : 20);

  Animation *seq_t = NULL;
  Animation *seq_a = NULL;

  if (scroll_track && !is_no_core) {
    text_layer_set_text_alignment(s_track_layer, GTextAlignmentLeft);
    layer_set_frame(text_layer_get_layer(s_track_layer), start_track);

    PropertyAnimation *delay_prop_t = property_animation_create_layer_frame(text_layer_get_layer(s_track_layer), &start_track, &start_track);
    Animation *delay_anim_t = property_animation_get_animation(delay_prop_t);
    animation_set_duration(delay_anim_t, 1000);

    PropertyAnimation *scroll_prop_t = property_animation_create_layer_frame(text_layer_get_layer(s_track_layer), &start_track, &end_track);
    Animation *scroll_anim_t = property_animation_get_animation(scroll_prop_t);
    animation_set_curve(scroll_anim_t, AnimationCurveLinear);
    animation_set_duration(scroll_anim_t, duration);

    seq_t = animation_sequence_create(delay_anim_t, scroll_anim_t, NULL);
  }

  if (scroll_artist) {
    text_layer_set_text_alignment(s_artist_layer, GTextAlignmentLeft);
    layer_set_frame(text_layer_get_layer(s_artist_layer), start_artist);

    PropertyAnimation *delay_prop_a = property_animation_create_layer_frame(text_layer_get_layer(s_artist_layer), &start_artist, &start_artist);
    Animation *delay_anim_a = property_animation_get_animation(delay_prop_a);
    animation_set_duration(delay_anim_a, 1000);

    PropertyAnimation *scroll_prop_a = property_animation_create_layer_frame(text_layer_get_layer(s_artist_layer), &start_artist, &end_artist);
    Animation *scroll_anim_a = property_animation_get_animation(scroll_prop_a);
    animation_set_curve(scroll_anim_a, AnimationCurveLinear);
    animation_set_duration(scroll_anim_a, duration);

    seq_a = animation_sequence_create(delay_anim_a, scroll_anim_a, NULL);
  }

  if (seq_t && seq_a) {
    s_marquee_spawn_anim = animation_spawn_create(seq_t, seq_a, NULL);
  } else if (seq_t) {
    s_marquee_spawn_anim = seq_t;
  } else if (seq_a) {
    s_marquee_spawn_anim = seq_a;
  }

  if (s_marquee_spawn_anim) {
    animation_set_play_count(s_marquee_spawn_anim, ANIMATION_PLAY_COUNT_INFINITE);
    if (!animation_schedule(s_marquee_spawn_anim)) {
      animation_destroy(s_marquee_spawn_anim);
      s_marquee_spawn_anim = NULL;
    }
  }
}

void ui_show_temporary_message(const char *track, const char *artist) {
  if (s_track_layer && track) text_layer_set_text(s_track_layer, track);
  if (s_artist_layer && artist) text_layer_set_text(s_artist_layer, artist);
}

// --- MAIN UI UPDATE ---
void ui_update(void) {
  if (!g_state.window_loaded) return;

  Layer *root = window_get_root_layer(g_state.window);
  GRect bounds = layer_get_bounds(root);

  bool is_quiet = (g_state.respect_quiet_time && quiet_time_is_active());
  bool is_error_resting = (g_state.mode == MODE_ERROR && !g_state.gesture_mode_active);

  if (is_quiet || is_error_resting) {
    ui_stop_marquee();
    layer_set_hidden(text_layer_get_layer(s_track_layer), true);
    layer_set_hidden(text_layer_get_layer(s_artist_layer), true);
    layer_set_hidden(s_zone_layer, true);
    if (s_logo_layer) layer_set_hidden(bitmap_layer_get_layer(s_logo_layer), false);

    watchface_set_playback_state(false, false);
    watchface_show_centered();
    watchface_set_date_visibility(true);

    #if ENABLE_VOLUME
    if (s_vol_layer) layer_set_hidden(text_layer_get_layer(s_vol_layer), true);
    #endif
    return;
  }

  if (g_state.mode == MODE_ERROR) {
    // Active Gesture Mode while disconnected: show detailed status + retry prompt
    ui_stop_marquee();
    watchface_set_playback_state(false, false);
    watchface_show(NATIVE_Y(24, 30, bounds.size.h));
    watchface_set_date_visibility(false);

    layer_set_hidden(text_layer_get_layer(s_track_layer), false);
    layer_set_hidden(text_layer_get_layer(s_artist_layer), false);
    layer_set_hidden(s_zone_layer, false);

    if (g_state.error_kind == ERROR_KIND_PHONE) {
      safe_set_text(s_track_layer, "Phone Disconnected");
      safe_set_text(s_artist_layer, "Tap or flick to retry");
    } else if (g_state.is_checking) {
      safe_set_text(s_track_layer, "Checking...");
      safe_set_text(s_artist_layer, "Looking for bridge");
    } else {
      safe_set_text(s_track_layer, "Bridge Not Found");
      safe_set_text(s_artist_layer, "Tap or flick to retry");
    }

    layer_mark_dirty(s_zone_layer);
    #if ENABLE_VOLUME
    if (s_vol_layer) layer_set_hidden(text_layer_get_layer(s_vol_layer), true);
    #endif
    return;
  }

  // Normal playback / metadata state
  safe_set_text(s_track_layer, g_state.track_buf);
  if (strcmp(g_state.track_buf, "No Core") == 0) {
    safe_set_text(s_artist_layer, "Is the extension enabled?");
  } else {
    safe_set_text(s_artist_layer, g_state.artist_buf);
  }

  bool no_music = (g_state.track_buf[0] == '\0' ||
                   strcmp(g_state.track_buf, "Loading...") == 0 ||
                   strcmp(g_state.track_buf, "Waiting for Roon...") == 0 ||
                   strcmp(g_state.track_buf, "No Core") == 0);

  watchface_set_playback_state(!no_music, g_state.is_playing);
  watchface_show(NATIVE_Y(24, 30, bounds.size.h));
  watchface_set_date_visibility(false);

  layer_set_hidden(text_layer_get_layer(s_track_layer), false);
  layer_set_hidden(text_layer_get_layer(s_artist_layer), false);
  layer_set_hidden(s_zone_layer, !g_state.gesture_mode_active);
  if (s_logo_layer) layer_set_hidden(bitmap_layer_get_layer(s_logo_layer), false);

  layer_mark_dirty(s_zone_layer);

  if (g_state.gesture_mode_active && !s_marquee_spawn_anim && g_state.scroll_mode == 1) {
    ui_start_marquee();
  }

  #if ENABLE_VOLUME
  if (s_vol_layer) {
    if (g_state.is_flashing_vol) {
      if (g_state.is_fixed) {
        snprintf(g_state.vol_buf, sizeof(g_state.vol_buf), "Fixed Vol");
      } else if (g_state.volume == -1) {
        snprintf(g_state.vol_buf, sizeof(g_state.vol_buf), "Vol: --");
      } else {
        snprintf(g_state.vol_buf, sizeof(g_state.vol_buf), "Vol: %d", g_state.volume);
      }

      text_layer_set_text(s_vol_layer, g_state.vol_buf);
      layer_set_hidden(text_layer_get_layer(s_vol_layer), false);
    } else {
      layer_set_hidden(text_layer_get_layer(s_vol_layer), true);
    }
  }
  #endif
}

void ui_tick_handler(struct tm *tick_time) {
  watchface_tick_handler(tick_time);
  ui_update();
}

// --- VOLUME OVERLAY ---
#if ENABLE_VOLUME
static void vol_flash_cb(void *data) {
  g_state.is_flashing_vol = false;
  s_vol_flash_timer = NULL;

  input_exit_gesture_mode();
}
#endif

void ui_flash_volume(int ms) {
  #if ENABLE_VOLUME
  g_state.is_flashing_vol = true;
  if (s_vol_flash_timer) {
    app_timer_cancel(s_vol_flash_timer);
    s_vol_flash_timer = NULL;
  }

  if (!g_state.is_touching) {
    s_vol_flash_timer = app_timer_register(ms, vol_flash_cb, NULL);
    if (g_state.gesture_mode_active) {
      input_extend_gesture_mode();
    }
  }

  ui_update();
  #endif
}

void ui_pause_vol_flash_timer(void) {
  #if ENABLE_VOLUME
  if (s_vol_flash_timer) {
    app_timer_cancel(s_vol_flash_timer);
    s_vol_flash_timer = NULL;
  }
  #endif
}

void ui_cancel_vol_flash(void) {
  #if ENABLE_VOLUME
  g_state.is_flashing_vol = false;
  if (s_vol_flash_timer) {
    app_timer_cancel(s_vol_flash_timer);
    s_vol_flash_timer = NULL;
  }
  #endif
}

// --- ZONE PILL ---
static void zone_layer_update_proc(Layer *layer, GContext *ctx) {
  if (!g_state.window_loaded || !g_state.gesture_mode_active) return;

  GRect bounds = layer_get_bounds(layer);
  const char *text_to_draw = (g_state.mode == MODE_ERROR) ? "Connection Error" : g_state.zone_buf;
  if (!s_zone_font || strlen(text_to_draw) == 0) return;

  GSize text_size = graphics_text_layout_get_content_size(
      text_to_draw, s_zone_font, GRect(0, 0, bounds.size.w - 12, bounds.size.h), GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter);

  int padding_x = 6;
  int padding_y_total = 4;

  int box_width = text_size.w + (padding_x * 2);
  if (box_width > bounds.size.w) box_width = bounds.size.w;

  int box_height = text_size.h + padding_y_total;
  if (box_height > bounds.size.h) box_height = bounds.size.h;

  int box_x = (bounds.size.w - box_width) / 2;
  int box_y = (bounds.size.h - box_height) / 2;

  GRect box_rect = GRect(box_x, box_y, box_width, box_height);
  GRect text_rect = GRect(box_x + padding_x, box_y - 2, text_size.w, box_height + 4);

  GColor bg_color = (g_state.theme == 1) ? GColorWhite : GColorBlack;
  GColor fg_color = (g_state.theme == 1) ? GColorBlack : GColorWhite;

  if (g_state.mode == MODE_ZONE) {
    graphics_context_set_fill_color(ctx, fg_color);
    graphics_fill_rect(ctx, box_rect, 3, GCornersAll);
    graphics_context_set_text_color(ctx, bg_color);
  } else {
    graphics_context_set_stroke_color(ctx, fg_color);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_draw_round_rect(ctx, box_rect, 3);
    graphics_context_set_text_color(ctx, fg_color);
  }

  graphics_draw_text(ctx, text_to_draw, s_zone_font, text_rect, GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

// --- WINDOW LIFECYCLE ---
void ui_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_time_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_COMFORTAA_BOLD_42));
  watchface_init(root, g_state.theme == 1, s_time_font);

  s_logo_layer = bitmap_layer_create(GRect(0, NATIVE_Y(4, 10, bounds.size.h), bounds.size.w, NATIVE_H(20, 20, bounds.size.h)));
  bitmap_layer_set_background_color(s_logo_layer, GColorClear);
  bitmap_layer_set_compositing_mode(s_logo_layer, GCompOpSet);
  bitmap_layer_set_alignment(s_logo_layer, GAlignCenter);
  layer_add_child(root, bitmap_layer_get_layer(s_logo_layer));

  s_track_layer = text_layer_create(GRect(0, (bounds.size.h / 2) + NATIVE_Y(12, 14, bounds.size.h), bounds.size.w, NATIVE_H(32, 32, bounds.size.h)));
  text_layer_set_text(s_track_layer, "Loading...");
  text_layer_set_text_alignment(s_track_layer, GTextAlignmentCenter);
  text_layer_set_overflow_mode(s_track_layer, GTextOverflowModeTrailingEllipsis);
  text_layer_set_background_color(s_track_layer, GColorClear);
  layer_add_child(root, text_layer_get_layer(s_track_layer));

  s_artist_layer = text_layer_create(GRect(0, (bounds.size.h / 2) + NATIVE_Y(36, 40, bounds.size.h), bounds.size.w, NATIVE_H(28, 28, bounds.size.h)));
  text_layer_set_text_alignment(s_artist_layer, GTextAlignmentCenter);
  text_layer_set_overflow_mode(s_artist_layer, GTextOverflowModeTrailingEllipsis);
  text_layer_set_background_color(s_artist_layer, GColorClear);
  layer_add_child(root, text_layer_get_layer(s_artist_layer));

  s_zone_layer = layer_create(GRect(0, bounds.size.h - NATIVE_H(26, 32, bounds.size.h), bounds.size.w, NATIVE_H(26, 26, bounds.size.h)));
  layer_set_update_proc(s_zone_layer, zone_layer_update_proc);
  layer_set_hidden(s_zone_layer, true);
  layer_add_child(root, s_zone_layer);

  s_glow_layer = layer_create(bounds);
  layer_set_update_proc(s_glow_layer, glow_layer_update_proc);
  layer_set_hidden(s_glow_layer, true);
  layer_add_child(root, s_glow_layer);

  #if ENABLE_VOLUME
  s_vol_layer = text_layer_create(GRect(0, NATIVE_Y(55, 60, bounds.size.h), bounds.size.w, NATIVE_H(56, 56, bounds.size.h)));
  text_layer_set_text(s_vol_layer, "Vol: --");
  text_layer_set_font(s_vol_layer, fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD));
  text_layer_set_text_alignment(s_vol_layer, GTextAlignmentCenter);
  layer_set_hidden(text_layer_get_layer(s_vol_layer), true);
  layer_add_child(root, text_layer_get_layer(s_vol_layer));
  #endif

  ui_apply_fonts();
  g_state.window_loaded = true;
  ui_apply_theme();
  ui_apply_layout();

  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  ui_tick_handler(t);
}

void ui_window_unload(Window *window) {
  g_state.window_loaded = false;

  if (s_glow_pulse_timer) {
    app_timer_cancel(s_glow_pulse_timer);
    s_glow_pulse_timer = NULL;
  }

  ui_stop_marquee();
  watchface_deinit();

  #if ENABLE_VOLUME
  if (s_vol_flash_timer) {
    app_timer_cancel(s_vol_flash_timer);
    s_vol_flash_timer = NULL;
  }
  text_layer_destroy(s_vol_layer);
  s_vol_layer = NULL;
  #endif

  layer_destroy(s_glow_layer);
  text_layer_destroy(s_track_layer);
  text_layer_destroy(s_artist_layer);
  layer_destroy(s_zone_layer);
  bitmap_layer_destroy(s_logo_layer);

  if (s_time_font) {
    fonts_unload_custom_font(s_time_font);
    s_time_font = NULL;
  }
  if (s_logo_bitmap) {
    gbitmap_destroy(s_logo_bitmap);
    s_logo_bitmap = NULL;
  }
}
