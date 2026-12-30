#include "jetkvm_screen_colors.h"
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <lvgl.h>

#include "host_ui.h"
#include "jetkvm_screen_buttons.h"
#include "jetkvm_screen_orientation.h"
#include "jetkvm_screen_fit.h"
#include "jetkvm_screen_home_address.h"
#include "regulatory.h"
#include "jetkvm_screen_access_point.h"
#include "jetkvm_screen_local_access.h"
#include "jetkvm_screen_usb_debugging.h"
#include "jetkvm_screen_netbird.h"
#include "include/jetkvm_netbird_status.h"
#include "fonts.h"
#include "screens.h"
#include "ui.h"
#include "vars.h"

#define PANEL_WIDTH JETKVM_SCREEN_PANEL_LANDSCAPE_WIDTH
#define PANEL_HEIGHT JETKVM_SCREEN_PANEL_LANDSCAPE_HEIGHT
/* The bottom button at 0 degrees: Down, and Scroll on a page of text. */
#define BUTTON_DOWN 1U

static void set_representative_text(void)
{
    jetkvm_screen_home_address_set("192.168.0.105");
    (void)host_ui_wifi_row("JetKVM-Lab-5G", SCREEN_FRESH_ENERGY);
    lv_label_set_text(objects.usb_status_label, "Connected");
    lv_label_set_text(objects.hdmi_status_label, "Connected");
    lv_label_set_text(lv_obj_get_child(objects.system_version_container, 0), "Hardware");
    lv_label_set_text(lv_obj_get_child(objects.app_version_container, 0), "Firmware");
    lv_label_set_text(lv_obj_get_child(objects.cpu_serial_container, 0), "Device ID");
    lv_label_set_text(lv_obj_get_child(objects.golang_version_container, 0), "ESP-IDF");
    lv_label_set_text(lv_obj_get_child(objects.kernel_version_container, 0), "FreeRTOS");
    lv_label_set_text(objects.system_version, "ESP32-P4");
    lv_label_set_text(objects.golang_version, "6.0.2");
    lv_label_set_text(objects.app_version, "kvm-mini local render");
    lv_label_set_text(objects.build_branch, "main");
    lv_label_set_text(objects.build_date, "2026-09-04");
    lv_label_set_text(objects.kernel_version, "11.1.0");
    lv_label_set_text(objects.cpu_serial, "80:F1:B2:D6:31:D9");
    lv_label_set_text(objects.device_id, "kvm-mini-p4");
    lv_label_set_text(objects.app_version_1, "Not configured");
    lv_label_set_text(objects.cloud_domain, "app.jetkvm.com");
    lv_label_set_text(objects.cloud_status_label, "1 active");
#if JETKVM_BOARD_WIFI
    /* The Network entry is Set up Wi-Fi on the Wi-Fi board. */
    lv_label_set_text(lv_obj_get_child(objects.menu_btn_network, 0), "Set up Wi-Fi");
#else
    lv_obj_add_flag(objects.menu_btn_network, LV_OBJ_FLAG_HIDDEN);
#endif
    lv_obj_add_flag(objects.menu_btn_access, LV_OBJ_FLAG_HIDDEN);
}

static int write_ppm(const char *path)
{
    FILE *output = fopen(path, "wb");
    if (output == NULL) {
        fprintf(stderr, "cannot create %s: %s\n", path, strerror(errno));
        return -1;
    }
    fprintf(output, "P6\n%u %u\n255\n", (unsigned)PANEL_WIDTH,
            (unsigned)PANEL_HEIGHT);

    for (uint16_t y = 0; y < PANEL_HEIGHT; ++y) {
        for (uint16_t x = 0; x < PANEL_WIDTH; ++x) {
            const uint16_t source_x = jetkvm_screen_fit_source_x(x);
            const uint16_t pixel =
                host_ui_framebuffer[(size_t)y * JETKVM_SCREEN_SOURCE_WIDTH + source_x];
            const uint8_t rgb[3] = {
                (uint8_t)((((pixel >> 11U) & 0x1fU) * 255U) / 31U),
                (uint8_t)((((pixel >> 5U) & 0x3fU) * 255U) / 63U),
                (uint8_t)(((pixel & 0x1fU) * 255U) / 31U),
            };
            if (fwrite(rgb, sizeof(rgb), 1, output) != 1) {
                fprintf(stderr, "cannot write %s\n", path);
                fclose(output);
                return -1;
            }
        }
    }
    return fclose(output);
}

