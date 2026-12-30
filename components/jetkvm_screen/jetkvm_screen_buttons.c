#include "jetkvm_screen_colors.h"
#include "jetkvm_screen_buttons.h"

#if CONFIG_JETKVM_SCREEN_BUTTONS

#include <string.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "lvgl.h"

#include "jetkvm_board_config.h"
#include "jetkvm_screen_button.h"
#include "jetkvm_screen_home_address.h"
#include "jetkvm_screen_orientation.h"
#include "jetkvm_screen_controls.h"
#include "jetkvm_screen_access_point.h"
#include "jetkvm_screen_local_access.h"
#include "local_display_settings.h"
#include "ui/actions.h"
#include "ui/fonts.h"
#include "ui/screens.h"
#include "ui/ui.h"
#include "ui/vars.h"

/*
 * Adapts the generated screens, their existing widgets and action callbacks
 * to the two push buttons beside the panel's native right edge.
 *
 * The badges follow the physical buttons as the screen turns. Icons stay
 * upright. The button at the top or on the left as the reader sees
 * the screen is Back (Control Center on the home screen); the other is Down or Scroll
 * on a tap, and a 700 ms hold accepts the highlighted entry or the Set up
 * Wi-Fi confirmation (jetkvm_screen_button_role()). Reboot Device and USB
 * Debugging (which stores the other setting and restarts) act on that hold
 * and Reset Config on a 10 s hold, without their generated confirmation
 * screens. A hold counts only while every sample reads the
 * button pressed and the pin does not change level. On the page of Wi-Fi
 * setup started from the menu, only a held Back button acts: it ends setup.
 * On the home screen of a running access point, holding Down opens the QR
 * code of the access point (jetkvm_screen_access_point.c), and there only the
 * Back button acts: it closes the code.
 *
 * Every press restarts the display's dim and off timers and brings the
 * backlight back to its set brightness. A press while the timers hold the
 * backlight at 0 only wakes the display: neither its hold nor its release
 * acts. A press on a dimmed display acts as usual.
 */

static const char *TAG = "screen_buttons";

/* Roles, as jetkvm_screen_button_role_t: BUTTON_TOP is Back and
 * BUTTON_BOTTOM is Down. s_buttons is indexed by button, SW3 first. */
#define BUTTON_TOP JETKVM_SCREEN_ROLE_BACK
#define BUTTON_BOTTOM JETKVM_SCREEN_ROLE_DOWN
#define BUTTON_COUNT 2U
/* A tap must not flash the hold bar; show it only once a press lasts this long. */
#define BUTTON_HOLD_SHOW_MS 200U

#define STRIP_WIDTH 26
#define EDGE_PAD 12
#define STRIP_CLEAR (STRIP_WIDTH + 8)
#define TRACK_WIDTH 16
#define PILLAR_RADIUS 10
#define BADGE_HEIGHT 32
#define PAIRED_HEIGHT 40
#define HOME_LOGO_MARK_WIDTH 32
#define COLOR_STRIP SCREEN_TILE
#define COLOR_DIM SCREEN_PLUM_MUTED
#define COLOR_ACTIVE SCREEN_PLUM_INK
#define COLOR_TRACK SCREEN_ENERGY_PLUM

#if LV_FONT_MONTSERRAT_16
#define ICON_FONT lv_font_montserrat_16
#else
#define ICON_FONT lv_font_montserrat_14
#endif

typedef struct {
    gpio_num_t pin;
    jetkvm_screen_button_t state;
} button_state_t;

/* SW3 sits above SW2 beside the panel. */
static button_state_t s_buttons[BUTTON_COUNT] = {
    {.pin = (gpio_num_t)JETKVM_BUTTON_SW3_PIN},
    {.pin = (gpio_num_t)JETKVM_BUTTON_SW2_PIN},
};
static TaskHandle_t s_task;
static uint32_t s_notify_bits;
/* One bit per button: its pin changed level since the last poll. */
static uint32_t s_changed;

