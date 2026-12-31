/*
 *
 * Copyright (c) 2025 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 */

#include <zephyr/kernel.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/battery.h>
#include <zmk/display.h>
#include "status.h"
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/wpm_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/usb.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/keymap.h>
#include <zmk/wpm.h>
#include <zephyr/device.h>
#include <zmk/hid_indicators.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/keycode_state_changed.h>

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct output_status_state {
    struct zmk_endpoint_instance selected_endpoint;
    int active_profile_index;
    bool active_profile_connected;
    bool active_profile_bonded;
    bool profiles_connected[NICEVIEW_PROFILE_COUNT];
    bool profiles_bonded[NICEVIEW_PROFILE_COUNT];
};

struct layer_status_state {
    zmk_keymap_layer_index_t index;
    bool windows;
};

struct wpm_status_state {
    uint8_t wpm;
};

// Keep layer numbers aligned with config/corne.keymap. WIN_NAV overrides
// three NAV bindings, but is not a separate user-facing mode.
enum { BASE_ID, NAV_ID, SYM_ID, ADJ_ID, WIN_ID, WIN_NAV_ID };
static const char *const layer_names[] = {"BASE", "NAV", "SYM", "ADJ"};

static void field(lv_obj_t *canvas, int x, int y, int width, int height,
                  const lv_font_t *font, const char *label, bool active) {
    lv_draw_label_dsc_t text;
    init_label_dsc(&text, active ? LVGL_BACKGROUND : LVGL_FOREGROUND, font, LV_TEXT_ALIGN_CENTER);
    if (active) {
        lv_draw_rect_dsc_t fill;
        init_rect_dsc(&fill, LVGL_FOREGROUND);
        canvas_draw_rect(canvas, x, y, width, height, &fill);
    }
    if (!label[0]) { return; }
    canvas_draw_text(canvas, x, y + (height - font->line_height) / 2, width, &text, label);
}

static void draw_top(lv_obj_t *widget, const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 0);
    lv_canvas_fill_bg(canvas, LVGL_BACKGROUND, LV_OPA_COVER);
    draw_battery(canvas, state);
    const char *link = state->selected_endpoint.transport == ZMK_TRANSPORT_USB
        ? LV_SYMBOL_USB : (state->active_profile_connected ? LV_SYMBOL_WIFI :
                          (state->active_profile_bonded ? LV_SYMBOL_CLOSE : LV_SYMBOL_SETTINGS));
    field(canvas, 39, 0, 29, 18, &lv_font_montserrat_16, link, false);

    for (int i = 0; i < NICEVIEW_PROFILE_COUNT; ++i) {
        char digit[2] = {'0' + i, 0};
        field(canvas, 14 * i, 20, 12, 14, &lv_font_unscii_8, digit,
              i == state->active_profile_index);
    }
    field(canvas, 0, 36, 68, 19, &lv_font_montserrat_16, state->windows ? "WIN" : "MAC", false);
    field(canvas, 0, 55, 68, 1, &lv_font_unscii_8, "", true);
    char rate[9];
    snprintf(rate, sizeof(rate), "WPM %u", (unsigned)state->wpm);
    field(canvas, 0, 56, 68, 12, &lv_font_unscii_8, rate, false);
    rotate_canvas(canvas);
}

static void draw_middle(lv_obj_t *widget, const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 1);
    lv_canvas_fill_bg(canvas, LVGL_BACKGROUND, LV_OPA_COVER);
    for (int i = 0; i < ARRAY_SIZE(layer_names); ++i) {
        field(canvas, 0, 17 * i, 68, 17, &lv_font_montserrat_14, layer_names[i],
              i == state->layer_index);
    }
    rotate_canvas(canvas);
}

static void draw_bottom(lv_obj_t *widget, const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 2);
    lv_canvas_fill_bg(canvas, LVGL_BACKGROUND, LV_OPA_COVER);
    field(canvas, 0, 4, 32, 16, &lv_font_unscii_8, "CAPS", state->caps_lock);
    field(canvas, 36, 4, 32, 16, &lv_font_unscii_8, "WORD", state->caps_word);
    rotate_canvas(canvas);
}

static void set_battery_status(struct zmk_widget_status *widget,
                               struct battery_status_state state) {
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    widget->state.charging = state.usb_present;
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

    widget->state.battery = state.level;

    draw_top(widget->obj, &widget->state);
}

static void battery_status_update_cb(struct battery_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_battery_status(widget, state); }
}

static struct battery_status_state battery_status_get_state(const zmk_event_t *eh) {
    const struct zmk_battery_state_changed *ev = as_zmk_battery_state_changed(eh);

    return (struct battery_status_state){
        .level = (ev != NULL) ? ev->state_of_charge : zmk_battery_state_of_charge(),
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
        .usb_present = zmk_usb_is_powered(),
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */
    };
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_battery_status, struct battery_status_state,
                            battery_status_update_cb, battery_status_get_state)

ZMK_SUBSCRIPTION(widget_battery_status, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_battery_status, zmk_usb_conn_state_changed);
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

static void set_output_status(struct zmk_widget_status *widget,
                              const struct output_status_state *state) {
    widget->state.selected_endpoint = state->selected_endpoint;
    widget->state.active_profile_index = state->active_profile_index;
    widget->state.active_profile_connected = state->active_profile_connected;
    widget->state.active_profile_bonded = state->active_profile_bonded;
    for (int i = 0; i < NICEVIEW_PROFILE_COUNT; ++i) {
        widget->state.profiles_connected[i] = state->profiles_connected[i];
        widget->state.profiles_bonded[i] = state->profiles_bonded[i];
    }

    draw_top(widget->obj, &widget->state);
    draw_middle(widget->obj, &widget->state);
}