/* Writes the active screen; `id` only numbers the file. */
static int render_active(const char *output_dir, int id, const char *name)
{
    char path[1024];
    const int length = snprintf(path, sizeof(path), "%s/%02d-%s.ppm", output_dir,
                                id, name);
    if (length < 0 || (size_t)length >= sizeof(path)) {
        return -1;
    }

    /* A state change, such as the highlight of a menu entry, starts a short
     * colour transition of the theme. Draw its end, as the reader sees it. */
    for (unsigned i = 0; i < 3; ++i) {
        lv_tick_inc(200);
        lv_timer_handler();
    }
    memset(host_ui_framebuffer, 0, sizeof(host_ui_framebuffer));
    lv_obj_invalidate(lv_screen_active());
    lv_obj_update_layout(lv_screen_active());
    if (lv_obj_get_width(lv_screen_active()) != (int32_t)PANEL_WIDTH ||
        lv_obj_get_height(lv_screen_active()) != (int32_t)PANEL_HEIGHT) {
        fprintf(stderr, "screen %d (%s) is not %ux%u\n", id, name,
                (unsigned)PANEL_WIDTH, (unsigned)PANEL_HEIGHT);
        return -1;
    }
    lv_refr_now(NULL);
    return write_ppm(path);
}

static int render_screen(const char *output_dir, int id, const char *name)
{
    loadScreen((enum ScreensEnum)id);
    return render_active(output_dir, id, name);
}

#ifdef JETKVM_NETBIRD
#include "assets/vpn_marks.h"
#include "jetkvm_vpn.h"
#include "jetkvm_screen_controls.h"
static jetkvm_vpn_mode_t mode;
jetkvm_vpn_mode_t jetkvm_vpn_mode(void) { return mode; }
static const char *request;
static void capture(const char *method, const char *params) { request = method; }