static lv_obj_t *strip, *top_icon, *bottom_icon, *hold_hint, *track, *fill;
static lv_obj_t *sliders, *top_badge, *bottom_badge, *gear, *qr_mark;
static lv_obj_t *screens[12];
/* The clockwise turn of the picture on the panel. */
static uint16_t s_degrees;
/* The hold bar serves SW2 (else SW3) and shows this many pixels. */
static bool track_bottom;
static int fill_width;
static lv_obj_t *items[8];
/* A confirmation button accepted with the menu hold (CLICKED) instead of
 * its own countdown. */
static lv_obj_t *hold_accept;
static unsigned selection, item_count;
/* The role of the held button, and the button (index into s_buttons). */
static int pressed = -1;
static unsigned pressed_button;
static bool press_used;
static bool s_wifi_setup, s_wifi_setup_stoppable;
static bool s_local_access;
static bool s_access_point;
/* The strip as changed() drew it last: for the QR code or not. */
static bool s_qr_strip;

/* The no-network screen while Wi-Fi setup from the menu runs. */
static bool wifi_setup_page(void)
{
    return s_wifi_setup && lv_screen_active() == objects.no_network_screen;
}

static bool wifi_setup_hold(void)
{
    return pressed == BUTTON_TOP && s_wifi_setup_stoppable && wifi_setup_page();
}

static bool qr_view(void)
{
    return lv_screen_active() == objects.home_screen && jetkvm_screen_access_point_qr_shown();
}

static bool home(void)
{
    lv_obj_t *screen = lv_screen_active();
    return !wifi_setup_page() && !qr_view() &&
           (screen == objects.home_screen || screen == objects.no_network_screen);
}

static bool qr_offer(void)
{
    return s_access_point && home() && lv_screen_active() == objects.home_screen;
}

static lv_obj_t *plain(lv_obj_t *parent, int x, int y, int w, int h, unsigned color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

/* Moves `obj` to where the strip rectangle (u, s, w, h) lands on the canvas:
 * turned with the panel, or `upright` (w x h, centred on that place). */
static void place(lv_obj_t *obj, int u, int s, int w, int h, bool upright)
{
    jetkvm_screen_rect_t r = upright ? jetkvm_screen_pillar_upright(s_degrees, u, s, w, h)
                                     : jetkvm_screen_pillar_rect(s_degrees, u, s, w, h);
    lv_obj_set_pos(obj, r.x, r.y);
    lv_obj_set_size(obj, r.w, r.h);
}

static lv_obj_t *icon(const lv_font_t *font, unsigned color)
{
    lv_obj_t *obj = lv_label_create(strip);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(obj, "");
    return obj;
}

static lv_obj_t *badge(void)
{
    lv_obj_t *obj = plain(strip, 0, 0, 1, 1, SCREEN_ENERGY_PLUM);
    lv_obj_set_style_radius(obj, PILLAR_RADIUS, 0);
    return obj;
}

static void pillar_init(void)
{
    top_badge = badge();
    bottom_badge = badge();
    sliders = plain(strip, 0, 0, 16, 16, 0);
    lv_obj_set_style_bg_opa(sliders, LV_OPA_TRANSP, 0);
    for (int i = 0; i < 2; ++i) {
        lv_obj_t *bar = plain(sliders, 0, 3 + i * 8, 16, 2, SCREEN_ON_PLUM);
        lv_obj_set_style_radius(bar, 1, 0);
        lv_obj_t *knob = plain(sliders, 2 + i * 6, 1 + i * 8, 6, 6, SCREEN_FRESH_ENERGY);
        lv_obj_set_style_radius(knob, LV_RADIUS_CIRCLE, 0);
    }
    gear = icon(&ICON_FONT, SCREEN_ON_PLUM);
    lv_label_set_text_static(gear, LV_SYMBOL_SETTINGS);
    qr_mark = icon(&lv_font_montserrat_14, SCREEN_FRESH_ENERGY);
    lv_label_set_text_static(qr_mark, "QR");
    top_icon = icon(&ICON_FONT, SCREEN_ON_PLUM);
    bottom_icon = icon(&ICON_FONT, SCREEN_ON_PLUM);
    hold_hint = icon(&lv_font_montserrat_14, COLOR_DIM);
    lv_label_set_text_static(hold_hint, LV_SYMBOL_OK);
}

static int bottom_height(void)
{
    return item_count || qr_offer() ? PAIRED_HEIGHT : BADGE_HEIGHT;
}

/* Keep the tap action first in reading order when the button roles swap. */
static int along_edge(int offset)
{
    return jetkvm_screen_button_role(s_degrees, JETKVM_SCREEN_BUTTON_SW3) == BUTTON_TOP ? offset : -offset;
}

static void place_icon(lv_obj_t *label, int center)
{
    int height = lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN));
    place(label, 0, center - height / 2, STRIP_WIDTH, height, true);
}

