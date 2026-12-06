// SPDX-License-Identifier: MIT
#include "usb_xfer.h"

#include <limits.h>

UTR_T *xbox_usb_alloc_transfer(UDEV_T *device, EP_INFO_T *endpoint, uint32_t length)
{
    if (length > INT_MAX) {
        return NULL;
    }
    UTR_T *transfer = alloc_utr(device);
    if (!transfer) {
        return NULL;
    }

    if (length) {
        transfer->buff = usbh_alloc_mem((int)length);
        if (!transfer->buff) {
            free_utr(transfer);
            return NULL;
        }
    }
    transfer->ep = endpoint;
    transfer->data_len = length;
    transfer->bIsTransferDone = 1;
    return transfer;
}

int xbox_usb_submit_transfer(UTR_T *transfer)
{
    if (!transfer->bIsTransferDone) {
        return USBH_ERR_OHCI_EP_BUSY;
    }

    transfer->xfer_len = 0;
    transfer->status = USBH_OK;
    transfer->bIsTransferDone = 0;

    int result;
    if (!transfer->ep || transfer->ep == &transfer->udev->ep0) {
        result = transfer->udev->hc_driver->ctrl_xfer(transfer);
    } else if ((transfer->ep->bmAttributes & EP_ATTR_TT_MASK) == EP_ATTR_TT_INT) {
        result = usbh_int_xfer(transfer);
    } else if ((transfer->ep->bmAttributes & EP_ATTR_TT_MASK) == EP_ATTR_TT_BULK) {
        result = usbh_bulk_xfer(transfer);
    } else {
        result = USBH_ERR_INVALID_PARAM;
    }
    if (result != USBH_OK) {
        transfer->bIsTransferDone = 1;
    }
    return result;
}

static void free_transfer(UTR_T *transfer)
{
    if (transfer->buff) {
        usbh_free_mem(transfer->buff, (int)transfer->data_len);
    }
    free_utr(transfer);
}

void xbox_usb_retire_transfer(UTR_T **slot, UTR_T **retired)
{
    UTR_T *transfer = *slot;
    *slot = NULL;
    if (!transfer) {
        return;
    }
    if (transfer->bIsTransferDone) {
        free_transfer(transfer);
    } else {
        // Cancellation schedules the endpoint for removal by the OHCI DPC.
        usbh_quit_utr(transfer);
        transfer->next = *retired;
        *retired = transfer;
    }
}

void xbox_usb_reap_transfers(UTR_T **retired)
{
    while (*retired) {
        UTR_T *transfer = *retired;
        if (transfer->bIsTransferDone) {
            *retired = transfer->next;
            free_transfer(transfer);
        } else {
            retired = &transfer->next;
        }
    }
}