static int render_vpn(const char *dir)
{
    ui_set_rpc_handler(capture);
    lv_label_set_text(objects.cloud_status_label, "Offline");
    lv_obj_add_state(objects.usb_status_label, LV_STATE_CHECKED);
    lv_obj_add_state(objects.hdmi_status_label, LV_STATE_CHECKED);
    lv_obj_t *wifi = host_ui_wifi_row("JetKVM-Lab-5G", SCREEN_FRESH_ENERGY);
    for (unsigned local = 0; local < 2; ++local) {
        jetkvm_screen_local_access_apply(!local);
        jetkvm_screen_buttons_set_local_access(local);
        loadScreen(SCREEN_ID_MENU_SCREEN);
        loadScreen(SCREEN_ID_MENU_ADVANCED_SCREEN);
        for (unsigned i = 0; i < 2; i++) {
            lv_obj_t *b = jetkvm_screen_vpn_entry(i);
            if (!lv_obj_has_state(b, LV_STATE_FOCUSED)) return 1;
            char name[40];
            snprintf(name, sizeof(name), "controls-%u-%u", local, i);
            jetkvm_screen_vpn_refresh(local ? JETKVM_NB_CONNECTING : JETKVM_NB_CONNECTED);
            if (render_active(dir, SCREEN_ID_MENU_ADVANCED_SCREEN, name)) return 1;
            lv_obj_t *mark = lv_obj_get_child(b, 1);
            lv_obj_t *vpn = lv_obj_get_child(b, 0);
            if (!mark || lv_image_get_src(mark) != (i ? &tailscale_mark : &netbird_mark) ||
                strcmp(lv_label_get_text(vpn), "VPN")) return 1;
            lv_area_t button, logo, text;
            lv_obj_get_coords(b, &button);
            lv_obj_get_coords(mark, &logo);
            lv_obj_get_coords(vpn, &text);
            if (logo.x1 < button.x1 || logo.x2 >= text.x1 || text.x2 > button.x2 ||
                logo.y1 < button.y1 || logo.y2 > button.y2) return 1;
            lv_area_t grid, last;
            lv_obj_get_content_coords(lv_obj_get_parent(b), &grid);
            lv_obj_get_coords(objects.menu_btn_advanced_reset_config, &last);
            if (last.y2 > grid.y2 || last.x2 > grid.x2) return 1;
            request = NULL;
            host_ui_hold(BUTTON_DOWN, 850);
            if (!request || strcmp(request, i ? "toggleTailscale" : "toggleNetBird")) return 1;
            request = NULL;
            host_ui_tap(BUTTON_DOWN);
            if (request) return 1;
        }
    }
    loadScreen(SCREEN_ID_HOME_SCREEN);
    for (uint8_t status = JETKVM_NB_OFFLINE; status <= JETKVM_VPN_LOGIN; status++) {
        jetkvm_screen_netbird_apply(status);
        lv_obj_t *row = lv_obj_get_child(objects.home_status_container, -1);
        lv_obj_t *value = lv_obj_get_child(row, 1);
        lv_obj_t *indicator = lv_obj_get_child(row, 0);
        bool ts = mode == VPN_TAILSCALE || mode == VPN_OFF_TAILSCALE;
        if (lv_obj_get_child_count(indicator) != 2 ||
            lv_image_get_src(lv_obj_get_child(indicator, 0)) != (ts ? &tailscale_mark : &netbird_mark) ||
            strcmp(lv_label_get_text(lv_obj_get_child(indicator, 1)), ts ? "Tailscale" : "NetBird")) return 1;
        for (unsigned angle = 0; angle < 360; angle += 90) {
            char name[48];
            snprintf(name, sizeof(name), "vpn-%s-%u", lv_label_get_text(value), angle);
            jetkvm_screen_buttons_set_rotation(angle);
            if (render_active(dir, SCREEN_ID_HOME_SCREEN, name)) return 1;
            lv_area_t bounds, label, icon, info, network;
            lv_obj_get_content_coords(objects.home_screen, &bounds);
            lv_obj_get_coords(value, &label);
            lv_obj_get_coords(lv_obj_get_child(row, 0), &icon);
            lv_obj_get_content_coords(objects.home_info_container, &info);
            lv_obj_get_coords(wifi, &network);
            if (label.x1 <= icon.x2 + 6 || label.x2 > bounds.x2 || label.y2 > bounds.y2 ||
                icon.y2 > bounds.y2 || network.y2 > info.y2) {
                fprintf(stderr, "%s clipped: icon %d label %d,%d bounds %d\n",
                        name, icon.x2, label.x1, label.x2, bounds.x2);
                return 1;
            }
        }
    }
    return 0;
}
#endif

