#ifndef CRYPTOGENESIS_EVERDRIVE_LINK_H
#define CRYPTOGENESIS_EVERDRIVE_LINK_H
#include <stdint.h>
/* Genesis main-loop only. One consumer and one small command at a time.
 * Data byte accesses, aligned status word. No ed_init/disk/flush/reset.
 * Vendor hardware path must be present; not an emulator-safe probe. */
int everdrive_try_read(uint8_t *byte);
int everdrive_usb_write(const uint8_t *data,uint16_t length);
#endif
