#pragma once

#include <stdbool.h>
#include "lvgl.h"

void jetkvm_screen_controls_init(void);
void jetkvm_screen_controls_focus(lv_obj_t *selected, bool local_access);
void jetkvm_screen_controls_toggle(lv_obj_t *button, bool enabled, bool pending);