int main(int argc, char **argv)
{
    static const char *screen_names[] = {
        "boot",          "no-network", "home",      "menu",
        "advanced",      "network",    "about",     "status",
        "reset-config",  "reboot",     "rebooting", "dhcp-client",
    };

    if (argc != 2) {
        fprintf(stderr, "usage: %s OUTPUT_DIRECTORY\n", argv[0]);
        return 2;
    }
    if (mkdir(argv[1], 0777) != 0 && errno != EEXIST) {
        fprintf(stderr, "cannot create %s: %s\n", argv[1], strerror(errno));
        return 1;
    }

    if (!host_ui_start()) {
        fprintf(stderr, "cannot create LVGL display\n");
        return 1;
    }
    set_representative_text();
#ifdef JETKVM_NETBIRD
    mode = getenv("TEST_TAILSCALE") ? VPN_TAILSCALE : VPN_NETBIRD;
    if (getenv("TEST_OFF")) mode = mode == VPN_NETBIRD ? VPN_OFF_NETBIRD : VPN_OFF_TAILSCALE;
#endif
    host_ui_start_buttons();
#ifdef JETKVM_NETBIRD
    return render_vpn(argv[1]);
#endif

    for (int id = SCREEN_ID_BOOT_SCREEN; id <= SCREEN_ID_SWITCH_DHCP_CLIENT_SCREEN;
         ++id) {
        if (render_screen(argv[1], id, screen_names[id - 1]) != 0) {
            return 1;
        }
    }
    static const struct {
        const char *name;
        bool enabled, active;
    } usb_debugging[] = {
        {"advanced-usb-debugging-on", true, true},
        {"advanced-usb-debugging-off", false, false},
        {"advanced-usb-debugging-restart", true, false},
    };
    for (size_t i = 0; i < sizeof(usb_debugging) / sizeof(usb_debugging[0]); ++i) {
        jetkvm_screen_usb_debugging_apply(usb_debugging[i].enabled, usb_debugging[i].active);
        /* Opening the page puts the highlight on its first entry. */
        loadScreen(SCREEN_ID_MENU_SCREEN);
        loadScreen(SCREEN_ID_MENU_ADVANCED_SCREEN);
#if JETKVM_BOARD_WIFI
        host_ui_tap(BUTTON_DOWN);
#endif
        if (!lv_obj_has_state(objects.menu_btn_advanced_usb_emulation, LV_STATE_FOCUSED) ||
            render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, usb_debugging[i].name) != 0) {
            return 1;
        }
    }

    for (int angle = 0; angle < 360; angle += 90) {
        char name[32];
        snprintf(name, sizeof(name), "controls-%d", angle);
        jetkvm_screen_buttons_set_rotation(angle);
        if (render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, name) != 0) return 1;
    }
    for (int angle = 0; angle < 360; angle += 90) {
        char name[32];
        snprintf(name, sizeof(name), "controls-hold-%d", angle);
        jetkvm_screen_buttons_set_rotation(angle);
        loadScreen(SCREEN_ID_MENU_SCREEN);
        loadScreen(SCREEN_ID_MENU_ADVANCED_SCREEN);
        unsigned down = angle < 180 ? 1 : 0;
        host_ui_press(down);
        host_ui_keep(350);
        if (render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, name) != 0) return 1;
        jetkvm_screen_rect_t bar = jetkvm_screen_pillar_rect(angle, 5, angle < 180 ? 194 : 122, 16, 3);
        int filled = 0;
        for (int y = bar.y; y < bar.y + bar.h; ++y) {
            for (int x = bar.x; x < bar.x + bar.w; ++x) {
                uint16_t pixel = host_ui_framebuffer[y * JETKVM_SCREEN_SOURCE_WIDTH + x];
                if (pixel == lv_color_to_u16(lv_color_hex(SCREEN_PLUM_INK))) ++filled;
            }
        }
        if (filled < 3 || filled >= bar.w * bar.h || filled % 3 != 0) {
            fprintf(stderr, "hold bar at %d degrees has %d filled pixels\n", angle, filled);
            return 1;
        }
        host_ui_release(down);
    }
    jetkvm_screen_buttons_set_rotation(0);
    jetkvm_screen_usb_debugging_apply(true, true);
    (void)jetkvm_screen_local_access_apply(false);
    jetkvm_screen_buttons_set_local_access(true);
    loadScreen(SCREEN_ID_MENU_SCREEN);
    loadScreen(SCREEN_ID_MENU_ADVANCED_SCREEN);
    if (!lv_obj_has_state(jetkvm_screen_local_access_entry(), LV_STATE_FOCUSED) ||
        render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, "advanced-local-access") != 0) {
        return 1;
    }
    (void)jetkvm_screen_local_access_apply(true);
    jetkvm_screen_buttons_set_local_access(false);