static void layout_badges(void)
{
    int top = jetkvm_screen_button_row(s_degrees, BUTTON_TOP);
    int bottom = jetkvm_screen_button_row(s_degrees, BUTTON_BOTTOM);
    int height = bottom_height();
    int pair_center = bottom;
    if (qr_offer() && (s_degrees == 90 || s_degrees == 270)) {
        pair_center -= along_edge(2);
    }
    int tap = pair_center - along_edge(height == PAIRED_HEIGHT ? 9 : 0);
    int hold = pair_center + along_edge(9);
    place(top_badge, 0, top - BADGE_HEIGHT / 2, STRIP_WIDTH + PILLAR_RADIUS, BADGE_HEIGHT, false);
    place(bottom_badge, 0, bottom - height / 2, STRIP_WIDTH + PILLAR_RADIUS, height, false);
    place(sliders, 5, top - 8, 16, 16, true);
    place_icon(top_icon, top);
    place_icon(bottom_icon, tap);
    place_icon(gear, tap);
    place_icon(hold_hint, hold);
    place_icon(qr_mark, hold);
}

/* Places the hold bar between badges beside the held button with `fill_width`
 * filled from its inner end toward the button. */
static void place_track(void)
{
    int u = (STRIP_WIDTH - TRACK_WIDTH) / 2;
    int center = jetkvm_screen_button_row(s_degrees, track_bottom ? BUTTON_BOTTOM : BUTTON_TOP);
    int height = track_bottom ? bottom_height() : BADGE_HEIGHT;
    int offset = height / 2 + 3;
    int s = center + along_edge(track_bottom ? -offset : offset) - 1;
    jetkvm_screen_rect_t bar = jetkvm_screen_pillar_rect(s_degrees, u, s, TRACK_WIDTH, 3);
    jetkvm_screen_rect_t done = jetkvm_screen_pillar_rect(s_degrees, u, s, fill_width, 3);
    lv_obj_set_pos(track, bar.x, bar.y);
    lv_obj_set_size(track, bar.w, bar.h);
    lv_obj_set_pos(fill, done.x - bar.x, done.y - bar.y);
    lv_obj_set_size(fill, done.w, done.h);
}

