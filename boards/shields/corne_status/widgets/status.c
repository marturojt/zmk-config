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
#include <zmk/hid.h>
#include <zmk/split/central.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zmk/events/activity_state_changed.h>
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
enum { BASE_ID, NAV_ID, SYM_ID, ADJ_ID, WIN_ID, WIN_NAV_ID, WIN_ADJ_ID, GUARD_ID };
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

static void battery_line(lv_obj_t *canvas, int y, char side, uint8_t level) {
    char text[8];
    if (level == 0 || level > 100) {
        // The BLE central reports zero on disconnect.
        snprintf(text, sizeof(text), "%c --%%", side);
    } else {
        snprintf(text, sizeof(text), "%c%3u%%", side, (unsigned)level);
    }
    field(canvas, 0, y, 43, 12, &lv_font_unscii_8, text, level > 0 && level < 20);
}

static void draw_top(lv_obj_t *widget, const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 0);
    lv_canvas_fill_bg(canvas, LVGL_BACKGROUND, LV_OPA_COVER);
    battery_line(canvas, 0, 'L', state->battery);
    battery_line(canvas, 12, 'R', state->right_battery);
    const char *link = state->selected_endpoint.transport == ZMK_TRANSPORT_USB
        ? LV_SYMBOL_USB : (state->active_profile_connected ? LV_SYMBOL_WIFI :
                          (state->active_profile_bonded ? LV_SYMBOL_CLOSE : LV_SYMBOL_SETTINGS));
    field(canvas, 44, 2, 24, 20, &lv_font_montserrat_16, link, false);
    for (int i = 0; i < NICEVIEW_PROFILE_COUNT; ++i) {
        char digit[2] = {'0' + i, 0};
        field(canvas, 14 * i, 25, 12, 12, &lv_font_unscii_8, digit,
              i == state->active_profile_index);
    }
    field(canvas, 0, 37, 68, 19, &lv_font_montserrat_16, state->windows ? "WIN" : "MAC", false);
    char rate[9];
    snprintf(rate, sizeof(rate), "WPM %u", (unsigned)state->wpm);
    field(canvas, 0, 56, 68, 12, &lv_font_unscii_8, rate, false);
    rotate_canvas(canvas);
}

static void draw_middle(lv_obj_t *widget, const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 1);
    lv_canvas_fill_bg(canvas, LVGL_BACKGROUND, LV_OPA_COVER);
    if (state->countdown) {
        char profile[9], remaining[8];
        snprintf(profile, sizeof(profile), "BT %d %s", state->clear_profile % 10,
                 state->clear_profile == 1 ? "WIN" : "MAC");
        snprintf(remaining, sizeof(remaining), "%d s", state->countdown);
        field(canvas, 0, 1, 68, 15, &lv_font_unscii_8, profile, true);
        field(canvas, 0, 19, 68, 18, &lv_font_montserrat_14, "BT CLR", false);
        field(canvas, 0, 40, 68, 23, &lv_font_montserrat_18,
              state->countdown < 0 ? "OK" : remaining, true);
    } else {
        for (int i = 0; i < 4; ++i) {
            field(canvas, 35 * (i % 2), 17 * (i / 2), 33, 16, &lv_font_unscii_8,
                  layer_names[i], i == state->layer_index);
        }
        const char *mods[] = {"CTRL", "SFT", state->windows ? "ALT" : "OPT",
                              state->windows ? "WIN" : "CMD"};
        for (int i = 0; i < 4; ++i) {
            field(canvas, 35 * (i % 2), 38 + 15 * (i / 2), 33, 14, &lv_font_unscii_8,
                  mods[i], (state->modifiers & (BIT(i) | BIT(i + 4))) != 0);
        }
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

#include "guard.h"

// The settings commit runs after the BLE profile index has been loaded.
// Change only the WIN bit. In particular, do not release held layers.
static int restore_layout(void) {
    bool windows = zmk_ble_active_profile_index() == 1;
    if (windows == zmk_keymap_layer_active(WIN_ID)) {
        return 0;
    }
    return windows ? zmk_keymap_layer_activate(WIN_ID, true)
                   : zmk_keymap_layer_deactivate(WIN_ID, true);
}

SETTINGS_STATIC_HANDLER_DEFINE(corne_layout, "corne_layout", NULL, NULL, restore_layout, NULL);

static struct clear_guard guard;
static struct k_spinlock guard_lock;
static atomic_t clear_display;
static void draw_guard(struct k_work *work) {
    int packed = atomic_get(&clear_display);
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        widget->state.clear_profile = packed >> 8;
        widget->state.countdown = (packed & 255) - 1;
        draw_middle(widget->obj, &widget->state);
    }
}
static K_WORK_DEFINE(guard_ui, draw_guard);

