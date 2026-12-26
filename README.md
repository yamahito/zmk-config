[![.github/workflows/build.yml](https://github.com/yamahito/zmk-config/actions/workflows/build.yml/badge.svg)](https://github.com/yamahito/zmk-config/actions/workflows/build.yml)

## Display

The left half drives a nice!view with a custom status screen (`boards/shields/kyria_status`): both batteries, USB or Bluetooth, the selected device and the active layer.

Devices are shown by the name they give themselves, or by profile number if they don't give one. To choose a name yourself, add a line to `config/kyria.conf`:

```
CONFIG_KYRIA_PROFILE_1_NAME="Work Mac"
```
