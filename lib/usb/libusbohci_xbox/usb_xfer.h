// SPDX-License-Identifier: MIT
#ifndef XBDK_USB_XFER_H
#define XBDK_USB_XFER_H

#include <usbh_lib.h>

// Control transfers use a null endpoint and a caller-supplied setup packet.
// Only the USB host thread (or the owner of its lock) may submit or retire requests.
UTR_T *xbox_usb_alloc_transfer(UDEV_T *device, EP_INFO_T *endpoint, uint32_t length);
int xbox_usb_submit_transfer(UTR_T *transfer);
void xbox_usb_retire_transfer(UTR_T **slot, UTR_T **retired);
void xbox_usb_reap_transfers(UTR_T **retired);

#endif