static void show_guard(int profile, int seconds) {
    atomic_set(&clear_display, (profile << 8) | (seconds + 1));
    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &guard_ui);
    }
}

static void guard_tick(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(guard_timer, guard_tick);

static void guard_tick(struct k_work *work) {
    k_spinlock_key_t key = k_spin_lock(&guard_lock);
    uint32_t now = k_uptime_get_32();
    int profile = guard.profile;
    int remaining = guard_step(&guard, now, zmk_ble_active_profile_index(),
                               zmk_keymap_layer_active(ADJ_ID),
                               zmk_keymap_layer_active(GUARD_ID));
    bool armed = guard.armed;
    uint32_t delay = 1000 - ((now - guard.start_ms) % 1000);
    k_spin_unlock(&guard_lock, key);

    if (remaining == -1) {
        if (!zmk_keymap_layer_active(ADJ_ID) || !zmk_keymap_layer_active(GUARD_ID) ||
            profile != zmk_ble_active_profile_index() || zmk_ble_active_profile_is_open()) {
            show_guard(0, 0);
            return;
        }
        zmk_ble_clear_bonds();
        show_guard(profile, -1);
        k_work_reschedule(&guard_timer, K_SECONDS(1));
    } else {
        show_guard(profile, remaining);
        if (armed) {
            k_work_reschedule(&guard_timer, K_MSEC(delay));
        }
    }
}

static int layout_event(const zmk_event_t *eh) {
    const struct zmk_layer_state_changed *layer = as_zmk_layer_state_changed(eh);
    bool changed = as_zmk_ble_active_profile_changed(eh) != NULL;
    if (changed) {
        restore_layout();
    }
    bool start = layer && layer->layer == GUARD_ID && layer->state;
    bool stop = layer && !layer->state && (layer->layer == GUARD_ID || layer->layer == ADJ_ID);
    const struct zmk_activity_state_changed *activity = as_zmk_activity_state_changed(eh);
    const struct zmk_peripheral_battery_state_changed *peer = as_zmk_peripheral_battery_state_changed(eh);
    int profile = zmk_ble_active_profile_index();
    k_spinlock_key_t key = k_spin_lock(&guard_lock);
    stop = stop || (peer && !peer->state_of_charge) || (changed && guard.armed && guard.profile != profile) ||
           (activity && activity->state == ZMK_ACTIVITY_SLEEP);
    if (start) {
        guard = (struct clear_guard){
            .armed = zmk_keymap_layer_active(ADJ_ID) && zmk_display_is_initialized() &&
                     !zmk_ble_active_profile_is_open(),
            .profile = profile, .start_ms = k_uptime_get_32()};
    } else if (stop) {
        guard.armed = false;
    }
    bool armed = guard.armed;
    k_spin_unlock(&guard_lock, key);
    if (start || stop) {
        k_work_cancel_delayable(&guard_timer);
        show_guard(0, 0);
        if (start && armed) {
            k_work_reschedule(&guard_timer, K_SECONDS(1));
        }
    }
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(corne_layout_events, layout_event);
ZMK_SUBSCRIPTION(corne_layout_events, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(corne_layout_events, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(corne_layout_events, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(corne_layout_events, zmk_peripheral_battery_state_changed);

static void update_right(uint8_t level) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        widget->state.right_battery = level;
        draw_top(widget->obj, &widget->state);
    }
}

static uint8_t right_level(const zmk_event_t *eh) {
    uint8_t level = 0;
    zmk_split_central_get_peripheral_battery_level(0, &level);
    return level;
}
ZMK_DISPLAY_WIDGET_LISTENER(corne_right_level, uint8_t, update_right, right_level)
ZMK_SUBSCRIPTION(corne_right_level, zmk_peripheral_battery_state_changed);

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
    uint8_t mods = zmk_hid_get_explicit_mods();
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        if (widget->state.modifiers != mods) {
            widget->state.modifiers = mods;
            draw_middle(widget->obj, &widget->state);
        }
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
    corne_right_level_init();
    widget_output_status_init();
    widget_layer_status_init();
    widget_wpm_status_init();
    refresh_caps(NULL);

    return 0;
}

lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget) { return widget->obj; }
