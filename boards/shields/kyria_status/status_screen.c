/* SPDX-License-Identifier: MIT */
#include <zephyr/kernel.h>

#include <zmk/battery.h>
#include <zmk/ble.h>
#include <zmk/display.h>
#include <zmk/display/status_screen.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/split/bluetooth/central.h>
#include <zmk/usb.h>

#include "draw.h"
#include "host_names.h"

static struct screen_state state;
static lv_obj_t *power_canvas, *connection_canvas, *layer_canvas;
static lv_color_t power_buf[CANVAS_SIZE * CANVAS_SIZE];
static lv_color_t connection_buf[CANVAS_SIZE * CANVAS_SIZE];
static lv_color_t layer_buf[CANVAS_SIZE * CANVAS_SIZE];

/* --- This half's battery ------------------------------------------------- */

struct battery_state {
    uint8_t level;
    bool charging;
};

static struct battery_state battery_get(const zmk_event_t *eh) {
    const struct zmk_battery_state_changed *ev = as_zmk_battery_state_changed(eh);
    return (struct battery_state){
        .level = ev != NULL ? ev->state_of_charge : zmk_battery_state_of_charge(),
        .charging = zmk_usb_is_powered(),
    };
}

static void battery_update(struct battery_state s) {
    state.battery = s.level;
    state.charging = s.charging;
    draw_power(power_canvas, power_buf, &state);
}

ZMK_DISPLAY_WIDGET_LISTENER(ks_battery, struct battery_state, battery_update, battery_get)
ZMK_SUBSCRIPTION(ks_battery, zmk_battery_state_changed);
ZMK_SUBSCRIPTION(ks_battery, zmk_usb_conn_state_changed);

/* --- The other half: battery level, 0 when it is not connected ----------- */

struct other_half_state {
    uint8_t level;
};

static struct other_half_state other_half_get(const zmk_event_t *eh) {
    const struct zmk_peripheral_battery_state_changed *ev =
        as_zmk_peripheral_battery_state_changed(eh);
    uint8_t level = 0;
    if (ev != NULL) {
        level = ev->state_of_charge;
    } else if (zmk_split_get_peripheral_battery_level(0, &level) != 0) {
        level = 0;
    }
    return (struct other_half_state){.level = level};
}

static void other_half_update(struct other_half_state s) {
    state.other_battery = s.level;
    draw_power(power_canvas, power_buf, &state);
}

ZMK_DISPLAY_WIDGET_LISTENER(ks_other_half, struct other_half_state, other_half_update,
                            other_half_get)
ZMK_SUBSCRIPTION(ks_other_half, zmk_peripheral_battery_state_changed);

/* --- USB or Bluetooth, and the selected profile -------------------------- */

struct output_state {
    bool usb;
    uint8_t profile;
    char name[32];
    bool paired;
    bool connected;
};

static struct output_state output_get(const zmk_event_t *eh) {
    struct output_state s = {
        .usb = zmk_endpoints_selected().transport == ZMK_TRANSPORT_USB,
        .profile = zmk_ble_active_profile_index(),
        .paired = !zmk_ble_active_profile_is_open(),
        .connected = zmk_ble_active_profile_is_connected(),
    };
    kyria_active_host_name(s.name, sizeof(s.name));
    return s;
}

static void output_update(struct output_state s) {
    state.usb = s.usb;
    state.profile = s.profile;
    memcpy(state.profile_name, s.name, sizeof(state.profile_name));
    state.profile_paired = s.paired;
    state.profile_connected = s.connected;
    draw_power(power_canvas, power_buf, &state);
    draw_connection(connection_canvas, connection_buf, &state);
}

ZMK_DISPLAY_WIDGET_LISTENER(ks_output, struct output_state, output_update, output_get)
ZMK_SUBSCRIPTION(ks_output, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(ks_output, zmk_usb_conn_state_changed);
ZMK_SUBSCRIPTION(ks_output, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(ks_output, kyria_host_name_changed);

/* --- Layer ---------------------------------------------------------------- */

struct layer_state {
    uint8_t index;
    const char *name;
};

static struct layer_state layer_get(const zmk_event_t *eh) {
    zmk_keymap_layer_index_t index = zmk_keymap_highest_layer_active();
    return (struct layer_state){
        .index = index,
        .name = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(index)),
    };
}

static void layer_update(struct layer_state s) {
    state.layer = s.index;
    state.layer_name = s.name;
    draw_layer(layer_canvas, layer_buf, &state);
}

ZMK_DISPLAY_WIDGET_LISTENER(ks_layer, struct layer_state, layer_update, layer_get)
ZMK_SUBSCRIPTION(ks_layer, zmk_layer_state_changed);

/* --- Screen --------------------------------------------------------------- */

static lv_obj_t *add_canvas(lv_obj_t *parent, lv_color_t *buf, int x) {
    lv_obj_t *canvas = lv_canvas_create(parent);
    lv_canvas_set_buffer(canvas, buf, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);
    lv_obj_align(canvas, LV_ALIGN_TOP_LEFT, x, 0);
    return canvas;
}

lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *screen = lv_obj_create(NULL);

    /* Portrait top is the panel's right-hand edge */
    power_canvas = add_canvas(screen, power_buf, 92);
    connection_canvas = add_canvas(screen, connection_buf, 24);
    layer_canvas = add_canvas(screen, layer_buf, -44);

    ks_battery_init();
    ks_other_half_init();
    ks_output_init();
    ks_layer_init();

    return screen;
}
