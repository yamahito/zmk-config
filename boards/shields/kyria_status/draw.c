/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "draw.h"

#define FG lv_color_black()
#define BG lv_color_white()

static void rect(lv_obj_t *c, int x, int y, int w, int h, lv_color_t colour) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = colour;
    lv_canvas_draw_rect(c, x, y, w, h, &d);
}

static void text(lv_obj_t *c, int x, int y, int w, const lv_font_t *font, lv_text_align_t align,
                 lv_color_t colour, const char *str) {
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.color = colour;
    d.font = font;
    d.align = align;
    lv_canvas_draw_text(c, x, y, w, &d, str);
}

static void rotate(lv_obj_t *canvas, lv_color_t *buf) {
    static lv_color_t tmp[CANVAS_SIZE * CANVAS_SIZE];
    memcpy(tmp, buf, sizeof(tmp));
    lv_img_dsc_t img = {0};
    img.data = (void *)tmp;
    img.header.cf = LV_IMG_CF_TRUE_COLOR;
    img.header.w = CANVAS_SIZE;
    img.header.h = CANVAS_SIZE;
    lv_canvas_fill_bg(canvas, BG, LV_OPA_COVER);
    lv_canvas_transform(canvas, &img, 900, LV_IMG_ZOOM_NONE, -1, 0, CANVAS_SIZE / 2,
                        CANVAS_SIZE / 2, true);
}

static void battery_row(lv_obj_t *c, int y, const char *side, uint8_t level, bool charging) {
    text(c, 1, y, 14, &lv_font_montserrat_14, LV_TEXT_ALIGN_LEFT, FG, side);
    rect(c, 16, y + 2, 34, 13, FG);
    rect(c, 17, y + 3, 32, 11, BG);
    rect(c, 50, y + 5, 2, 7, FG);
    int fill = (level > 100 ? 100 : level) * 28 / 100;
    if (level > 0 && fill == 0) {
        fill = 1;
    }
    rect(c, 19, y + 5, fill, 7, FG);
    if (charging) {
        text(c, 54, y, 14, &lv_font_montserrat_14, LV_TEXT_ALIGN_CENTER, FG, LV_SYMBOL_CHARGE);
    }
}

void draw_power(lv_obj_t *c, lv_color_t *buf, const struct screen_state *s) {
    lv_canvas_fill_bg(c, BG, LV_OPA_COVER);

    battery_row(c, 1, "L", s->battery, s->charging);

    if (s->other_battery > 0) {
        battery_row(c, 19, "R", s->other_battery, false);
    } else {
        /* Inverted, so a missing half is obvious at a glance */
        rect(c, 0, 18, CANVAS_SIZE, 18, FG);
        text(c, 1, 19, 14, &lv_font_montserrat_14, LV_TEXT_ALIGN_LEFT, BG, "R");
        text(c, 14, 20, 54, &lv_font_montserrat_12, LV_TEXT_ALIGN_CENTER, BG, "no link");
    }

    rect(c, 0, 40, CANVAS_SIZE, 1, FG);
    text(c, 0, 45, CANVAS_SIZE, &lv_font_montserrat_18, LV_TEXT_ALIGN_CENTER, FG,
         s->usb ? LV_SYMBOL_USB " USB" : LV_SYMBOL_BLUETOOTH " BT");

    rotate(c, buf);
}

/* Takes from *str as many whole words as fit on a line, or cuts a long one */
static void take_line(char *line, size_t size, const char **str, const lv_font_t *font) {
    const char *s = *str;
    size_t fits = 0, words = 0;
    while (s[fits] != '\0' && fits < size - 1 &&
           lv_txt_get_width(s, fits + 1, font, 0, LV_TEXT_FLAG_NONE) <= CANVAS_SIZE) {
        fits++;
        if (s[fits] == ' ' || s[fits] == '\0') {
            words = fits;
        }
    }
    size_t n = words > 0 ? words : fits;
    memcpy(line, s, n);
    line[n] = '\0';
    s += n;
    while (*s == ' ') {
        s++;
    }
    *str = s;
}

static void draw_name(lv_obj_t *c, const char *name) {
    const lv_font_t *font = &lv_font_montserrat_14;
    char first[32], second[32];
    take_line(first, sizeof(first), &name, font);
    if (*name == '\0') {
        text(c, 0, 10, CANVAS_SIZE, font, LV_TEXT_ALIGN_CENTER, FG, first);
        return;
    }
    take_line(second, sizeof(second), &name, font);
    text(c, 0, 2, CANVAS_SIZE, font, LV_TEXT_ALIGN_CENTER, FG, first);
    text(c, 0, 17, CANVAS_SIZE, font, LV_TEXT_ALIGN_CENTER, FG, second);
}

void draw_connection(lv_obj_t *c, lv_color_t *buf, const struct screen_state *s) {
    lv_canvas_fill_bg(c, BG, LV_OPA_COVER);
    rect(c, 0, 0, CANVAS_SIZE, 1, FG);

    if (s->profile_name[0] != '\0') {
        draw_name(c, s->profile_name);
    } else {
        char number[4];
        snprintf(number, sizeof(number), "%u", (unsigned)(s->profile + 1));
        text(c, 0, 4, CANVAS_SIZE, &lv_font_montserrat_26, LV_TEXT_ALIGN_CENTER, FG, number);
    }

    text(c, 0, 33, CANVAS_SIZE, &lv_font_montserrat_12, LV_TEXT_ALIGN_CENTER, FG,
         !s->profile_paired       ? "unpaired"
         : !s->profile_connected ? "waiting"
                                  : "connected");

    /* One pip per Bluetooth profile, the selected one filled */
    for (int i = 0; i < PROFILE_PIPS; i++) {
        int x = 4 + i * 13;
        rect(c, x, 53, 8, 8, FG);
        if (i != s->profile) {
            rect(c, x + 1, 54, 6, 6, BG);
        }
    }

    rotate(c, buf);
}

void draw_layer(lv_obj_t *c, lv_color_t *buf, const struct screen_state *s) {
    lv_canvas_fill_bg(c, BG, LV_OPA_COVER);

    /* Inverted whenever the base layer isn't the active one */
    bool base = s->layer == 0;
    if (base) {
        rect(c, 0, 0, CANVAS_SIZE, 1, FG);
    } else {
        rect(c, 0, 0, CANVAS_SIZE, 24, FG);
    }

    char fallback[12];
    const char *name = s->layer_name;
    if (name == NULL || name[0] == '\0') {
        snprintf(fallback, sizeof(fallback), "Layer %u", (unsigned)s->layer);
        name = fallback;
    }
    text(c, 0, 6, CANVAS_SIZE, &lv_font_montserrat_12, LV_TEXT_ALIGN_CENTER, base ? FG : BG, name);

    rotate(c, buf);
}
