/* SPDX-License-Identifier: MIT */

/*
 * Learns what each paired computer or phone calls itself.
 *
 * Hosts publish a standard GAP "Device Name" characteristic. Shortly after one
 * connects and the link is encrypted, read it, and keep it in flash with the
 * host's address so that the name also shows while the host is away.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <zmk/ble.h>

#include "host_names.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

ZMK_EVENT_IMPL(kyria_host_name_changed);

#define NAME_LEN 32
#define SETTINGS_ROOT "kyria_names"
/* Leaves the host time to finish pairing and its own discovery first */
#define READ_DELAY K_SECONDS(3)

struct host_name {
    bt_addr_le_t addr;
    char name[NAME_LEN];
};

static const char *const overrides[] = {
    CONFIG_KYRIA_PROFILE_1_NAME, CONFIG_KYRIA_PROFILE_2_NAME, CONFIG_KYRIA_PROFILE_3_NAME,
    CONFIG_KYRIA_PROFILE_4_NAME, CONFIG_KYRIA_PROFILE_5_NAME,
};

static struct host_name names[ZMK_BLE_PROFILE_COUNT];
static struct k_spinlock lock;

/* One read at a time */
static struct bt_gatt_read_params read_params;
static struct host_name incoming;
static uint8_t incoming_profile;
static atomic_t reading;
/* Profiles already asked since they connected */
static atomic_t asked;

/* Keeps printable ASCII, which is all the fonts have, and drops the owner:
 * "Tom's MacBook Pro" becomes "MacBook Pro". */
static void tidy(char *out, const uint8_t *in, size_t len) {
    size_t n = 0;
    for (size_t i = 0; i < len && n < NAME_LEN - 1; i++) {
        if (i + 2 < len && in[i] == 0xE2 && in[i + 1] == 0x80 && in[i + 2] == 0x99) {
            out[n++] = '\''; /* a typographic apostrophe */
            i += 2;
        } else if (in[i] == 0) {
            break;
        } else if (in[i] >= 0x20 && in[i] < 0x7F) {
            out[n++] = in[i];
        }
    }
    out[n] = '\0';

    char *owner = strstr(out, "'s ");
    if (owner != NULL && owner[3] != '\0') {
        memmove(out, owner + 3, strlen(owner + 3) + 1);
    }
}

static void read_next(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(read_work, read_next);

static void store(struct k_work *work) {
    struct host_name fresh = incoming;
    uint8_t profile = incoming_profile;
    atomic_clear(&reading);

    if (fresh.name[0] != '\0' && memcmp(&fresh, &names[profile], sizeof(fresh)) != 0) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        names[profile] = fresh;
        k_spin_unlock(&lock, key);

        char path[sizeof(SETTINGS_ROOT) + 4];
        snprintf(path, sizeof(path), SETTINGS_ROOT "/%u", profile);
        int err = settings_save_one(path, &fresh, sizeof(fresh));
        if (err) {
            LOG_WRN("Couldn't save the host name (err %d)", err);
        }
        raise_kyria_host_name_changed((struct kyria_host_name_changed){.profile = profile});
    }

    /* There may be another connected host to ask */
    k_work_reschedule(&read_work, K_MSEC(200));
}
static K_WORK_DEFINE(store_work, store);

static uint8_t on_read(struct bt_conn *conn, uint8_t err, struct bt_gatt_read_params *params,
                       const void *data, uint16_t length) {
    if (!err && data != NULL) {
        tidy(incoming.name, data, length);
        LOG_DBG("Profile %u is \"%s\"", incoming_profile, incoming.name);
    } else {
        LOG_DBG("Profile %u gave no name (err %u)", incoming_profile, err);
    }
    k_work_submit(&store_work);
    return BT_GATT_ITER_STOP;
}

static void ask(struct bt_conn *conn, void *user_data) {
    struct bt_conn_info info;
    /* The other half connects too, but there we are the central */
    if (bt_conn_get_info(conn, &info) || info.role != BT_CONN_ROLE_PERIPHERAL ||
        info.state != BT_CONN_STATE_CONNECTED || bt_conn_get_security(conn) < BT_SECURITY_L2) {
        return;
    }

    int profile = zmk_ble_profile_index(bt_conn_get_dst(conn));
    if (profile < 0 || atomic_test_bit(&asked, profile) || !atomic_cas(&reading, 0, 1)) {
        return;
    }

    atomic_set_bit(&asked, profile);
    memset(&incoming, 0, sizeof(incoming));
    bt_addr_le_copy(&incoming.addr, bt_conn_get_dst(conn));
    incoming_profile = profile;

    static const struct bt_uuid_16 device_name = BT_UUID_INIT_16(BT_UUID_GAP_DEVICE_NAME_VAL);
    read_params = (struct bt_gatt_read_params){
        .func = on_read,
        .handle_count = 0, /* by UUID */
        .by_uuid = {.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE,
                    .end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE,
                    .uuid = &device_name.uuid},
    };

    int err = bt_gatt_read(conn, &read_params);
    if (err) {
        LOG_WRN("Couldn't ask for the host's name (err %d)", err);
        atomic_clear(&reading);
    }
}

static void read_next(struct k_work *work) { bt_conn_foreach(BT_CONN_TYPE_LE, ask, NULL); }

static void on_security(struct bt_conn *conn, bt_security_t level, enum bt_security_err err) {
    if (!err && level >= BT_SECURITY_L2) {
        k_work_reschedule(&read_work, READ_DELAY);
    }
}

static void on_disconnect(struct bt_conn *conn, uint8_t reason) {
    int profile = zmk_ble_profile_index(bt_conn_get_dst(conn));
    if (profile >= 0) {
        atomic_clear_bit(&asked, profile);
    }
}

BT_CONN_CB_DEFINE(kyria_names_conn) = {
    .security_changed = on_security,
    .disconnected = on_disconnect,
};

static int names_set(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg) {
    char *end;
    unsigned long profile = strtoul(key, &end, 10);
    if (end == key || *end != '\0' || profile >= ZMK_BLE_PROFILE_COUNT ||
        len != sizeof(struct host_name)) {
        return -EINVAL;
    }
    ssize_t got = read_cb(cb_arg, &names[profile], sizeof(struct host_name));
    names[profile].name[NAME_LEN - 1] = '\0';
    return got < 0 ? (int)got : 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(kyria_names, SETTINGS_ROOT, NULL, names_set, NULL, NULL);

void kyria_active_host_name(char *out, size_t len) {
    int profile = zmk_ble_active_profile_index();
    out[0] = '\0';

    if (profile < ARRAY_SIZE(overrides) && overrides[profile][0] != '\0') {
        snprintf(out, len, "%s", overrides[profile]);
        return;
    }

    k_spinlock_key_t key = k_spin_lock(&lock);
    /* A profile that was cleared or paired again must not keep the old name */
    if (!zmk_ble_active_profile_is_open() &&
        bt_addr_le_cmp(&names[profile].addr, zmk_ble_active_profile_addr()) == 0) {
        snprintf(out, len, "%s", names[profile].name);
    }
    k_spin_unlock(&lock, key);
}
