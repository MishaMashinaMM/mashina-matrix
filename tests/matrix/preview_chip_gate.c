/* SPDX-License-Identifier: GPL-3.0-only
 * Compile against the pinned MASHINA LOADER standard write gate. No hardware
 * access: both FM1 chips must report the same verified 1 MiB geometry.
 */
#include <assert.h>
#include "device_read.h"
int main(void)
{
    assert(ml_device_supported_write(0x856014u, 1048576u));
    assert(ml_device_supported_write(0xb36014u, 1048576u));
    assert(!ml_device_supported_write(0x856014u, 524288u));
    assert(!ml_device_supported_write(0xb36014u, 2097152u));
    assert(!ml_device_supported_write(0xabcdefu, 1048576u));
    return 0;
}
