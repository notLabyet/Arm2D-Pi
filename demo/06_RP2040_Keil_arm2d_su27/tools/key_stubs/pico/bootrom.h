/* Host harness only. Never invoke hardware. */
#pragma once
#include <assert.h>
static unsigned usb_boot_requests;
static void reset_usb_boot(unsigned mask,unsigned flags)
{
    assert(!mask && !flags);
    usb_boot_requests++;
}
