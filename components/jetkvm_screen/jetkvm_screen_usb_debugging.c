#include "jetkvm_screen_usb_debugging.h"

#include <stddef.h>

#include "lvgl.h"
#include "ui/screens.h"
#include "ui/ui.h"

#include "jetkvm_screen_controls.h"

static lv_obj_t *s_button;
static bool s_applied, s_enabled, s_active;

static void clicked(lv_event_t *event)
{
    (void)event;
    ui_call_rpc_handler("setUsbDebuggingState",
                        s_enabled ? "{\"enabled\":false}" : "{\"enabled\":true}");
}

void jetkvm_screen_usb_debugging_init(void)
{
    s_button = objects.menu_btn_advanced_usb_emulation;
    lv_obj_move_foreground(s_button);
    lv_obj_remove_flag(s_button, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_SNAPPABLE);
    lv_obj_add_event_cb(s_button, clicked, LV_EVENT_CLICKED, NULL);
}

void jetkvm_screen_usb_debugging_apply(bool enabled, bool active)
{
    if (s_button == NULL || (s_applied && enabled == s_enabled && active == s_active)) {
        return;
    }
    s_applied = true;
    s_enabled = enabled;
    s_active = active;
    jetkvm_screen_controls_toggle(s_button, enabled, enabled != active);
}
