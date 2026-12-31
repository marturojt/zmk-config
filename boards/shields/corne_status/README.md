# corne_status

Central nice!view based on [ZMK](https://github.com/zmkfirmware/zmk/tree/603bc3c75759ae59ead26d7e772f91157833a2e8/app/boards/shields/nice_view) (MIT). See the [layout and test plan](../../../README.md).

The settings commit and BLE events restore only the WIN layer. Keep layer IDs synchronized with config/corne.keymap. ADJ + Tab holds the BT_GUARD layer. Both layer releases cancel the timer. Do not assign BT_CLR directly. Test guard.h with tests/guard.c. Verify the native caps_word device flag layout when upgrading ZMK.
