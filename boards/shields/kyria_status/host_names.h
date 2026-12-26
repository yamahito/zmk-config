/* SPDX-License-Identifier: MIT */
#pragma once

#include <zephyr/kernel.h>
#include <zmk/event_manager.h>

struct kyria_host_name_changed {
    uint8_t profile;
};

ZMK_EVENT_DECLARE(kyria_host_name_changed);

/* Name to show for the active Bluetooth profile, or "" if there isn't one. */
void kyria_active_host_name(char *out, size_t len);
