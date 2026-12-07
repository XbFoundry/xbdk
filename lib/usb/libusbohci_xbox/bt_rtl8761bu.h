// SPDX-License-Identifier: MIT
#ifndef BT_RTL8761BU_H
#define BT_RTL8761BU_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    BT_RTL8761BU_PATCH_READY,
    BT_RTL8761BU_PATCH_MISSING,
    BT_RTL8761BU_PATCH_INVALID,
} BtRtl8761buPatchResult;

// Return the matching ROM patch and optional configuration. The caller frees the buffer.
BtRtl8761buPatchResult bt_rtl8761bu_read_patch(uint8_t rom, uint8_t **data, size_t *size);

#endif
