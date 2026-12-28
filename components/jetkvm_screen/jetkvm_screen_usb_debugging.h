#pragma once

#include <stdbool.h>

/* Call once after ui_init(). */
void jetkvm_screen_usb_debugging_init(void);

/* `enabled`: the stored setting; `active`: the port is connected now. */
void jetkvm_screen_usb_debugging_apply(bool enabled, bool active);