static void output_status_update_cb(struct output_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_output_status(widget, &state); }
}

static struct output_status_state output_status_get_state(const zmk_event_t *_eh) {
    struct output_status_state state = {
        .selected_endpoint = zmk_endpoint_get_selected(),
        .active_profile_index = zmk_ble_active_profile_index(),
        .active_profile_connected = zmk_ble_active_profile_is_connected(),
        .active_profile_bonded = !zmk_ble_active_profile_is_open(),
    };
    for (int i = 0; i < MIN(NICEVIEW_PROFILE_COUNT, ZMK_BLE_PROFILE_COUNT); ++i) {
        state.profiles_connected[i] = zmk_ble_profile_is_connected(i);
        state.profiles_bonded[i] = !zmk_ble_profile_is_open(i);
    }
    return state;
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_output_status, struct output_status_state,
                            output_status_update_cb, output_status_get_state)
ZMK_SUBSCRIPTION(widget_output_status, zmk_endpoint_changed);

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_output_status, zmk_usb_conn_state_changed);
#endif
#if defined(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(widget_output_status, zmk_ble_active_profile_changed);
#endif

static struct layer_status_state layer_status_get_state(const zmk_event_t *eh) {
    return (struct layer_status_state){
        .windows = zmk_keymap_layer_active(WIN_ID),
        .index = zmk_keymap_layer_active(ADJ_ID) ? ADJ_ID :
                 zmk_keymap_layer_active(SYM_ID) ? SYM_ID :
                 zmk_keymap_layer_active(NAV_ID) ? NAV_ID : BASE_ID,
    };
}

static void layer_status_update_cb(struct layer_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        if (widget->state.windows != state.windows) {
            widget->state.windows = state.windows;
            draw_top(widget->obj, &widget->state);
        }
        widget->state.layer_index = state.index;
        draw_middle(widget->obj, &widget->state);
    }
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_layer_status, struct layer_status_state, layer_status_update_cb,
                            layer_status_get_state)
ZMK_SUBSCRIPTION(widget_layer_status, zmk_layer_state_changed);

// Native Caps Word currently has no public change event. Its device data
// begins with bool active (app/src/behaviors/behavior_caps_word.c).
// Read only this flag after dispatch, never modify the behavior.
static bool word_enabled(void) {
    const struct device *dev = DEVICE_DT_GET(DT_NODELABEL(caps_word));
    bool active = false;
    if (device_is_ready(dev) && dev->data) {
        memcpy(&active, dev->data, sizeof(active));
    }
    return active;
}

static void refresh_caps(struct k_work *work) {
    struct zmk_widget_status *widget;
    bool lock = (zmk_hid_indicators_get_current_profile() & BIT(1)) != 0;
    bool word = word_enabled();
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        if (work && widget->state.caps_lock == lock && widget->state.caps_word == word) {
            continue;
        }
        widget->state.caps_lock = lock;
        widget->state.caps_word = word;
        draw_bottom(widget->obj, &widget->state);
    }
}

static K_WORK_DELAYABLE_DEFINE(caps_work, refresh_caps);
static int caps_event(const zmk_event_t *eh) {
    if (zmk_display_is_initialized()) {
        k_work_schedule_for_queue(zmk_display_work_q(), &caps_work, K_MSEC(15));
    }
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(corne_caps, caps_event);
ZMK_SUBSCRIPTION(corne_caps, zmk_hid_indicators_changed);
ZMK_SUBSCRIPTION(corne_caps, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(corne_caps, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(corne_caps, zmk_position_state_changed);
ZMK_SUBSCRIPTION(corne_caps, zmk_keycode_state_changed);

static void set_wpm_status(struct zmk_widget_status *widget, struct wpm_status_state state) {
    widget->state.wpm = state.wpm;
    draw_top(widget->obj, &widget->state);
}

static void wpm_status_update_cb(struct wpm_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_wpm_status(widget, state); }
}

struct wpm_status_state wpm_status_get_state(const zmk_event_t *eh) {
    return (struct wpm_status_state){.wpm = zmk_wpm_get_state()};
};

ZMK_DISPLAY_WIDGET_LISTENER(widget_wpm_status, struct wpm_status_state, wpm_status_update_cb,
                            wpm_status_get_state)
ZMK_SUBSCRIPTION(widget_wpm_status, zmk_wpm_state_changed);

int zmk_widget_status_init(struct zmk_widget_status *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_set_size(widget->obj, 160, 68);
    lv_obj_t *top = lv_canvas_create(widget->obj);
    lv_obj_align(top, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_canvas_set_buffer(top, widget->cbuf, CANVAS_SIZE, CANVAS_SIZE, CANVAS_COLOR_FORMAT);
    lv_obj_t *middle = lv_canvas_create(widget->obj);
    lv_obj_align(middle, LV_ALIGN_TOP_LEFT, 24, 0);
    lv_canvas_set_buffer(middle, widget->cbuf2, CANVAS_SIZE, CANVAS_SIZE, CANVAS_COLOR_FORMAT);
    lv_obj_t *bottom = lv_canvas_create(widget->obj);
    lv_obj_align(bottom, LV_ALIGN_TOP_LEFT, -44, 0);
    lv_canvas_set_buffer(bottom, widget->cbuf3, CANVAS_SIZE, CANVAS_SIZE, CANVAS_COLOR_FORMAT);

    sys_slist_append(&widgets, &widget->node);
    widget_battery_status_init();
    widget_output_status_init();
    widget_layer_status_init();
    widget_wpm_status_init();
    refresh_caps(NULL);

    return 0;
}

lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget) { return widget->obj; }
