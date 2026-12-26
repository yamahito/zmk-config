/* SPDX-License-Identifier: MIT */
#pragma once

#include <lvgl.h>
#include <stdbool.h>
#include <stdint.h>

/* The panel is 160x68 and used in portrait. LVGL cannot rotate a 1-bit
 * display, so each part is drawn upright on a square canvas and then turned. */
#define CANVAS_SIZE 68
#define PROFILE_PIPS 5

struct screen_state {
    uint8_t battery;       /* this half, % */
    bool charging;         /* this half has USB power */
    uint8_t other_battery; /* other half, %; 0 = not connected */
    bool usb;              /* keystrokes are going over USB rather than Bluetooth */
    uint8_t profile;       /* zero-based */
    char profile_name[32]; /* "" to show the number */
    bool profile_paired;
    bool profile_connected;
    uint8_t layer;
    const char *layer_name;
};

void draw_power(lv_obj_t *canvas, lv_color_t *buf, const struct screen_state *s);
void draw_connection(lv_obj_t *canvas, lv_color_t *buf, const struct screen_state *s);
void draw_layer(lv_obj_t *canvas, lv_color_t *buf, const struct screen_state *s);