static void layout(void)
{
    layout_badges();
    place_track();
    jetkvm_screen_edge_t edge = jetkvm_screen_pillar_edge(s_degrees);
    for (unsigned i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        lv_obj_set_style_pad_left(screens[i], edge == JETKVM_SCREEN_EDGE_LEFT ? STRIP_CLEAR : EDGE_PAD, 0);
        lv_obj_set_style_pad_right(screens[i], edge == JETKVM_SCREEN_EDGE_RIGHT ? STRIP_CLEAR : EDGE_PAD, 0);
        lv_obj_set_style_pad_top(screens[i], edge == JETKVM_SCREEN_EDGE_TOP ? STRIP_CLEAR : EDGE_PAD, 0);
        lv_obj_set_style_pad_bottom(screens[i], edge == JETKVM_SCREEN_EDGE_BOTTOM ? STRIP_CLEAR : EDGE_PAD, 0);
    }
    /* With the strip on the right, the home header ends above the first badge, so
     * the header and its cloud status run to the right EDGE_PAD. The rows
     * below it keep clear of the pillar. */
    lv_obj_t *home_rows[] = {objects.home_info_container, objects.divider,
                             objects.home_status_container, jetkvm_screen_access_point_qr_area()};
    for (unsigned i = 0; i < sizeof(home_rows) / sizeof(home_rows[0]); i++) {
        if (home_rows[i] != NULL) {
            lv_obj_set_style_margin_right(
                home_rows[i], edge == JETKVM_SCREEN_EDGE_RIGHT ? STRIP_CLEAR - EDGE_PAD : 0, 0);
        }
    }
    if (edge == JETKVM_SCREEN_EDGE_RIGHT) {
        lv_obj_set_style_pad_right(objects.home_screen, EDGE_PAD, 0);
    }
    /* With the strip on the left, the home header has 194 px: the logo, the
     * cloud icon and "N active" need 209, so the logo shows its mark without
     * the word. The generated logo is drawn up to 174 px past its own box,
     * so the cropped state draws it inside the box. */
    lv_obj_t *logo = objects.home_header_logo;
    lv_image_set_inner_align(logo, LV_IMAGE_ALIGN_LEFT_MID);
    lv_obj_set_style_transform_width(logo, 0, LV_STATE_USER_1);
    lv_obj_set_style_transform_height(logo, 0, LV_STATE_USER_1);
    if (edge == JETKVM_SCREEN_EDGE_LEFT) {
        lv_obj_set_width(logo, HOME_LOGO_MARK_WIDTH);
        lv_obj_add_state(logo, LV_STATE_USER_1);
    } else {
        lv_obj_set_width(logo, LV_SIZE_CONTENT);
        lv_obj_remove_state(logo, LV_STATE_USER_1);
    }
    /* The address line is 22 px narrower beside a vertical strip. */
    jetkvm_screen_home_address_fit();
}

static void focus(void)
{
    for (unsigned i = 0; i < item_count; i++) {
        if (i == selection) {
            lv_obj_add_state(items[i], LV_STATE_FOCUSED);
        } else {
            lv_obj_remove_state(items[i], LV_STATE_FOCUSED);
        }
    }
    if (lv_screen_active() == objects.menu_advanced_screen) {
        jetkvm_screen_controls_focus(items[selection], s_local_access);
    } else if (item_count) {
        lv_obj_scroll_to_view_recursive(items[selection], LV_ANIM_OFF);
    }
}