#if JETKVM_BOARD_WIFI
    loadScreen(SCREEN_ID_HOME_SCREEN);
    host_ui_tap(BUTTON_DOWN);
    if (lv_screen_active() != objects.menu_screen || !lv_obj_has_state(objects.menu_btn_status, LV_STATE_FOCUSED)) return 1;
    host_ui_tap(BUTTON_DOWN);
    if (!lv_obj_has_state(objects.menu_btn_network, LV_STATE_FOCUSED)) return 1;
    host_ui_tap(BUTTON_DOWN);
    if (!lv_obj_has_state(objects.menu_btn_about, LV_STATE_FOCUSED)) return 1;
    host_ui_hold(BUTTON_DOWN, 850);
    if (lv_screen_active() != objects.about_screen) return 1;
    lv_obj_t *last = lv_obj_get_child(lv_obj_get_parent(objects.cpu_serial_container), -1);
    if (lv_obj_get_sibling(objects.cpu_serial_container, 1) != last ||
        strcmp(lv_label_get_text(lv_obj_get_child(last, 0)), "Regulatory") != 0 ||
        lv_obj_get_child_count(last) != jetkvm_regulatory_line_count + 1) return 1;
    for (size_t i = 0; i < jetkvm_regulatory_line_count; ++i) {
        if (strcmp(lv_label_get_text(lv_obj_get_child(last, i + 1)), jetkvm_regulatory_lines[i]) != 0) return 1;
    }
    lv_obj_update_layout(objects.about_screen);
    for (int page = 1; lv_obj_get_scroll_bottom(objects.about_items_container) > 0; ++page) {
        char name[32];
        snprintf(name, sizeof(name), "about-scroll-%d", page);
        host_ui_tap(BUTTON_DOWN);
        if (page > 40 || render_active(argv[1], SCREEN_ID_ABOUT_SCREEN, name) != 0) return 1;
    }
    loadScreen(SCREEN_ID_HOME_SCREEN);
    host_ui_tap(0);
    if (lv_screen_active() != objects.menu_advanced_screen ||
        !lv_obj_has_state(jetkvm_screen_access_point_entry(), LV_STATE_FOCUSED)) return 1;
    if (render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, "controls-hotspot-off") != 0) return 1;
    if (!jetkvm_screen_access_point_apply(true, NULL, NULL, 0) ||
        render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, "controls-hotspot-on") != 0) return 1;
    (void)jetkvm_screen_access_point_apply(false, NULL, NULL, 0);
    for (int i = 0; i < 3; ++i) {
        host_ui_tap(BUTTON_DOWN);
        if (i && render_active(argv[1], SCREEN_ID_MENU_ADVANCED_SCREEN, i == 1 ? "reboot-tile" : "reset-tile") != 0) return 1;
    }
#else
    static const char *const menu[] = {"Status", "About"};
    lv_obj_t *entries = lv_obj_get_parent(objects.menu_btn_status);
    size_t shown = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(entries); ++i) {
        lv_obj_t *entry = lv_obj_get_child(entries, i);
        if (lv_obj_has_flag(entry, LV_OBJ_FLAG_HIDDEN)) {
            continue;
        }
        const char *text = lv_label_get_text(lv_obj_get_child(entry, 0));
        if (shown >= sizeof(menu) / sizeof(menu[0]) || strcmp(text, menu[shown]) != 0) {
            fprintf(stderr, "menu entry %zu is \"%s\"\n", shown + 1, text);
            return 1;
        }
        ++shown;
    }
    if (shown != sizeof(menu) / sizeof(menu[0])) {
        fprintf(stderr, "the menu shows %zu entries\n", shown);
        return 1;
    }
    if (render_screen(argv[1], SCREEN_ID_MENU_SCREEN, "menu-ethernet") != 0) {
        return 1;
    }
#endif

    /* The home screen with the address that is widest in the layout's font,
     * with the strip at each canvas edge. */
    char widest[16];
    host_ui_widest_address(&ui_font_font_bold30, widest);
    jetkvm_screen_home_address_set(widest);
    loadScreen(SCREEN_ID_HOME_SCREEN);
    static const uint16_t turns[] = {0, 90, 180, 270};
    for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i) {
        char name[32];
        snprintf(name, sizeof(name), "home-widest-address-%u", (unsigned)turns[i]);
        jetkvm_screen_buttons_set_rotation(turns[i]);
        if (render_active(argv[1], SCREEN_ID_HOME_SCREEN, name) != 0) {
            return 1;
        }
    }

