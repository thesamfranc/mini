#include "jetkvm_screen_colors.h"
#include "jetkvm_screen_netbird.h"
#include "include/jetkvm_netbird_status.h"

#ifdef JETKVM_NETBIRD
#include "jetkvm_vpn.h"
#include "jetkvm_screen_controls.h"
#endif
#include "assets/vpn_marks.h"
#include "lvgl.h"
#include "ui/screens.h"
#include "ui/styles.h"

static lv_obj_t *row, *value;

static lv_obj_t *container(lv_obj_t *parent, int32_t width)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_size(obj, width, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static void create_row(void)
{
    row = container(objects.home_status_container, LV_PCT(100));
    add_style_flow_row_space_between(row);
    lv_obj_t *indicator = container(row, LV_SIZE_CONTENT);
    add_style_flow_row_start_center(indicator);
    lv_obj_set_style_pad_column(indicator, 3, 0);
    bool tailscale = false;
#ifdef JETKVM_NETBIRD
    tailscale = jetkvm_vpn_mode() == VPN_TAILSCALE || jetkvm_vpn_mode() == VPN_OFF_TAILSCALE;
#endif
    lv_image_set_src(lv_image_create(indicator), tailscale ? &tailscale_mark : &netbird_mark);
    lv_obj_t *name = lv_label_create(indicator);
    add_style_label_font16(name);
    lv_label_set_text_static(name, tailscale ? "Tailscale" : "NetBird");
    value = lv_label_create(row);
    add_style_label_font16(value);
}

void jetkvm_screen_netbird_apply(uint8_t status)
{
    static const struct {
        const char *text;
        uint32_t color;
    } states[] = {
        [JETKVM_NB_HIDDEN] = {NULL, 0},
        [JETKVM_NB_OFFLINE] = {"Offline", SCREEN_DISABLED},
        [JETKVM_NB_CONNECTING] = {"Connecting", SCREEN_WARNING},
        [JETKVM_NB_CONNECTED] = {"Connected", SCREEN_FRESH_ENERGY},
        [JETKVM_NB_ERROR] = {"Error", SCREEN_ERROR},
        [JETKVM_NB_DEGRADED] = {"Degraded", SCREEN_WARNING},
        [JETKVM_VPN_DISCONNECTED] = {"Disconnected", SCREEN_DISABLED},
        [JETKVM_VPN_LOGIN] = {"Needs login", SCREEN_WARNING},
    };
    static uint8_t previous;
    if (status >= sizeof(states) / sizeof(states[0])) status = 0;
    if (status == previous) return;
#ifdef JETKVM_NETBIRD
    jetkvm_screen_vpn_refresh(status);
#endif
    if (!row) create_row();
    if (!status || !previous) {
        lv_obj_set_flex_grow(objects.home_info_container, status ? 1 : 0);
        lv_obj_set_flag(row, LV_OBJ_FLAG_HIDDEN, !status);
    }
    previous = status;
    if (status) {
        lv_label_set_text_static(value, states[status].text);
        lv_obj_set_style_text_color(value, lv_color_hex(states[status].color), 0);
    }
}