static void changed(lv_event_t *event)
{
    (void)event;
    lv_obj_t *screen = lv_screen_active();
    item_count = selection = 0;
    hold_accept = NULL;
    s_qr_strip = qr_view();
    if (screen == objects.menu_screen) {
        items[item_count++] = objects.menu_btn_status;
#if JETKVM_BOARD_WIFI
        items[item_count++] = objects.menu_btn_network;
#endif
        items[item_count++] = objects.menu_btn_about;
    } else if (screen == objects.menu_advanced_screen) {
#ifdef JETKVM_NETBIRD
        items[item_count++] = jetkvm_screen_vpn_entry(false);
        items[item_count++] = jetkvm_screen_vpn_entry(true);
#endif
        if (s_local_access) {
            items[item_count++] = jetkvm_screen_local_access_entry();
        }
#if JETKVM_BOARD_WIFI
        items[item_count++] = jetkvm_screen_access_point_entry();
#endif
        items[item_count++] = objects.menu_btn_advanced_usb_emulation;
        items[item_count++] = objects.menu_btn_advanced_reboot;
        items[item_count++] = objects.menu_btn_advanced_reset_config;
    } else if (screen == objects.switch_dhcp_client_screen) {
        /* The Set up Wi-Fi confirmation on the Wi-Fi board. */
        hold_accept = objects.obj2;
    }
    bool shortcuts = home();
    lv_label_set_text_static(top_icon, wifi_setup_page() ? LV_SYMBOL_CLOSE : LV_SYMBOL_LEFT);
    lv_label_set_text_static(bottom_icon, hold_accept ? LV_SYMBOL_OK : LV_SYMBOL_DOWN);
    lv_obj_add_flag(track, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(top_badge, lv_color_hex(SCREEN_ENERGY_PLUM), 0);
    lv_obj_set_style_bg_color(bottom_badge, lv_color_hex(SCREEN_ENERGY_PLUM), 0);
    lv_obj_set_flag(top_badge, LV_OBJ_FLAG_HIDDEN, wifi_setup_page() && !s_wifi_setup_stoppable);
    lv_obj_set_flag(bottom_badge, LV_OBJ_FLAG_HIDDEN, wifi_setup_page() || qr_view());
    lv_obj_set_flag(sliders, LV_OBJ_FLAG_HIDDEN, !shortcuts);
    lv_obj_set_flag(gear, LV_OBJ_FLAG_HIDDEN, !shortcuts);
    lv_obj_set_flag(top_icon, LV_OBJ_FLAG_HIDDEN, shortcuts || (wifi_setup_page() && !s_wifi_setup_stoppable));
    lv_obj_set_flag(bottom_icon, LV_OBJ_FLAG_HIDDEN, shortcuts || wifi_setup_page() || qr_view());
    lv_obj_set_flag(hold_hint, LV_OBJ_FLAG_HIDDEN, !item_count);
    lv_obj_set_flag(qr_mark, LV_OBJ_FLAG_HIDDEN, !qr_offer());
    layout_badges();
    if (screen == objects.boot_screen || screen == objects.rebooting_screen) {
        lv_obj_add_flag(strip, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(strip, LV_OBJ_FLAG_HIDDEN);
    }
    focus();
}

static void no_grow(lv_obj_t *button)
{
    /* Synthetic PRESSED events put the row in the pressed state, where the
     * theme's grow transform pushes it past its container and the clipped
     * corners read as a square box. Keep the pressed size unchanged. */
    lv_obj_set_style_transform_width(button, 0, LV_STATE_PRESSED);
    lv_obj_set_style_transform_height(button, 0, LV_STATE_PRESSED);
}

static void menu_style(lv_obj_t **buttons, unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        no_grow(buttons[i]);
        /* Use an inner border because the container clips focus outlines. */
        lv_obj_set_style_bg_color(buttons[i], lv_color_hex(SCREEN_ENERGY_PLUM), LV_STATE_FOCUSED);
        lv_obj_set_style_outline_width(buttons[i], 0, LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(buttons[i], lv_color_hex(SCREEN_PLUM_INK), LV_STATE_FOCUSED);
        lv_obj_set_style_border_opa(buttons[i], LV_OPA_COVER, LV_STATE_FOCUSED);
        lv_obj_set_style_border_width(buttons[i], 1, LV_STATE_FOCUSED);
    }
}

static void hide_back_button(lv_obj_t *header)
{
    /* The generated header is a flex row of a back button and the title;
     * without the touch target the title takes the row's start. */
    lv_obj_t *button = lv_obj_get_child(header, 0);
    if (button != NULL) {
        lv_obj_add_flag(button, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
}

static void buttons_fit(void)
{
    lv_obj_t *all[] = {objects.boot_screen, objects.no_network_screen, objects.home_screen,
        objects.menu_screen, objects.menu_advanced_screen, objects.menu_network_screen,
        objects.about_screen, objects.status_screen, objects.reset_config_screen,
        objects.reboot_screen, objects.rebooting_screen, objects.switch_dhcp_client_screen,
    };
    _Static_assert(sizeof(all) == sizeof(screens), "screens holds every screen");
    for (unsigned i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        screens[i] = all[i];
        lv_obj_set_size(screens[i], 240, 240);
        lv_obj_add_event_cb(screens[i], changed, LV_EVENT_SCREEN_LOADED, NULL);
    }
    lv_obj_add_flag(objects.menu_btn_advanced, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(objects.menu_btn_status, 0);
    lv_obj_move_foreground(objects.menu_btn_about);
    jetkvm_screen_controls_init();
    lv_obj_t *main_items[] = {objects.menu_btn_status, objects.menu_btn_network, objects.menu_btn_about};
    lv_obj_t *advanced_items[] = {
#ifdef JETKVM_NETBIRD
                                  jetkvm_screen_vpn_entry(false),
                                  jetkvm_screen_vpn_entry(true),
#endif
                                  jetkvm_screen_local_access_entry(),
#if JETKVM_BOARD_WIFI
                                  jetkvm_screen_access_point_entry(),
#endif
                                  objects.menu_btn_advanced_reboot,
                                  objects.menu_btn_advanced_reset_config,
                                  objects.menu_btn_advanced_usb_emulation};
    menu_style(main_items, sizeof(main_items) / sizeof(main_items[0]));
    menu_style(advanced_items, sizeof(advanced_items) / sizeof(advanced_items[0]));
    /* The Mini has one DHCP client, so the RV1106's client switch is hidden. */
    lv_obj_add_flag(objects.menu_btn_dhcp_client, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *headers[] = {objects.menu_header_container, objects.menu_header_container_1,
        objects.menu_header_container_2, objects.about_header_container,
        objects.status_header_container, objects.reset_config_header, objects.reboot_header,
        objects.dhcp_client_header};
    for (unsigned i = 0; i < sizeof(headers) / sizeof(headers[0]); i++) {
        hide_back_button(headers[i]);
    }

    strip = plain(lv_layer_top(), 0, 0, 240, 240, COLOR_STRIP);
    lv_obj_set_style_bg_opa(strip, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(strip, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    pillar_init();
    track = plain(strip, 0, 0, 1, 1, COLOR_TRACK);
    fill = plain(track, 0, 0, 1, 1, COLOR_ACTIVE);
    track_bottom = true;
    fill_width = 2;
    layout();
    changed(NULL);
}

static void badge_feedback(unsigned side, bool active)
{
    lv_obj_set_style_bg_color(side == BUTTON_TOP ? top_badge : bottom_badge,
                              lv_color_hex(active ? SCREEN_PLUM_PRESSED : SCREEN_ENERGY_PLUM), 0);
}

static void buttons_press(unsigned side, unsigned button)
{
    if (pressed >= 0 || side > 1) {
        return;
    }
    pressed = (int)side;
    pressed_button = button;
    local_display_state_t display;
    /* A press that lights a dark display counts as one that has already acted. */
    press_used = local_display_state(&display) && display.dark;
    local_display_wake();
    badge_feedback(side, true);
    track_bottom = side == BUTTON_BOTTOM;
    fill_width = 2;
    place_track();
}

static void back(void)
{
    if (lv_screen_active() == objects.menu_screen || lv_screen_active() == objects.menu_advanced_screen) {
        loadScreen(strcmp(get_var_main_screen(), "home_screen") == 0
                       ? SCREEN_ID_HOME_SCREEN
                       : SCREEN_ID_NO_NETWORK_SCREEN);
    } else {
        action_switch_to_menu(NULL);
    }
}

/* Reset Config erases the settings, so it needs a hold that a glitch on the
 * pin cannot produce. */
static uint32_t hold_ms(void)
{
    lv_obj_t *target = item_count ? items[selection] : NULL;
    return target == objects.menu_btn_advanced_reset_config ? JETKVM_SCREEN_BUTTON_RESET_HOLD_MS
           : target != NULL && target == jetkvm_screen_local_access_entry()
               ? JETKVM_SCREEN_BUTTON_LOCAL_ACCESS_HOLD_MS
               : JETKVM_SCREEN_BUTTON_ACCEPT_HOLD_MS;
}

static void buttons_tick(void)
{
    if (pressed < 0 || press_used) {
        return;
    }
    uint32_t elapsed = jetkvm_screen_button_held_ms(&s_buttons[pressed_button].state);
    uint32_t needed = hold_ms();
    if ((pressed == BUTTON_BOTTOM && (item_count || hold_accept || qr_offer())) || wifi_setup_hold()) {
        if (elapsed >= BUTTON_HOLD_SHOW_MS) {
            fill_width = elapsed < needed ? (int)(TRACK_WIDTH * elapsed / needed) : TRACK_WIDTH;
            place_track();
            lv_obj_remove_flag(track, LV_OBJ_FLAG_HIDDEN);
        } else {
            /* A released sample or a sampling gap restarted the hold. */
            lv_obj_add_flag(track, LV_OBJ_FLAG_HIDDEN);
        }
        if (elapsed >= needed) {
            press_used = true;
            if (wifi_setup_hold()) {
                /* The icon stays until the state reports that setup ended. */
                ui_call_rpc_handler("stopWifiSetup", NULL);
                return;
            }
            if (qr_offer()) {
                jetkvm_screen_access_point_qr_show(true);
                changed(NULL);
                return;
            }
            if (hold_accept != NULL) {
                lv_obj_send_event(hold_accept, LV_EVENT_CLICKED, NULL);
                return;
            }
            lv_obj_t *target = items[selection];
            /* The hold is the confirmation: run the maintenance action the
             * generated confirmation screen would run after its countdown. */
            if (target == objects.menu_btn_advanced_reboot) {
                ui_call_rpc_handler("reboot", NULL);
                return;
            }
            if (target == objects.menu_btn_advanced_reset_config) {
                ui_call_rpc_handler("resetConfig", NULL);
                return;
            }
            /* The generated menu callbacks listen for PRESSED or CLICKED. */
            lv_obj_send_event(target, LV_EVENT_PRESSED, NULL);
            lv_obj_send_event(target, LV_EVENT_RELEASED, NULL);
            lv_obj_send_event(target, LV_EVENT_CLICKED, NULL);
        }
    }
}

static void buttons_release(void)
{
    if (pressed < 0) {
        return;
    }
    int side = pressed;
    pressed = -1;
    badge_feedback(side, false);
    lv_obj_add_flag(track, LV_OBJ_FLAG_HIDDEN);
    if (press_used) {
        /* The hold has acted or the press lit a dark display; the release
         * is not a tap. */
        return;
    }
    if (wifi_setup_page() || (side == BUTTON_BOTTOM && hold_accept != NULL)) {
        /* A tap must not end setup while the user types on the phone, nor
         * accept a confirmation. */
        return;
    }
    if (home()) {
        if (side == BUTTON_TOP) action_switch_to_advanced_menu(NULL);
        else action_switch_to_menu(NULL);
    } else if (qr_view()) {
        if (side == BUTTON_TOP) {
            jetkvm_screen_access_point_qr_show(false);
            changed(NULL);
        }
    } else if (side == BUTTON_TOP) {
        back();
    } else if (item_count) {
        selection = (selection + 1) % item_count;
        focus();
    } else {
        lv_obj_t *screen = lv_screen_active();
        lv_obj_t *list = screen == objects.about_screen ? objects.about_items_container
                         : objects.status_items_container;
        if (lv_obj_get_scroll_bottom(list) <= 0) {
            lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);
        } else {
            lv_obj_scroll_by(list, 0, -60, LV_ANIM_OFF);
        }
    }
}

/* The HDMI preview covers the UI, so a press there only wakes the display.
 * A press that started on the UI counts as used, so neither its hold nor its
 * release acts on the UI, also when the preview ends while it is held. */
static void buttons_preview_edge(unsigned button, jetkvm_screen_button_edge_t edge)
{
    if (pressed >= 0) {
        press_used = true;
    }
    if (edge == JETKVM_SCREEN_BUTTON_PRESSED) {
        local_display_wake();
    } else if (edge == JETKVM_SCREEN_BUTTON_RELEASED && pressed >= 0 && pressed_button == button) {
        buttons_release();
    }
}

static void IRAM_ATTR button_isr(void *arg)
{
    __atomic_fetch_or(&s_changed, 1U << (uintptr_t)arg, __ATOMIC_RELAXED);
    BaseType_t woken = pdFALSE;
    if (s_task != NULL) {
        xTaskNotifyFromISR(s_task, s_notify_bits, eSetBits, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

void jetkvm_screen_buttons_init(TaskHandle_t task, uint32_t notify_bits)
{
    if (strip != NULL) {
        return;
    }
    s_task = task;
    s_notify_bits = notify_bits;
    buttons_fit();

    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << JETKVM_BUTTON_SW2_PIN) | (1ULL << JETKVM_BUTTON_SW3_PIN),
        .mode = GPIO_MODE_INPUT,
        /* Both buttons carry an external 10 kOhm pull-up to ESP_3V3. */
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&config));
    esp_err_t error = gpio_install_isr_service(0);
    if (error != ESP_OK && error != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(error);
    }
    for (unsigned i = 0; i < BUTTON_COUNT; i++) {
        jetkvm_screen_button_init(&s_buttons[i].state, gpio_get_level(s_buttons[i].pin) == 0,
                                  lv_tick_get());
        ESP_ERROR_CHECK(gpio_isr_handler_add(s_buttons[i].pin, button_isr, (void *)(uintptr_t)i));
    }
    ESP_LOGI(TAG, "SW3=GPIO%d top, SW2=GPIO%d bottom drive the local UI",
             JETKVM_BUTTON_SW3_PIN, JETKVM_BUTTON_SW2_PIN);
}

void jetkvm_screen_buttons_set_rotation(uint16_t degrees)
{
    if (degrees == s_degrees) {
        return;
    }
    s_degrees = degrees;
    if (strip != NULL) {
        layout();
    }
}

void jetkvm_screen_buttons_set_wifi_setup(bool active, bool stoppable)
{
    if (strip == NULL || (active == s_wifi_setup && stoppable == s_wifi_setup_stoppable)) {
        return;
    }
    s_wifi_setup = active;
    s_wifi_setup_stoppable = stoppable;
    changed(NULL);
}

void jetkvm_screen_buttons_set_local_access(bool shown)
{
    if (shown == s_local_access) {
        return;
    }
    s_local_access = shown;
    if (strip != NULL) {
        /* The entries moved under a held button. That hold must not act on
         * the entry that took its place, such as USB Debugging, and its
         * release is not a tap. */
        if (pressed >= 0) {
            press_used = true;
            lv_obj_add_flag(track, LV_OBJ_FLAG_HIDDEN);
        }
        changed(NULL);
    }
}

void jetkvm_screen_buttons_set_access_point(bool runs)
{
    if (runs == s_access_point && qr_view() == s_qr_strip) {
        return;
    }
    if (pressed >= 0) press_used = true;
    s_access_point = runs;
    if (strip != NULL) {
        changed(NULL);
    }
}

bool jetkvm_screen_buttons_poll(bool preview)
{
    bool busy = false;
    uint32_t changed = __atomic_exchange_n(&s_changed, 0, __ATOMIC_RELAXED);
    for (unsigned i = 0; i < BUTTON_COUNT; i++) {
        jetkvm_screen_button_t *button = &s_buttons[i].state;
        jetkvm_screen_button_edge_t edge = jetkvm_screen_button_sample(
            button, gpio_get_level(s_buttons[i].pin) == 0, (changed >> i) & 1U, lv_tick_get());
        if (preview) {
            buttons_preview_edge(i, edge);
        } else if (edge == JETKVM_SCREEN_BUTTON_PRESSED) {
            /* The role is fixed for the whole press, even if the picture turns. */
            buttons_press(jetkvm_screen_button_role(
                              s_degrees, i == 0 ? JETKVM_SCREEN_BUTTON_SW3 : JETKVM_SCREEN_BUTTON_SW2),
                          i);
        } else if (edge == JETKVM_SCREEN_BUTTON_RELEASED && pressed >= 0 && pressed_button == i) {
            buttons_release();
        }
        if (button->stable_pressed != button->raw_pressed || button->stable_pressed) {
            busy = true;
        }
    }
    if (!preview) {
        buttons_tick();
    }
    return busy;
}

#endif /* CONFIG_JETKVM_SCREEN_BUTTONS */
