#include "jetkvm_screen_controls.h"
#include "jetkvm_board_config.h"
#include "jetkvm_screen_access_point.h"
#include "jetkvm_screen_colors.h"
#include "jetkvm_screen_local_access.h"
#include "ui/fonts.h"
#include "ui/screens.h"
#include "ui/styles.h"

#if LV_FONT_MONTSERRAT_16
#define CONTROL_FONT lv_font_montserrat_16
#else
#define CONTROL_FONT lv_font_montserrat_14
#endif

typedef struct {
    lv_obj_t *button;
    const char *name;
    const char *hint;
} control_t;

#ifdef JETKVM_NETBIRD
#include "assets/vpn_marks.h"
#include "jetkvm_vpn.h"
#include "include/jetkvm_netbird_status.h"
#include "ui/ui.h"

static lv_obj_t *vpn_buttons[2];

lv_obj_t *jetkvm_screen_vpn_entry(bool tailscale)
{
    return vpn_buttons[tailscale];
}

static void vpn_clicked(lv_event_t *event)
{
    ui_call_rpc_handler(lv_event_get_target(event) == vpn_buttons[1] ?
                        "toggleTailscale" : "toggleNetBird", NULL);
}

void jetkvm_screen_vpn_refresh(uint8_t status)
{
    if (!vpn_buttons[0]) return;
    for (unsigned i = 0; i < 2; i++) {
        bool selected = jetkvm_vpn_mode() == (i ? VPN_TAILSCALE : VPN_NETBIRD);
        unsigned color = !selected ? SCREEN_TOGGLE_OFF :
                         status == JETKVM_NB_CONNECTED ? SCREEN_FRESH_ENERGY :
                         status == JETKVM_NB_ERROR ? SCREEN_ERROR : SCREEN_WARNING;
        lv_obj_set_style_text_color(lv_obj_get_child(vpn_buttons[i], 0), lv_color_hex(color), 0);
    }
}
#endif

static control_t controls[6 + JETKVM_BOARD_WIFI];
static unsigned count;
static lv_obj_t *caption, *hint, *grid;

static void tile(lv_obj_t *button, const char *symbol, const char *name, const char *help, unsigned color)
{
    controls[count++] = (control_t){button, name, help};
    lv_obj_set_parent(button, grid);
    lv_obj_remove_style_all(button);
    lv_obj_set_width(button, LV_PCT(48));
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(SCREEN_TILE), 0);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_t *icon = lv_obj_get_child(button, 0);
    lv_obj_remove_style_all(icon);
    lv_obj_set_size(icon, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(icon, &CONTROL_FONT, 0);
    lv_obj_set_style_text_color(icon, lv_color_hex(color), 0);
    lv_label_set_text_static(icon, symbol);
    lv_obj_center(icon);
}

void jetkvm_screen_controls_init(void)
{
    lv_obj_t *screen = objects.menu_advanced_screen;
    lv_obj_add_flag(lv_obj_get_child(screen, 0), LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(screen, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(screen, 4, 0);
    lv_obj_t *title = lv_label_create(screen);
    add_style_header_link(title);
    lv_label_set_text_static(title, "Control Center");
    grid = lv_obj_create(screen);
    lv_obj_remove_style_all(grid);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_SPACE_EVENLY);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
#ifdef JETKVM_NETBIRD
    for (unsigned i = 0; i < 2; i++) {
        const char *name = i ? "Tailscale" : "NetBird";
        lv_obj_t *b = vpn_buttons[i] = lv_button_create(grid);
        lv_label_create(b);
        tile(b, "VPN", name, "Hold to toggle + reboot", SCREEN_TOGGLE_OFF);
        lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_CENTER, 12, 0);
        lv_obj_t *mark = lv_image_create(b);
        lv_image_set_src(mark, i ? &tailscale_mark : &netbird_mark);
        lv_obj_align(mark, LV_ALIGN_CENTER, -20, 0);
        lv_obj_add_event_cb(b, vpn_clicked, LV_EVENT_CLICKED, NULL);
    }
    jetkvm_screen_vpn_refresh(0);
#endif
    tile(jetkvm_screen_local_access_entry(), LV_SYMBOL_EYE_OPEN, "Local Access", "Hold 5s to restore", SCREEN_WARNING);
#if JETKVM_BOARD_WIFI
    tile(jetkvm_screen_access_point_entry(), LV_SYMBOL_WIFI, "Hotspot Mode", "Hold to toggle", SCREEN_TOGGLE_OFF);
#endif
    tile(objects.menu_btn_advanced_usb_emulation, LV_SYMBOL_USB, "USB Debugging", "Hold to toggle + reboot", SCREEN_TOGGLE_OFF);
    tile(objects.menu_btn_advanced_reboot, LV_SYMBOL_REFRESH, "Reboot Device", "Hold to restart", SCREEN_ON_PLUM);
    tile(objects.menu_btn_advanced_reset_config, LV_SYMBOL_TRASH, "Reset Config", "Hold 10s to erase", SCREEN_ERROR);
    for (unsigned i = 0; i < count; ++i) {
        lv_obj_t *b = controls[i].button;
        if (b == objects.menu_btn_advanced_usb_emulation || b == jetkvm_screen_access_point_entry()) {
            jetkvm_screen_controls_toggle(b, lv_obj_has_state(b, LV_STATE_USER_3),
                                          lv_obj_has_state(b, LV_STATE_USER_2));
        }
    }
    caption = lv_label_create(screen);
    lv_obj_set_style_text_font(caption, &ui_font_font_book20, 0);
    lv_obj_set_style_text_color(caption, lv_color_hex(0xfffefa), 0);
    hint = lv_label_create(screen);
    lv_obj_set_style_text_font(hint, &ui_font_font_book16, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(SCREEN_PLUM_MUTED), 0);
}

void jetkvm_screen_controls_focus(lv_obj_t *selected, bool local_access)
{
    for (unsigned i = 0; i < count; ++i) {
        control_t *c = &controls[i];
#ifdef JETKVM_NETBIRD
        lv_obj_set_height(c->button, LV_PCT(local_access ? 22 : 29));
#else
        lv_obj_set_height(c->button, LV_PCT(JETKVM_BOARD_WIFI && local_access ? 29 : 45));
#endif
        if (selected == c->button) {
            lv_label_set_text_static(caption, c->name);
            lv_label_set_text_static(hint, lv_obj_has_state(selected, LV_STATE_USER_2)
                                               ? "Use Reboot Device" : c->hint);
        }
    }
}

void jetkvm_screen_controls_toggle(lv_obj_t *button, bool enabled, bool pending)
{
    lv_obj_set_state(button, LV_STATE_USER_2, pending);
    lv_obj_set_state(button, LV_STATE_USER_3, enabled);
    if (!grid) return;
    lv_obj_t *icon = lv_obj_get_child(button, 0);
    lv_obj_set_style_text_color(icon, lv_color_hex(enabled ? SCREEN_FRESH_ENERGY : SCREEN_TOGGLE_OFF), 0);
    lv_obj_set_style_border_width(icon, 2, 0);
    lv_obj_set_style_border_opa(icon, enabled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_side(icon, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(icon, lv_color_hex(SCREEN_FRESH_ENERGY), 0);
    lv_obj_set_style_pad_bottom(icon, 2, 0);
    if (caption && lv_obj_has_state(button, LV_STATE_FOCUSED)) {
        jetkvm_screen_controls_focus(button, !lv_obj_has_flag(jetkvm_screen_local_access_entry(), LV_OBJ_FLAG_HIDDEN));
    }
}
