// SPDX-License-Identifier: MIT
#ifndef XBDK_USB_BT_BONDS_H
#define XBDK_USB_BT_BONDS_H

#include "btgamepad.h"

#include <stdbool.h>
#include <stdint.h>

enum { BT_ADDRESS_SIZE = 6,
       BT_LINK_KEY_SIZE = 16 };

typedef struct BluetoothBond {
    uint8_t address[BT_ADDRESS_SIZE];
    uint8_t key[BT_LINK_KEY_SIZE];
    char name[XBOX_BT_NAME_CAPACITY];
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t version;
} BluetoothBond;

typedef struct BluetoothBonds {
    char path[64];
    uint32_t generation;
    unsigned count;
    unsigned capacity;
    BluetoothBond *entries;
    bool persistent;
    bool writes_blocked;
} BluetoothBonds;

void bt_bonds_load(BluetoothBonds *bonds, const uint8_t radio_address[BT_ADDRESS_SIZE]);
void bt_bonds_clear(BluetoothBonds *bonds);
const BluetoothBond *bt_bonds_find(const BluetoothBonds *bonds, const uint8_t address[BT_ADDRESS_SIZE]);
bool bt_bonds_save(BluetoothBonds *bonds, const BluetoothBond *bond);
bool bt_bonds_remove(BluetoothBonds *bonds, const uint8_t address[BT_ADDRESS_SIZE]);

#endif