#if JETKVM_BOARD_WIFI
    lv_obj_add_state(objects.usb_status_label, LV_STATE_CHECKED);
    lv_obj_add_state(objects.hdmi_status_label, LV_STATE_CHECKED);
    lv_obj_t *wifi_row = host_ui_wifi_row("JetKVM-Lab-5G", SCREEN_FRESH_ENERGY);
    for (uint8_t status = JETKVM_NB_OFFLINE; status <= JETKVM_NB_DEGRADED; ++status) {
        jetkvm_screen_netbird_apply(status);
        lv_obj_t *row = lv_obj_get_child(objects.home_status_container, -1);
        lv_obj_t *value = lv_obj_get_child(row, 1);
        for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i) {
            char name[40];
            snprintf(name, sizeof(name), "netbird-%s-%u", lv_label_get_text(value), (unsigned)turns[i]);
            jetkvm_screen_buttons_set_rotation(turns[i]);
            if (render_active(argv[1], SCREEN_ID_HOME_SCREEN, name) != 0) return 1;
            lv_area_t bounds, label, icon, info, wifi;
            lv_obj_get_content_coords(objects.home_screen, &bounds);
            lv_obj_get_coords(value, &label);
            lv_obj_get_coords(lv_obj_get_child(row, 0), &icon);
            lv_obj_get_content_coords(objects.home_info_container, &info);
            lv_obj_get_coords(wifi_row, &wifi);
            if (label.x1 <= icon.x2 || label.x2 > bounds.x2 || label.y2 > bounds.y2 ||
                icon.y2 > bounds.y2 || wifi.y2 > info.y2) {
                fprintf(stderr, "%s clipped: icon %d,%d label %d,%d,%d bounds %d,%d wifi %d/%d\n",
                        name, icon.x2, icon.y2, label.x1, label.x2, label.y2, bounds.x2,
                        bounds.y2, wifi.y2, info.y2);
                return 1;
            }
        }
    }
    jetkvm_screen_netbird_apply(JETKVM_NB_HIDDEN);
    lv_obj_remove_state(objects.usb_status_label, LV_STATE_CHECKED);
    lv_obj_remove_state(objects.hdmi_status_label, LV_STATE_CHECKED);

    /* Access point mode. While the access point starts, the no-network
     * screen says so (jetkvm_screen.c sets these two texts). Once it runs,
     * the home screen names the mode in its header and shows the address,
     * the name in the Wi-Fi row and the password in the row below, here with
     * a device joined and with the strip at each canvas edge, and then with
     * its QR code open. */
    jetkvm_screen_buttons_set_rotation(0);
    lv_label_set_text(objects.no_network_title, "Hotspot Mode");
    lv_label_set_text(objects.home_info_ipv6_addr_1, "Starting");
    if (render_screen(argv[1], SCREEN_ID_NO_NETWORK_SCREEN, "access-point-starting") != 0) {
        return 1;
    }
    jetkvm_screen_home_address_set("192.168.4.1");
    (void)host_ui_wifi_row("JetKVM_A1B2C3", SCREEN_FRESH_ENERGY);
    (void)jetkvm_screen_access_point_apply(true, "JetKVM_A1B2C3", "kq7n-x4pd-9hue", 1);
    jetkvm_screen_buttons_set_access_point(true);
    loadScreen(SCREEN_ID_HOME_SCREEN);
    for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i) {
        char name[32];
        snprintf(name, sizeof(name), "home-access-point-%u", (unsigned)turns[i]);
        jetkvm_screen_buttons_set_rotation(turns[i]);
        if (render_active(argv[1], SCREEN_ID_HOME_SCREEN, name) != 0) {
            return 1;
        }
    }
    jetkvm_screen_buttons_set_rotation(0);
    host_ui_hold(BUTTON_DOWN, 850);
    if (!jetkvm_screen_access_point_qr_shown()) {
        return 1;
    }
    for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i) {
        char name[32];
        snprintf(name, sizeof(name), "home-access-point-qr-%u", (unsigned)turns[i]);
        jetkvm_screen_buttons_set_rotation(turns[i]);
        if (render_active(argv[1], SCREEN_ID_HOME_SCREEN, name) != 0) {
            return 1;
        }
    }
    jetkvm_screen_buttons_set_rotation(0);
    (void)jetkvm_screen_access_point_apply(false, NULL, NULL, 0);
    jetkvm_screen_buttons_set_access_point(false);
    lv_label_set_text(objects.cloud_status_label, "1 active");
#endif

    printf("rendered %zu screens at %ux%u from a %ux%u LVGL canvas\n",
           sizeof(screen_names) / sizeof(screen_names[0]), (unsigned)PANEL_WIDTH,
           (unsigned)PANEL_HEIGHT, (unsigned)JETKVM_SCREEN_SOURCE_WIDTH,
           (unsigned)JETKVM_SCREEN_SOURCE_HEIGHT);
    return 0;
}
