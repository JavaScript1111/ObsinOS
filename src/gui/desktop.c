#include "../include/gui.h"
#include "../include/hal.h"
#include "../include/mm.h"
#include "../include/ps.h"
#include "../include/fs.h"
#include "../include/rtl.h"
#include "../include/drivers.h"
#include "../include/wifi_station.h"
#include "../net/http.h"

#define TASKBAR_HEIGHT 44
#define USER_APP_COUNT 8
#define WIFI_SCAN_DISPLAY_MAX 6U
#define WALLPAPER_WIDTH 640
#define WALLPAPER_HEIGHT 360
#define WALLPAPER_BYTES (WALLPAPER_WIDTH * WALLPAPER_HEIGHT * 4U)
#define WALLPAPER_FILE "WALLPAPR.RAW"
#define TASKBAR_COLOR 0x1E1E1E
#define TASKBAR_GRAD_COLOR 0x303030
#define TASKBAR_BORDER 0x4A4A4A

static const OBSIN_APP_ID g_user_app_ids[USER_APP_COUNT] = {
    APP_MY_COMPUTER, APP_NOTEPAD, APP_CMD, APP_CALCULATOR,
    APP_SNAKE, APP_C_COMPILER, APP_ABOUT, APP_BROWSER
};
static const char* g_user_app_labels[USER_APP_COUNT] = {
    "Files", "Notepad", "Terminal", "Calculator", "Snake", "C Compiler", "Settings", "Browser"
};
static const char* g_user_app_glyphs[USER_APP_COUNT] = {
    "F", "N", ">_", "=", "S", "C", "*", "W"
};
static const uint32_t g_user_app_colors[USER_APP_COUNT] = {
    0xB7791F, 0x2563EB, 0x374151, 0x0F766E, 0x16A34A, 0x7C3AED, 0x64748B, 0x2563EB
};

extern const uint8_t g_wallpaper_data[];
static uint8_t* g_wallpaper_pixels = NULL;
static bool g_wallpaper_persisted = false;
static lv_img_dsc_t g_wallpaper = {
    .header.always_zero = 0,
    .header.w = WALLPAPER_WIDTH,
    .header.h = WALLPAPER_HEIGHT,
    .header.cf = LV_IMG_CF_TRUE_COLOR,
    .data_size = WALLPAPER_BYTES,
    .data = g_wallpaper_data
};

/* Shared Material-style neutral surfaces, with restrained accent color options. */
static const OBSIN_PALETTE g_palettes[THEME_COUNT] = {
    {
        .bg_desktop = 0x111114,
        .surface    = 0x19191D,
        .surface_2  = 0x232328,
        .surface_3  = 0x303036,
        .border     = 0x48484F,
        .accent     = 0xB7A4DA,
        .text       = 0xF3F0F7,
        .text_dim   = 0xC1BDC8,
        .danger     = 0xD7717A,
        .good       = 0x82C8A5,
        .warn       = 0xD8B26D
    },
    {
        .bg_desktop = 0x111114,
        .surface    = 0x19191D,
        .surface_2  = 0x232328,
        .surface_3  = 0x303036,
        .border     = 0x48484F,
        .accent     = 0x9EBFA7,
        .text       = 0xF3F0F7,
        .text_dim   = 0xC1BDC8,
        .danger     = 0xD7717A,
        .good       = 0x82C8A5,
        .warn       = 0xD8B26D
    },
    {
        .bg_desktop = 0x111114,
        .surface    = 0x19191D,
        .surface_2  = 0x232328,
        .surface_3  = 0x303036,
        .border     = 0x48484F,
        .accent     = 0xD5B879,
        .text       = 0xF3F0F7,
        .text_dim   = 0xC1BDC8,
        .danger     = 0xD7717A,
        .good       = 0x82C8A5,
        .warn       = 0xD8B26D
    },
    {
        .bg_desktop = 0x111114,
        .surface    = 0x19191D,
        .surface_2  = 0x232328,
        .surface_3  = 0x303036,
        .border     = 0x48484F,
        .accent     = 0xD6D6D8,
        .text       = 0xF3F0F7,
        .text_dim   = 0xC1BDC8,
        .danger     = 0xCECECE,
        .good       = 0xD6D6D8,
        .warn       = 0xAAAAAA
    }
};

static const char* g_theme_names[THEME_COUNT] = {
    "Dark", "Green", "Amber", "Mono"
};

static OBSIN_THEME g_theme = THEME_DARK;
static uint8_t    g_brightness = 20;
static uint8_t    g_volume = 10;

static lv_disp_draw_buf_t g_draw_buf;
static lv_disp_drv_t      g_disp_drv;
static lv_indev_drv_t     g_mouse_drv;
static lv_indev_drv_t     g_kbd_drv;
static lv_group_t*        g_kbd_group = NULL;

static lv_obj_t* g_desktop = NULL;
static lv_obj_t* g_wallpaper_img = NULL;
static lv_obj_t* g_taskbar = NULL;
static lv_obj_t* g_tray_clock = NULL;
static lv_obj_t* g_tray_battery = NULL;
static lv_obj_t* g_tray_sound = NULL;
static lv_obj_t* g_tray_network = NULL;
static lv_obj_t* g_network_label = NULL;
static lv_obj_t* g_network_message = NULL;
static lv_obj_t* g_network_wifi_scan_label = NULL;
static lv_obj_t* g_network_notice = NULL;
static WIFI_STATION g_ax200_scan_station;
static bool g_ax200_scan_station_initialized = false;
static bool g_internet_check_pending = false;
static bool g_internet_check_result_shown = false;
static lv_obj_t* g_root_access_window = NULL;
static lv_obj_t* g_root_access_status = NULL;
static bool g_files_root_granted = false;
static bool g_root_drag_active = false;
static bool g_root_drag_moved = false;
static int32_t g_root_drag_mouse_x = 0, g_root_drag_mouse_y = 0;
static lv_coord_t g_root_drag_start_x = 0, g_root_drag_start_y = 0;
static bool g_network_drag_active = false;
static bool g_network_drag_moved = false;
static int32_t g_network_drag_mouse_x = 0, g_network_drag_mouse_y = 0;
static lv_coord_t g_network_drag_start_x = 0, g_network_drag_start_y = 0;
static lv_obj_t* g_start_menu = NULL;
static lv_obj_t* g_start_btn = NULL;
static lv_obj_t* g_desktop_context = NULL;
static lv_obj_t* g_start_first_item = NULL;
static lv_obj_t* g_start_app_items[USER_APP_COUNT];
static lv_obj_t* g_start_utility_items[4];
static lv_obj_t* g_cc_panel = NULL;
static lv_obj_t* g_cc_theme_lbl = NULL;
static lv_obj_t* g_cc_sound_lbl = NULL;
static lv_obj_t* g_cc_bright_slider = NULL;
static lv_obj_t* g_dim_overlay = NULL;
static lv_obj_t* g_lock_screen = NULL;
static lv_obj_t* g_lock_clock = NULL;
static lv_obj_t* g_lock_date = NULL;
static lv_obj_t* g_fullscreen_btn = NULL;
static int        g_fullscreen_app = -1;

static lv_obj_t* g_desktop_icons[APP_COUNT];

typedef struct {
    bool       open;
    bool       minimized;
    bool       maximized;
    lv_obj_t*  win;
    lv_obj_t*  titlebar;
    lv_obj_t*  content;
    lv_coord_t saved_x, saved_y, saved_w, saved_h;
    bool drag_active;
    bool drag_moved;
    int32_t drag_start_mouse_x, drag_start_mouse_y;
    lv_coord_t drag_start_x, drag_start_y;
} OBSIN_WINDOW;

static OBSIN_WINDOW g_windows[APP_COUNT];
static int         g_active_app = -1;
static bool        g_locked = false;

static void set_vertical_gradient(lv_obj_t* obj, uint32_t top, uint32_t bottom) {
    if (!obj) return;
    lv_obj_set_style_bg_color(obj, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_VER, 0);
}

static void style_taskbar_control(lv_obj_t* obj, uint32_t top, uint32_t bottom,
                                  lv_coord_t radius) {
    if (!obj) return;
    set_vertical_gradient(obj, top, bottom);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(TASKBAR_BORDER), 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(TASKBAR_BORDER), LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(obj, lv_color_hex(TASKBAR_BORDER), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(obj, lv_color_hex(TASKBAR_BORDER), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(obj, 0, LV_STATE_PRESSED);
    lv_obj_set_style_outline_width(obj, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

static void button_pressed_style_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_PRESSED) return;
    lv_obj_t* button = lv_event_get_target(e);
    if (!button) return;

    /* Snapshot the normal appearance, then use it for the pressed state too. */
    lv_obj_clear_state(button, LV_STATE_PRESSED);
    lv_color_t bg = lv_obj_get_style_bg_color(button, LV_PART_MAIN);
    lv_color_t grad = lv_obj_get_style_bg_grad_color(button, LV_PART_MAIN);
    lv_grad_dir_t grad_dir = lv_obj_get_style_bg_grad_dir(button, LV_PART_MAIN);
    lv_opa_t bg_opa = lv_obj_get_style_bg_opa(button, LV_PART_MAIN);
    lv_color_t border = lv_obj_get_style_border_color(button, LV_PART_MAIN);
    lv_opa_t border_opa = lv_obj_get_style_border_opa(button, LV_PART_MAIN);
    lv_coord_t border_width = lv_obj_get_style_border_width(button, LV_PART_MAIN);
    lv_coord_t outline_width = lv_obj_get_style_outline_width(button, LV_PART_MAIN);
    lv_color_t outline_color = lv_obj_get_style_outline_color(button, LV_PART_MAIN);
    lv_opa_t outline_opa = lv_obj_get_style_outline_opa(button, LV_PART_MAIN);
    lv_coord_t shadow_width = lv_obj_get_style_shadow_width(button, LV_PART_MAIN);
    lv_color_t shadow_color = lv_obj_get_style_shadow_color(button, LV_PART_MAIN);
    lv_opa_t shadow_opa = lv_obj_get_style_shadow_opa(button, LV_PART_MAIN);
    lv_opa_t obj_opa = lv_obj_get_style_opa(button, LV_PART_MAIN);
    uint16_t zoom = lv_obj_get_style_transform_zoom(button, LV_PART_MAIN);
    lv_color_t text = lv_obj_get_style_text_color(button, LV_PART_MAIN);
    lv_opa_t text_opa = lv_obj_get_style_text_opa(button, LV_PART_MAIN);

    lv_obj_add_state(button, LV_STATE_PRESSED);
    lv_style_selector_t pressed = LV_PART_MAIN | LV_STATE_PRESSED;
    lv_obj_set_style_bg_color(button, bg, pressed);
    lv_obj_set_style_bg_grad_color(button, grad, pressed);
    lv_obj_set_style_bg_grad_dir(button, grad_dir, pressed);
    lv_obj_set_style_bg_opa(button, bg_opa, pressed);
    /* LVGL's default pressed theme darkens buttons with a color filter. */
    lv_obj_set_style_color_filter_opa(button, LV_OPA_TRANSP, pressed);
    lv_obj_set_style_border_color(button, border, pressed);
    lv_obj_set_style_border_opa(button, border_opa, pressed);
    lv_obj_set_style_border_width(button, border_width, pressed);
    lv_obj_set_style_outline_width(button, outline_width, pressed);
    lv_obj_set_style_outline_color(button, outline_color, pressed);
    lv_obj_set_style_outline_opa(button, outline_opa, pressed);
    lv_obj_set_style_shadow_width(button, shadow_width, pressed);
    lv_obj_set_style_shadow_color(button, shadow_color, pressed);
    lv_obj_set_style_shadow_opa(button, shadow_opa, pressed);
    lv_obj_set_style_opa(button, obj_opa, pressed);
    lv_obj_set_style_transform_zoom(button, zoom, pressed);
    lv_obj_set_style_text_color(button, text, pressed);
    lv_obj_set_style_text_opa(button, text_opa, pressed);
}

static void gui_button_identity_cb(lv_event_t* e) {
    lv_obj_t* target = lv_event_get_target(e);
    int app_id = -1;
    for (int i = 0; i < APP_COUNT && app_id < 0; i++) {
        lv_obj_t* win = g_windows[i].win;
        if (!win) continue;
        for (lv_obj_t* obj = target; obj; obj = lv_obj_get_parent(obj)) {
            if (obj == win) {
                app_id = i;
                break;
            }
        }
    }

    if (app_id == APP_MY_COMPUTER && GuiAppHasRootAccess(APP_MY_COMPUTER)) {
        PsSetThreadEffectiveIdentity(0, 0);
    } else if (app_id >= 0) {
        /* Built-in applications are unprivileged unless explicitly granted. */
        PsSetThreadEffectiveIdentity(1000, 1000);
    } else {
        /* Trusted desktop shell controls, including Start's privilege manager. */
        PsSetThreadEffectiveIdentity(0, 0);
    }
}

lv_obj_t* GuiCreateButton(lv_obj_t* parent) {
    lv_obj_t* button = lv_btn_create(parent);
    if (button) {
        const OBSIN_PALETTE* pal = GuiGetPalette();
        /* Shared Fluent/taskbar treatment for buttons throughout built-in apps. */
        style_taskbar_control(button, TASKBAR_GRAD_COLOR, TASKBAR_COLOR, 8);
        lv_obj_set_style_text_color(button, lv_color_hex(pal->text), 0);
        lv_obj_add_event_cb(button, gui_button_identity_cb, LV_EVENT_ALL, NULL);
        lv_obj_add_event_cb(button, button_pressed_style_cb, LV_EVENT_PRESSED, NULL);
    }
    return button;
}

static void win_restore_fullscreen(int id);
static void set_start_menu_keyboard(bool enabled);

static void wallpaper_load(void) {
    g_wallpaper_pixels = (uint8_t*)ExAllocatePool(WALLPAPER_BYTES);
    if (!g_wallpaper_pixels) return;

    bool loaded = false;
    bool file_exists = false;
    if (VolPresent()) {
        uint16_t count = VolEntryCount();
        for (uint16_t i = 0; i < count; i++) {
            char name[VOLUME_NAME_LENGTH];
            uint32_t size = 0;
            if (!VolGetEntry(i, name, &size, NULL)) break;
            if (strcasecmp(name, WALLPAPER_FILE) != 0) continue;
            file_exists = true;
            if (size == WALLPAPER_BYTES &&
                VolReadFile(WALLPAPER_FILE, g_wallpaper_pixels, WALLPAPER_BYTES) == WALLPAPER_BYTES) {
                loaded = true;
            }
            break;
        }
    }

    if (!loaded) {
        memcpy(g_wallpaper_pixels, g_wallpaper_data, WALLPAPER_BYTES);
        if (VolPresent() && !file_exists)
            g_wallpaper_persisted = VolWriteFile(WALLPAPER_FILE,
                                                  g_wallpaper_pixels,
                                                  WALLPAPER_BYTES);
    } else {
        g_wallpaper_persisted = true;
    }
    g_wallpaper.data = g_wallpaper_pixels;
}

bool GuiWallpaperIsPersistent(void) {
    return g_wallpaper_persisted;
}

bool GuiChangeWallpaper(void) {
    if (!g_wallpaper_pixels) return false;
    if (memcmp(g_wallpaper_pixels, g_wallpaper_data, WALLPAPER_BYTES) != 0) {
        memcpy(g_wallpaper_pixels, g_wallpaper_data, WALLPAPER_BYTES);
    } else {
        uint32_t accent = GuiGetPalette()->accent;
        uint8_t red = (uint8_t)(accent >> 16);
        uint8_t green = (uint8_t)(accent >> 8);
        uint8_t blue = (uint8_t)accent;
        for (uint32_t y = 0; y < WALLPAPER_HEIGHT; y++) {
            for (uint32_t x = 0; x < WALLPAPER_WIDTH; x++) {
                uint32_t shade = 10U + (x * 24U) / WALLPAPER_WIDTH +
                                 (y * 10U) / WALLPAPER_HEIGHT;
                size_t at = ((size_t)y * WALLPAPER_WIDTH + x) * 4U;
                g_wallpaper_pixels[at + 0] = (uint8_t)(12U + (blue * shade) / 255U);
                g_wallpaper_pixels[at + 1] = (uint8_t)(12U + (green * shade) / 255U);
                g_wallpaper_pixels[at + 2] = (uint8_t)(14U + (red * shade) / 255U);
                g_wallpaper_pixels[at + 3] = 0xFF;
            }
        }
    }
    if (g_wallpaper_img) {
        lv_img_set_src(g_wallpaper_img, &g_wallpaper);
        lv_obj_invalidate(g_wallpaper_img);
    }
    g_wallpaper_persisted = VolPresent() &&
                            VolWriteFile(WALLPAPER_FILE, g_wallpaper_pixels, WALLPAPER_BYTES);
    return g_wallpaper_persisted;
}

static void disp_flush_cb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
    uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);
    DrvFbBlitRect((uint32_t)area->x1, (uint32_t)area->y1, w, h, (const uint32_t*)color_p);
    lv_disp_flush_ready(drv);
}

static void mouse_read_cb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    UNUSED(drv);
    MOUSE_STATE ms;
    DrvMouseGetState(&ms);
    data->point.x = (lv_coord_t)ms.x;
    data->point.y = (lv_coord_t)ms.y;
    data->state = ms.left_button ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->continue_reading = false;
}

static void kbd_read_cb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    UNUSED(drv);
    KEY_EVENT ev;
    if (DrvKeyboardGetEvent(&ev)) {
        if (ev.pressed) {
            if (g_locked) {
                if (ev.ascii == '\n' || ev.ascii == ' ') {
                    GuiUnlock();
                }
            } else {
                if (ev.ascii == 27) {
                    if (g_start_menu && !lv_obj_has_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN)) {
                        lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
                        set_start_menu_keyboard(false);
                        if (g_kbd_group && g_start_btn) lv_group_focus_obj(g_start_btn);
                    }
                    if (g_cc_panel) lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);
                    if (g_network_notice) lv_obj_add_flag(g_network_notice, LV_OBJ_FLAG_HIDDEN);
                }
                AppHandleKey(&ev);
            }
        }

        data->state = ev.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        if (ev.ascii == '\n') data->key = LV_KEY_ENTER;
        else if (ev.ascii == '\b') data->key = LV_KEY_BACKSPACE;
        else if (ev.ascii == '\t') data->key = LV_KEY_NEXT;
        else if (ev.ascii == 27) data->key = LV_KEY_ESC;
        else if (ev.keycode == OBSIN_KEY_UP) data->key = LV_KEY_UP;
        else if (ev.keycode == OBSIN_KEY_DOWN) data->key = LV_KEY_DOWN;
        else if (ev.keycode == OBSIN_KEY_LEFT) data->key = LV_KEY_LEFT;
        else if (ev.keycode == OBSIN_KEY_RIGHT) data->key = LV_KEY_RIGHT;
        else if (ev.keycode == OBSIN_KEY_DEL) data->key = LV_KEY_DEL;
        else if (ev.keycode == OBSIN_KEY_HOME) data->key = LV_KEY_HOME;
        else if (ev.keycode == OBSIN_KEY_END) data->key = LV_KEY_END;
        else if (ev.keycode == OBSIN_KEY_PGUP) data->key = LV_KEY_PREV;
        else if (ev.keycode == OBSIN_KEY_PGDN) data->key = LV_KEY_NEXT;
        else data->key = (uint32_t)(uint8_t)ev.ascii;

        data->continue_reading = DrvKeyboardHasChar();
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
        data->continue_reading = false;
    }
}

static void window_open_y_exec(void* var, int32_t value) {
    lv_obj_set_y((lv_obj_t*)var, (lv_coord_t)value);
}

static void window_open_opa_exec(void* var, int32_t value) {
    lv_obj_set_style_opa((lv_obj_t*)var, (lv_opa_t)value, LV_PART_MAIN);
}

static void window_animate_open(lv_obj_t* win, lv_coord_t target_y) {
    if (!win) return;
    lv_obj_set_y(win, target_y + 8);
    lv_obj_set_style_opa(win, LV_OPA_TRANSP, LV_PART_MAIN);

    lv_anim_t move;
    lv_anim_init(&move);
    lv_anim_set_var(&move, win);
    lv_anim_set_exec_cb(&move, window_open_y_exec);
    lv_anim_set_values(&move, target_y + 8, target_y);
    lv_anim_set_time(&move, 140);
    lv_anim_set_path_cb(&move, lv_anim_path_ease_out);
    lv_anim_start(&move);

    lv_anim_t fade;
    lv_anim_init(&fade);
    lv_anim_set_var(&fade, win);
    lv_anim_set_exec_cb(&fade, window_open_opa_exec);
    lv_anim_set_values(&fade, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_time(&fade, 120);
    lv_anim_set_path_cb(&fade, lv_anim_path_ease_out);
    lv_anim_start(&fade);
}

static void win_activate(int id) {
    if (id < 0 || id >= APP_COUNT || !g_windows[id].win) return;
    OBSIN_WINDOW* state = &g_windows[id];
    /* Recover windows whose saved geometry was pushed outside the work area;
       reopening/focusing one must never leave it permanently unreachable. */
    if (!state->maximized) {
        FB_INFO* fb = DrvFbGetInfo();
        if (fb) {
            int32_t max_x = (int32_t)fb->width - lv_obj_get_width(state->win);
            int32_t max_y = (int32_t)fb->height - TASKBAR_HEIGHT - lv_obj_get_height(state->win);
            int32_t x = lv_obj_get_x(state->win);
            int32_t y = lv_obj_get_y(state->win);
            if (max_x < 0) max_x = 0;
            if (max_y < 0) max_y = 0;
            if (x < 0) x = 0;
            if (y < 0) y = 0;
            if (x > max_x) x = max_x;
            if (y > max_y) y = max_y;
            lv_obj_set_pos(state->win, (lv_coord_t)x, (lv_coord_t)y);
        }
    }
    g_active_app = id;
    lv_obj_move_foreground(g_windows[id].win);
    if (g_fullscreen_app == id && g_fullscreen_btn) {
        lv_obj_move_foreground(g_fullscreen_btn);
    }
    if (g_start_menu && !lv_obj_has_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_move_foreground(g_start_menu);
    }
    if (g_cc_panel && !lv_obj_has_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_move_foreground(g_cc_panel);
    }
}

static void win_drag_cb(lv_event_t* e) {
    int id = (int)(uintptr_t)lv_event_get_user_data(e);
    if (id < 0 || id >= APP_COUNT) return;
    OBSIN_WINDOW* state = &g_windows[id];
    lv_obj_t* win = state->win;
    if (!win) return;

    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_RELEASED) {
        state->drag_active = false;
        return;
    }
    if (code != LV_EVENT_PRESSED) return;

    /* Anchor to the same LVGL pointer position that hit-tested the titlebar.
       A separate PS/2 snapshot can be one packet ahead and cause a first-frame
       jump when a click is interpreted as a drag. */
    lv_point_t point;
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) {
        lv_indev_get_point(indev, &point);
    } else {
        MOUSE_STATE mouse;
        DrvMouseGetState(&mouse);
        point.x = (lv_coord_t)mouse.x;
        point.y = (lv_coord_t)mouse.y;
    }
    state->drag_active = true;
    state->drag_moved = false;
    state->drag_start_mouse_x = point.x;
    state->drag_start_mouse_y = point.y;
    state->drag_start_x = lv_obj_get_x(win);
    state->drag_start_y = lv_obj_get_y(win);
    if (g_desktop_context) lv_obj_add_flag(g_desktop_context, LV_OBJ_FLAG_HIDDEN);
    win_activate(id);
}

static void windows_drag_update(const MOUSE_STATE* mouse) {
    FB_INFO* fb = DrvFbGetInfo();
    if (!fb) return;
    for (int id = 0; id < APP_COUNT; id++) {
        OBSIN_WINDOW* state = &g_windows[id];
        lv_obj_t* win = state->win;
        if (!state->drag_active) continue;
        if (!mouse->left_button || !state->open || !win ||
            lv_obj_has_flag(win, LV_OBJ_FLAG_HIDDEN)) {
            state->drag_active = false;
            continue;
        }
        int32_t dx = mouse->x - state->drag_start_mouse_x;
        int32_t dy = mouse->y - state->drag_start_mouse_y;
        /* Filter tiny differences between the hit-test sample and PS/2 poll;
           a stationary click should never reposition a window. */
        if (!state->drag_moved) {
            if (dx > 5 || dx < -5 || dy > 5 || dy < -5)
                state->drag_moved = true;
            else
                continue;
        }
        int32_t px = state->drag_start_x + dx;
        int32_t py = state->drag_start_y + dy;
        int32_t max_x = (int32_t)fb->width - lv_obj_get_width(win);
        int32_t max_y = (int32_t)fb->height - TASKBAR_HEIGHT - lv_obj_get_height(win);
        if (max_x < 0) max_x = 0;
        if (max_y < 0) max_y = 0;
        if (px < 0) px = 0;
        if (py < 0) py = 0;
        if (px > max_x) px = max_x;
        if (py > max_y) py = max_y;
        lv_obj_set_pos(win, (lv_coord_t)px, (lv_coord_t)py);
    }
}

static void win_focus_cb(lv_event_t* e) {
    int id = (int)(uintptr_t)lv_event_get_user_data(e);
    win_activate(id);
}

void GuiCloseApp(OBSIN_APP_ID app_id) {
    int id = (int)app_id;
    if (id < 0 || id >= APP_COUNT) return;
    if (g_fullscreen_app == id) win_restore_fullscreen(id);
    AppOnWindowClosed(app_id);
    if (g_windows[id].win) {
        lv_anim_del(g_windows[id].win, NULL);
        lv_obj_del(g_windows[id].win);
        g_windows[id].win = NULL;
    }
    g_windows[id].titlebar = NULL;
    g_windows[id].content = NULL;
    g_windows[id].open = false;
    g_windows[id].minimized = false;
    g_windows[id].maximized = false;
    if (g_active_app == id) {
        g_active_app = -1;
        for (int i = 0; i < APP_COUNT; i++) {
            if (g_windows[i].open && !g_windows[i].minimized) {
                g_active_app = i;
                break;
            }
        }
    }
}

static void win_close_cb(lv_event_t* e) {
    int id = (int)(uintptr_t)lv_event_get_user_data(e);
    GuiCloseApp((OBSIN_APP_ID)id);
}

static void win_min_cb(lv_event_t* e) {
    int id = (int)(uintptr_t)lv_event_get_user_data(e);
    if (g_windows[id].win) {
        lv_obj_add_flag(g_windows[id].win, LV_OBJ_FLAG_HIDDEN);
        g_windows[id].minimized = true;
        if (g_active_app == id) g_active_app = -1;
    }
}

static void win_restore_fullscreen(int id) {
    if (id < 0 || id >= APP_COUNT) return;
    OBSIN_WINDOW* w = &g_windows[id];
    if (!w->win || !w->maximized) return;

    const OBSIN_PALETTE* pal = GuiGetPalette();
    lv_obj_clear_flag(w->titlebar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(w->win, w->saved_x, w->saved_y);
    lv_obj_set_size(w->win, w->saved_w, w->saved_h);
    lv_obj_set_style_radius(w->win, 10, 0);
    lv_obj_set_style_border_width(w->win, 1, 0);
    lv_obj_set_style_border_color(w->win, lv_color_hex(pal->border), 0);
    if (w->content) {
        lv_obj_set_pos(w->content, 0, 34);
        lv_obj_set_size(w->content, lv_pct(100), w->saved_h - 36);
    }
    w->maximized = false;
    AppWindowGeometryChanged((OBSIN_APP_ID)id);
    if (g_fullscreen_btn) lv_obj_add_flag(g_fullscreen_btn, LV_OBJ_FLAG_HIDDEN);
    g_fullscreen_app = -1;
    if (g_taskbar) lv_obj_clear_flag(g_taskbar, LV_OBJ_FLAG_HIDDEN);
}

static void fullscreen_restore_cb(lv_event_t* e) {
    UNUSED(e);
    win_restore_fullscreen(g_fullscreen_app);
}

static void win_max_cb(lv_event_t* e) {
    int id = (int)(uintptr_t)lv_event_get_user_data(e);
    if (id < 0 || id >= APP_COUNT) return;
    OBSIN_WINDOW* w = &g_windows[id];
    if (!w->win) return;
    FB_INFO* fb = DrvFbGetInfo();
    const OBSIN_PALETTE* pal = GuiGetPalette();

    if (w->maximized) {
        win_restore_fullscreen(id);
    } else {
        if (g_fullscreen_app >= 0 && g_fullscreen_app != id) {
            win_restore_fullscreen(g_fullscreen_app);
        }
        w->saved_x = lv_obj_get_x(w->win);
        w->saved_y = lv_obj_get_y(w->win);
        w->saved_w = lv_obj_get_width(w->win);
        w->saved_h = lv_obj_get_height(w->win);
        lv_obj_set_pos(w->win, 0, 0);
        lv_obj_set_size(w->win, (lv_coord_t)fb->width, (lv_coord_t)fb->height);
        lv_obj_set_style_radius(w->win, 0, 0);
        lv_obj_set_style_border_width(w->win, 0, 0);
        lv_obj_add_flag(w->titlebar, LV_OBJ_FLAG_HIDDEN);
        if (w->content) {
            lv_obj_set_pos(w->content, 0, 0);
            lv_obj_set_size(w->content, lv_pct(100), (lv_coord_t)fb->height);
        }
        w->maximized = true;
        g_fullscreen_app = id;
        AppWindowGeometryChanged((OBSIN_APP_ID)id);

        if (g_taskbar) lv_obj_add_flag(g_taskbar, LV_OBJ_FLAG_HIDDEN);
        if (g_start_menu) lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
        if (g_cc_panel) lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);
        if (!g_fullscreen_btn) {
            g_fullscreen_btn = GuiCreateButton(g_desktop);
            lv_obj_set_size(g_fullscreen_btn, 26, 22);
            lv_obj_align(g_fullscreen_btn, LV_ALIGN_TOP_MID, 0, 3);
            lv_obj_set_style_bg_color(g_fullscreen_btn, lv_color_hex(pal->surface_3), 0);
            lv_obj_set_style_radius(g_fullscreen_btn, 11, 0);
            lv_obj_set_style_border_width(g_fullscreen_btn, 0, 0);
            lv_obj_add_event_cb(g_fullscreen_btn, fullscreen_restore_cb, LV_EVENT_CLICKED, NULL);
            lv_obj_t* plus = lv_label_create(g_fullscreen_btn);
            lv_label_set_text(plus, "+");
            lv_obj_set_style_text_color(plus, lv_color_hex(pal->text), 0);
            lv_obj_center(plus);
        }
        lv_obj_clear_flag(g_fullscreen_btn, LV_OBJ_FLAG_HIDDEN);
    }
    win_activate(id);
}

lv_obj_t* GuiCreateWindowFrame(OBSIN_APP_ID id, const char* title,
                               lv_coord_t x, lv_coord_t y,
                               lv_coord_t w, lv_coord_t h) {
    OBSIN_WINDOW* dw = &g_windows[id];
    if (dw->open && dw->win) {
        bool was_minimized = dw->minimized;
        lv_obj_clear_flag(dw->win, LV_OBJ_FLAG_HIDDEN);
        dw->minimized = false;
        win_activate((int)id);
        if (was_minimized) window_animate_open(dw->win, lv_obj_get_y(dw->win));
        return NULL;
    }

    const OBSIN_PALETTE* pal = GuiGetPalette();
    FB_INFO* fb = DrvFbGetInfo();
    if (w > (lv_coord_t)fb->width - 20) w = (lv_coord_t)fb->width - 20;
    if (h > (lv_coord_t)(fb->height - TASKBAR_HEIGHT - 16)) {
        h = (lv_coord_t)(fb->height - TASKBAR_HEIGHT - 16);
    }
    if (x + w > (lv_coord_t)fb->width) x = (lv_coord_t)fb->width - w - 10;
    if (y + h > (lv_coord_t)(fb->height - TASKBAR_HEIGHT)) {
        y = (lv_coord_t)(fb->height - TASKBAR_HEIGHT - h - 8);
    }
    if (x < 0) x = 8;
    if (y < 0) y = 8;

    lv_obj_t* win = lv_obj_create(g_desktop);
    lv_obj_set_pos(win, x, y);
    lv_obj_set_size(win, w, h);
    lv_obj_set_style_pad_all(win, 0, 0);
    lv_obj_set_style_radius(win, 10, 0);
    lv_obj_set_style_bg_color(win, lv_color_hex(pal->surface), 0);
    lv_obj_set_style_border_width(win, 1, 0);
    lv_obj_set_style_border_color(win, lv_color_hex(pal->border), 0);
    lv_obj_clear_flag(win, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(win, win_focus_cb, LV_EVENT_PRESSED, (void*)(uintptr_t)id);

    lv_obj_t* titlebar = lv_obj_create(win);
    lv_obj_set_size(titlebar, lv_pct(100), 34);
    lv_obj_set_pos(titlebar, 0, 0);
    set_vertical_gradient(titlebar, TASKBAR_GRAD_COLOR, TASKBAR_COLOR);
    lv_obj_set_style_border_color(titlebar, lv_color_hex(TASKBAR_BORDER), 0);
    lv_obj_set_style_radius(titlebar, 0, 0);
    lv_obj_set_style_border_width(titlebar, 0, 0);
    lv_obj_set_style_pad_all(titlebar, 6, 0);
    lv_obj_clear_flag(titlebar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(titlebar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(titlebar, win_drag_cb, LV_EVENT_PRESSED, (void*)(uintptr_t)id);
    lv_obj_add_event_cb(titlebar, win_drag_cb, LV_EVENT_RELEASED, (void*)(uintptr_t)id);

    lv_obj_t* lbl = lv_label_create(titlebar);
    lv_label_set_text(lbl, title);
    lv_obj_set_style_text_color(lbl, lv_color_hex(pal->text), 0);
    lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 6, 0);

    lv_obj_t* btn_close = GuiCreateButton(titlebar);
    lv_obj_set_size(btn_close, 26, 22);
    lv_obj_align(btn_close, LV_ALIGN_RIGHT_MID, -2, 0);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(pal->danger), 0);
    lv_obj_set_style_radius(btn_close, 6, 0);
    lv_obj_add_event_cb(btn_close, win_close_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)id);
    lv_obj_t* lx = lv_label_create(btn_close);
    lv_label_set_text(lx, "X");
    lv_obj_set_style_text_color(lx, lv_color_hex(pal->text), 0);
    lv_obj_center(lx);

    lv_obj_t* btn_max = GuiCreateButton(titlebar);
    lv_obj_set_size(btn_max, 26, 22);
    lv_obj_align(btn_max, LV_ALIGN_RIGHT_MID, -32, 0);
    lv_obj_set_style_bg_color(btn_max, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_radius(btn_max, 6, 0);
    lv_obj_add_event_cb(btn_max, win_max_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)id);
    lv_obj_t* lmax = lv_label_create(btn_max);
    lv_label_set_text(lmax, "[]");
    lv_obj_set_style_text_color(lmax, lv_color_hex(pal->text), 0);
    lv_obj_center(lmax);

    lv_obj_t* btn_min = GuiCreateButton(titlebar);
    lv_obj_set_size(btn_min, 26, 22);
    lv_obj_align(btn_min, LV_ALIGN_RIGHT_MID, -62, 0);
    lv_obj_set_style_bg_color(btn_min, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_radius(btn_min, 6, 0);
    lv_obj_add_event_cb(btn_min, win_min_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)id);
    lv_obj_t* lmin = lv_label_create(btn_min);
    lv_label_set_text(lmin, "_");
    lv_obj_set_style_text_color(lmin, lv_color_hex(pal->text), 0);
    lv_obj_center(lmin);

    lv_obj_t* content = lv_obj_create(win);
    lv_obj_set_pos(content, 0, 34);
    lv_obj_set_size(content, lv_pct(100), h - 36);
    lv_obj_set_style_bg_color(content, lv_color_hex(pal->surface), 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_radius(content, 0, 0);
    lv_obj_set_style_pad_all(content, 10, 0);
    lv_obj_add_event_cb(content, win_focus_cb, LV_EVENT_PRESSED, (void*)(uintptr_t)id);

    dw->open = true;
    dw->drag_active = false;
    dw->minimized = false;
    dw->maximized = false;
    dw->win = win;
    dw->titlebar = titlebar;
    dw->content = content;
    window_animate_open(win, y);
    win_activate((int)id);
    return content;
}

void GuiFocusObject(lv_obj_t* obj) {
    if (g_kbd_group && obj) {
        lv_group_add_obj(g_kbd_group, obj);
        lv_group_focus_obj(obj);
    }
}

bool GuiIsWindowOpen(OBSIN_APP_ID id) {
    return (id < APP_COUNT) && g_windows[id].open;
}

bool GuiIsWindowActive(OBSIN_APP_ID id) {
    return (g_active_app == (int)id) && g_windows[id].open && !g_windows[id].minimized;
}

void GuiOpenApp(OBSIN_APP_ID app_id) {
    if (g_fullscreen_app >= 0 && g_fullscreen_app != (int)app_id) {
        win_restore_fullscreen(g_fullscreen_app);
    }
    if (g_start_menu && !lv_obj_has_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
        set_start_menu_keyboard(false);
    }
    if (g_cc_panel) lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);

    switch (app_id) {
        case APP_MY_COMPUTER: AppOpenFiles(); break;
        case APP_NOTEPAD:    AppOpenNotepad(); break;
        case APP_CMD:        AppOpenTerminal(); break;
        case APP_CALCULATOR: AppOpenCalculator(); break;
        case APP_SNAKE:      AppOpenSnake(); break;
        case APP_ABOUT:      AppOpenSettings(); break;
        case APP_C_COMPILER: AppOpenCCompiler(); break;
        case APP_BROWSER:    AppOpenBrowser(); break;
        default: break;
    }
}

const OBSIN_PALETTE* GuiGetPalette(void) {
    return &g_palettes[g_theme];
}

OBSIN_THEME GuiGetTheme(void) {
    return g_theme;
}

const char* GuiGetThemeName(OBSIN_THEME theme) {
    if (theme >= THEME_COUNT) return "Dark";
    return g_theme_names[theme];
}

void GuiSelectTheme(OBSIN_THEME theme) {
    if (theme >= THEME_COUNT) theme = THEME_DARK;
    g_theme = theme;
    const OBSIN_PALETTE* pal = &g_palettes[g_theme];

    if (g_desktop) lv_obj_set_style_bg_color(g_desktop, lv_color_hex(pal->bg_desktop), 0);
    if (g_taskbar) {
        set_vertical_gradient(g_taskbar, TASKBAR_GRAD_COLOR, TASKBAR_COLOR);
        lv_obj_set_style_border_color(g_taskbar, lv_color_hex(TASKBAR_BORDER), 0);
        lv_obj_set_style_border_width(g_taskbar, 2, 0);
    }
    if (g_start_btn) {
        style_taskbar_control(g_start_btn, 0x383838, TASKBAR_COLOR, 6);
    }
    if (g_tray_clock) lv_obj_set_style_text_color(g_tray_clock, lv_color_hex(pal->text), 0);
    if (g_start_menu) {
        set_vertical_gradient(g_start_menu, TASKBAR_GRAD_COLOR, TASKBAR_COLOR);
        lv_obj_set_style_border_color(g_start_menu, lv_color_hex(TASKBAR_BORDER), 0);
    }
    if (g_cc_panel) {
        lv_obj_set_style_bg_color(g_cc_panel, lv_color_hex(pal->surface), 0);
        lv_obj_set_style_border_color(g_cc_panel, lv_color_hex(pal->border), 0);
    }
    if (g_cc_theme_lbl) {
        lv_label_set_text_fmt(g_cc_theme_lbl, "Theme: %s", GuiGetThemeName(g_theme));
    }

    for (int i = 0; i < APP_COUNT; i++) {
        if (g_desktop_icons[i]) {
            lv_obj_set_style_bg_opa(g_desktop_icons[i], LV_OPA_TRANSP, 0);
        }
        if (g_windows[i].win) {
            lv_obj_set_style_bg_color(g_windows[i].win, lv_color_hex(pal->surface), 0);
            lv_obj_set_style_border_color(g_windows[i].win, lv_color_hex(pal->border), 0);
        }
        if (g_windows[i].titlebar) {
            set_vertical_gradient(g_windows[i].titlebar, TASKBAR_GRAD_COLOR,
                                  TASKBAR_COLOR);
            lv_obj_set_style_border_color(g_windows[i].titlebar,
                                          lv_color_hex(TASKBAR_BORDER), 0);
        }
        if (g_windows[i].content && i != APP_CMD && i != APP_MUSIC) {
            lv_obj_set_style_bg_color(g_windows[i].content, lv_color_hex(pal->surface), 0);
        }
    }
    CfgSetCurrent((uint8_t)g_theme, g_brightness, g_volume);
}

void GuiSetBrightness(uint8_t level) {
    if (level < 4) level = 4;
    if (level > 20) level = 20;
    g_brightness = level;
    if (g_dim_overlay) {

        lv_opa_t opa = (lv_opa_t)((20U - g_brightness) * 11U);
        lv_obj_set_style_bg_opa(g_dim_overlay, opa, 0);
    }
    if (g_cc_bright_slider) {
        lv_slider_set_value(g_cc_bright_slider, g_brightness, LV_ANIM_OFF);
    }
    CfgSetCurrent((uint8_t)g_theme, g_brightness, g_volume);
}

uint8_t GuiGetBrightness(void) {
    return g_brightness;
}

void GuiSetVolume(uint8_t level) {
    if (level > 20) level = 20;
    g_volume = level;
    DrvSoundSetEnabled(level > 0);
    if (g_cc_sound_lbl) {
        lv_label_set_text_fmt(g_cc_sound_lbl, "Sound: %s", (level > 0) ? "ON" : "MUTE");
    }
    if (g_tray_sound) lv_label_set_text(g_tray_sound, level > 0 ? "SND ON" : "SND OFF");
    CfgSetCurrent((uint8_t)g_theme, g_brightness, g_volume);
}

uint8_t GuiGetVolume(void) {
    return g_volume;
}

void GuiLock(void) {
    if (g_start_menu) lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
    if (g_cc_panel) lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);
    if (g_lock_screen) {
        g_locked = true;
        lv_obj_clear_flag(g_lock_screen, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_lock_screen);
    }
}

void GuiUnlock(void) {
    if (g_lock_screen) {
        g_locked = false;
        lv_obj_add_flag(g_lock_screen, LV_OBJ_FLAG_HIDDEN);
    }
}

bool GuiIsLocked(void) {
    return g_locked;
}

static void desktop_icon_cb(lv_event_t* e) {
    OBSIN_APP_ID id = (OBSIN_APP_ID)(uintptr_t)lv_event_get_user_data(e);
    GuiOpenApp(id);
}

static void set_start_menu_keyboard(bool enabled) {
    if (!g_kbd_group) return;
    for (int i = 0; i < USER_APP_COUNT; i++) {
        if (!g_start_app_items[i]) continue;
        if (enabled) lv_group_add_obj(g_kbd_group, g_start_app_items[i]);
        else lv_group_remove_obj(g_start_app_items[i]);
    }
    for (int i = 0; i < 4; i++) {
        if (!g_start_utility_items[i]) continue;
        if (enabled) lv_group_add_obj(g_kbd_group, g_start_utility_items[i]);
        else lv_group_remove_obj(g_start_utility_items[i]);
    }
}

static void start_btn_cb(lv_event_t* e) {
    UNUSED(e);
    if (g_cc_panel) lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);
    if (lv_obj_has_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN)) {
        lv_coord_t menu_y = lv_obj_get_y(g_start_menu);
        lv_obj_clear_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
        window_animate_open(g_start_menu, menu_y);
        lv_obj_move_foreground(g_start_menu);
        set_start_menu_keyboard(true);
        if (g_start_first_item) lv_group_focus_obj(g_start_first_item);
    } else {
        lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
        set_start_menu_keyboard(false);
        if (g_start_btn) lv_group_focus_obj(g_start_btn);
    }
}

static void desktop_context_hide(void) {
    if (g_desktop_context) lv_obj_add_flag(g_desktop_context, LV_OBJ_FLAG_HIDDEN);
}

static void desktop_context_close_cb(lv_event_t* e) {
    UNUSED(e);
    desktop_context_hide();
}

static void desktop_context_files_cb(lv_event_t* e) {
    UNUSED(e);
    desktop_context_hide();
    GuiOpenApp(APP_MY_COMPUTER);
}

static void desktop_context_control_cb(lv_event_t* e) {
    UNUSED(e);
    desktop_context_hide();
    if (g_start_menu) lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
    if (g_cc_panel) {
        lv_obj_clear_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_cc_panel);
    }
}

static void desktop_context_button(lv_obj_t* parent, const char* text,
                                   lv_coord_t x, lv_coord_t y, lv_coord_t w,
                                   lv_event_cb_t cb, const OBSIN_PALETTE* pal) {
    lv_obj_t* button = GuiCreateButton(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, 28);
    lv_obj_set_style_bg_color(button, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_border_color(button, lv_color_hex(pal->border), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
}

static void desktop_context_show(int32_t x, int32_t y) {
    if (!g_desktop_context) return;
    FB_INFO* fb = DrvFbGetInfo();
    if (g_start_menu) lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
    if (g_cc_panel) lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);
    lv_coord_t menu_w = 244, menu_h = 106;
    if (x + menu_w > (int32_t)fb->width) x = (int32_t)fb->width - menu_w;
    if (y + menu_h > (int32_t)(fb->height - TASKBAR_HEIGHT))
        y = (int32_t)(fb->height - TASKBAR_HEIGHT - menu_h);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    lv_obj_set_pos(g_desktop_context, (lv_coord_t)x, (lv_coord_t)y);
    lv_obj_clear_flag(g_desktop_context, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_desktop_context);
}

static void desktop_context_right_click(void) {
    if (g_locked || (g_desktop_context &&
        !lv_obj_has_flag(g_desktop_context, LV_OBJ_FLAG_HIDDEN))) return;
    MOUSE_STATE mouse;
    DrvMouseGetState(&mouse);
    FB_INFO* fb = DrvFbGetInfo();
    if (mouse.y < 0 || mouse.y >= (int32_t)(fb->height - TASKBAR_HEIGHT)) return;
    for (int i = 0; i < APP_COUNT; i++) {
        lv_obj_t* win = g_windows[i].win;
        if (!g_windows[i].open || !win || lv_obj_has_flag(win, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_area_t area;
        lv_obj_get_coords(win, &area);
        if (mouse.x >= area.x1 && mouse.x <= area.x2 &&
            mouse.y >= area.y1 && mouse.y <= area.y2) return;
    }
    desktop_context_show(mouse.x, mouse.y);
}

static void cc_theme_cb(lv_event_t* e) {
    UNUSED(e);
    GuiSelectTheme((OBSIN_THEME)((g_theme + 1) % THEME_COUNT));
    CfgSave((uint8_t)g_theme, g_brightness, g_volume);
}

static void cc_sound_cb(lv_event_t* e) {
    UNUSED(e);
    GuiSetVolume(g_volume > 0 ? 0 : 10);
    if (g_volume > 0) DrvSoundBeep();
    if (g_tray_sound) lv_label_set_text(g_tray_sound, g_volume > 0 ? "SND ON" : "SND OFF");
    CfgSave((uint8_t)g_theme, g_brightness, g_volume);
}

static void tray_sound_cb(lv_event_t* e) {
    cc_sound_cb(e);
}

bool GuiAppHasRootAccess(OBSIN_APP_ID app_id) {
    return app_id == APP_MY_COMPUTER && g_files_root_granted;
}

static void root_access_checkbox_cb(lv_event_t* e) {
    lv_obj_t* checkbox = lv_event_get_target(e);
    g_files_root_granted = lv_obj_has_state(checkbox, LV_STATE_CHECKED);
    AppRefreshFiles();
    if (g_root_access_status) {
        lv_label_set_text(g_root_access_status, g_files_root_granted ?
            "Files create, edit, and delete enabled this session." :
            "Files create, edit, and delete are disabled.");
    }
}

static void root_access_drag_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_PRESSED || !g_root_access_window) return;
    lv_point_t point;
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) {
        lv_indev_get_point(indev, &point);
    } else {
        MOUSE_STATE mouse;
        DrvMouseGetState(&mouse);
        point.x = (lv_coord_t)mouse.x;
        point.y = (lv_coord_t)mouse.y;
    }
    g_root_drag_active = true;
    g_root_drag_moved = false;
    g_root_drag_mouse_x = point.x;
    g_root_drag_mouse_y = point.y;
    g_root_drag_start_x = lv_obj_get_x(g_root_access_window);
    g_root_drag_start_y = lv_obj_get_y(g_root_access_window);
    lv_obj_move_foreground(g_root_access_window);
}

static void root_access_close_cb(lv_event_t* e) {
    UNUSED(e);
    if (g_root_access_window) lv_obj_add_flag(g_root_access_window, LV_OBJ_FLAG_HIDDEN);
}

static void root_access_open_cb(lv_event_t* e) {
    UNUSED(e);
    if (!g_root_access_window) {
        const OBSIN_PALETTE* pal = GuiGetPalette();
        g_root_access_window = lv_obj_create(g_desktop);
        lv_obj_set_size(g_root_access_window, 430, 254);
        lv_obj_center(g_root_access_window);
        lv_obj_set_style_bg_color(g_root_access_window, lv_color_hex(pal->surface), 0);
        lv_obj_set_style_border_color(g_root_access_window, lv_color_hex(pal->border), 0);
        lv_obj_set_style_pad_all(g_root_access_window, 16, 0);
        lv_obj_clear_flag(g_root_access_window, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* titlebar = lv_obj_create(g_root_access_window);
        lv_obj_set_pos(titlebar, 0, 0);
        lv_obj_set_size(titlebar, 398, 30);
        lv_obj_set_style_bg_opa(titlebar, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(titlebar, 0, 0);
        lv_obj_set_style_pad_all(titlebar, 0, 0);
        lv_obj_clear_flag(titlebar, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(titlebar, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(titlebar, root_access_drag_cb, LV_EVENT_PRESSED, NULL);
        lv_obj_t* title = lv_label_create(titlebar);
        lv_label_set_text(title, "Application root access — drag to move");
        lv_obj_set_style_text_color(title, lv_color_hex(pal->text), 0);
        lv_obj_set_pos(title, 4, 4);

        lv_obj_t* warning = lv_label_create(g_root_access_window);
        lv_label_set_text(warning,
            "Session-only callback identity; apps still share kernel memory.\n"
            "This is not a security boundary against malicious built-in code.");
        lv_label_set_long_mode(warning, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(warning, 390);
        lv_obj_set_style_text_color(warning, lv_color_hex(pal->warn), 0);
        lv_obj_set_pos(warning, 4, 35);

        lv_obj_t* files = lv_checkbox_create(g_root_access_window);
        lv_checkbox_set_text(files, "Allow Files app to create, edit, and delete (session only)");
        lv_obj_set_pos(files, 4, 100);
        if (g_files_root_granted) lv_obj_add_state(files, LV_STATE_CHECKED);
        lv_obj_add_event_cb(files, root_access_checkbox_cb, LV_EVENT_VALUE_CHANGED, NULL);

        g_root_access_status = lv_label_create(g_root_access_window);
        lv_obj_set_style_text_color(g_root_access_status, lv_color_hex(pal->text_dim), 0);
        lv_obj_set_pos(g_root_access_status, 4, 145);
        lv_label_set_text(g_root_access_status, g_files_root_granted ?
            "Files create, edit, and delete enabled this session." :
            "Files create, edit, and delete are disabled.");

        lv_obj_t* close = GuiCreateButton(g_root_access_window);
        lv_obj_set_size(close, 82, 30);
        lv_obj_align(close, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        style_taskbar_control(close, 0x333333, 0x242424, 6);
        lv_obj_add_event_cb(close, root_access_close_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t* close_label = lv_label_create(close);
        lv_label_set_text(close_label, "Done");
        lv_obj_center(close_label);
    }
    lv_obj_clear_flag(g_root_access_window, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_root_access_window);
    if (g_start_menu) lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);
    set_start_menu_keyboard(false);
}

static void network_notice_drag_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_PRESSED || !g_network_notice) return;
    lv_point_t point;
    lv_indev_t* indev = lv_indev_get_act();
    if (indev) {
        lv_indev_get_point(indev, &point);
    } else {
        MOUSE_STATE mouse;
        DrvMouseGetState(&mouse);
        point.x = (lv_coord_t)mouse.x;
        point.y = (lv_coord_t)mouse.y;
    }
    g_network_drag_active = true;
    g_network_drag_moved = false;
    g_network_drag_mouse_x = point.x;
    g_network_drag_mouse_y = point.y;
    g_network_drag_start_x = lv_obj_get_x(g_network_notice);
    g_network_drag_start_y = lv_obj_get_y(g_network_notice);
}

static void panel_drag_update(lv_obj_t* panel, bool* active, bool* moved,
                              int32_t start_mouse_x, int32_t start_mouse_y,
                              lv_coord_t start_x, lv_coord_t start_y,
                              const MOUSE_STATE* mouse) {
    if (!*active) return;
    if (!panel || lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN) || !mouse->left_button) {
        *active = false;
        return;
    }
    FB_INFO* fb = DrvFbGetInfo();
    int32_t max_x = (int32_t)fb->width - lv_obj_get_width(panel);
    int32_t max_y = (int32_t)fb->height - TASKBAR_HEIGHT - lv_obj_get_height(panel);
    int32_t dx = mouse->x - start_mouse_x;
    int32_t dy = mouse->y - start_mouse_y;
    if (!*moved) {
        if (dx > 5 || dx < -5 || dy > 5 || dy < -5)
            *moved = true;
        else
            return;
    }
    int32_t x = start_x + dx;
    int32_t y = start_y + dy;
    if (max_x < 0) max_x = 0;
    if (max_y < 0) max_y = 0;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > max_x) x = max_x;
    if (y > max_y) y = max_y;
    lv_obj_set_pos(panel, (lv_coord_t)x, (lv_coord_t)y);
}

static void floating_panels_drag_update(const MOUSE_STATE* mouse) {
    panel_drag_update(g_root_access_window, &g_root_drag_active, &g_root_drag_moved,
                      g_root_drag_mouse_x, g_root_drag_mouse_y,
                      g_root_drag_start_x, g_root_drag_start_y, mouse);
    panel_drag_update(g_network_notice, &g_network_drag_active, &g_network_drag_moved,
                      g_network_drag_mouse_x, g_network_drag_mouse_y,
                      g_network_drag_start_x, g_network_drag_start_y, mouse);
}

static void internet_check_done(int result, const char* response,
                                size_t response_length, void* user_data) {
    UNUSED(user_data);
    g_internet_check_pending = false;
    g_internet_check_result_shown = true;
    if (result != 0 || !response || response_length < 12 ||
        memcmp(response, "HTTP/", 5) != 0) {
        if (g_network_message)
            lv_label_set_text_fmt(g_network_message,
                "HTTPS internet check failed (network/TLS/HTTP error %d). A DHCP lease by itself is not proof of Internet access.",
                result);
        return;
    }

    size_t i = 5;
    while (i < response_length && response[i] != ' ') i++;
    while (i < response_length && response[i] == ' ') i++;
    if (i + 3 > response_length || response[i] < '0' || response[i] > '9' ||
        response[i + 1] < '0' || response[i + 1] > '9' ||
        response[i + 2] < '0' || response[i + 2] > '9') {
        if (g_network_message)
            lv_label_set_text(g_network_message,
                "HTTPS completed but the server response status could not be parsed.");
        return;
    }
    unsigned status = (unsigned)(response[i] - '0') * 100U +
                      (unsigned)(response[i + 1] - '0') * 10U +
                      (unsigned)(response[i + 2] - '0');
    if (g_network_message) {
        if (status >= 200 && status < 600)
            lv_label_set_text_fmt(g_network_message,
                "Internet verified: DNS, TCP, certificate-checked HTTPS and HTTP %u from letsencrypt.org succeeded over the active wired/QEMU e1000 link. This does not test AX200 Wi-Fi.",
                status);
        else
            lv_label_set_text_fmt(g_network_message,
                "HTTPS reached letsencrypt.org but returned unexpected HTTP status %u.", status);
    }
}

static void internet_check_cb(lv_event_t* e) {
    UNUSED(e);
    if (g_internet_check_pending) return;
    g_internet_check_pending = true;
    g_internet_check_result_shown = false;
    if (g_network_message)
        lv_label_set_text(g_network_message,
            "Testing DNS and certificate-verified HTTPS to letsencrypt.org...");
    if (!NetHttpGet("https://letsencrypt.org/", internet_check_done, NULL)) {
        g_internet_check_pending = false;
        g_internet_check_result_shown = true;
        if (g_network_message)
            lv_label_set_text(g_network_message,
                "Internet test could not start: check for a DHCP lease, valid clock, and no other active browser request on the wired/QEMU e1000 link.");
    }
}

static size_t wifi_scan_append(char* output, size_t capacity, size_t used,
                               const char* text) {
    if (!output || !text || used >= capacity) return used;
    while (*text && used + 1U < capacity) output[used++] = *text++;
    output[used] = '\0';
    return used;
}

static void wifi_scan_refresh_label(bool success) {
    static char text[1536];
    if (!g_network_wifi_scan_label) return;
    text[0] = '\0';
    size_t used = 0;
    if (!success) {
        lv_label_set_text(g_network_wifi_scan_label,
                          "Scan failed. Firmware or radio behavior is unverified.");
        return;
    }

    size_t total = g_ax200_scan_station_initialized
        ? g_ax200_scan_station.scan_count : 0;
    if (total == 0) {
        lv_label_set_text(g_network_wifi_scan_label,
                          "Scan complete: no APs reported.");
        return;
    }
    size_t count = total;
    if (count > WIFI_SCAN_DISPLAY_MAX) {
        char summary[48];
        int written = snprintf(summary, sizeof(summary),
                               "Showing %u of %u APs:\n",
                               (unsigned)WIFI_SCAN_DISPLAY_MAX,
                               (unsigned)total);
        if (written > 0)
            used = wifi_scan_append(text, sizeof(text), used, summary);
        count = WIFI_SCAN_DISPLAY_MAX;
    }

    for (size_t i = 0; i < count && used + 8U < sizeof(text); ++i) {
        const WIFI_STATION_SCAN_RESULT* result =
            &g_ax200_scan_station.scan_results[i];
        const WIFI_BSS_INFO* bss = &result->bss;
        int8_t rssi = result->rssi_dbm;
        char prefix[24];
        int written = snprintf(prefix, sizeof(prefix), "%u. ",
                               (unsigned)(i + 1U));
        if (written < 0) continue;
        used = wifi_scan_append(text, sizeof(text), used, prefix);
        if (bss->ssid_length == 0) {
            used = wifi_scan_append(text, sizeof(text), used, "<hidden>");
        } else {
            for (uint8_t j = 0; j < bss->ssid_length &&
                                used + 1U < sizeof(text); ++j) {
                uint8_t ch = bss->ssid[j];
                text[used++] = (ch >= 0x20U && ch <= 0x7EU)
                    ? (char)ch : '?';
            }
            text[used] = '\0';
        }
        char suffix[48];
        written = snprintf(suffix, sizeof(suffix), "  %d dBm  %s\n",
                           (int)rssi,
                           bss->wpa2_psk_ccmp ? "WPA2-PSK" :
                           (bss->privacy ? "secured" : "open"));
        if (written > 0)
            used = wifi_scan_append(text, sizeof(text), used, suffix);
    }
    lv_label_set_text(g_network_wifi_scan_label,
                      used ? text : "Scan complete: no displayable APs.");
}

static bool wifi_scan_station_init(void) {
    if (g_ax200_scan_station_initialized) return true;
    WIFI_STATION_RADIO_OPS radio = {0};
    radio.start_scan = DrvWifiStationStartScan;
    const uint8_t scan_only_mac[6] = {0};
    if (!WifiStationInit(&g_ax200_scan_station, scan_only_mac, &radio, NULL) ||
        !DrvWifiBindStationRx(&g_ax200_scan_station))
        return false;
    g_ax200_scan_station_initialized = true;
    return true;
}

static void wifi_scan_cb(lv_event_t* e) {
    UNUSED(e);
    if (!DrvWifiAx200Present()) {
        if (g_network_wifi_scan_label)
            lv_label_set_text(g_network_wifi_scan_label,
                              "Intel AX200 is not detected.");
        return;
    }
    if (!wifi_scan_station_init() ||
        !WifiStationStartScan(&g_ax200_scan_station)) {
        if (g_network_wifi_scan_label)
            lv_label_set_text(g_network_wifi_scan_label,
                "Could not start scan. Check firmware/NVM state and command versions.");
        return;
    }
    if (g_network_wifi_scan_label)
        lv_label_set_text(g_network_wifi_scan_label,
                          "Passive scan running on 2.4 GHz channels 1–13...");
}

static void network_notice_close_cb(lv_event_t* e) {
    UNUSED(e);
    if (g_network_notice) lv_obj_add_flag(g_network_notice, LV_OBJ_FLAG_HIDDEN);
}

static void tray_network_cb(lv_event_t* e) {
    UNUSED(e);
    if (!g_network_notice) return;
    g_internet_check_result_shown = false;
    lv_obj_clear_flag(g_network_notice, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_network_notice);
}

static void cc_bright_cb(lv_event_t* e) {
    lv_obj_t* slider = lv_event_get_target(e);
    int32_t val = lv_slider_get_value(slider);
    GuiSetBrightness((uint8_t)val);
    CfgSave((uint8_t)g_theme, g_brightness, g_volume);
}

static void lock_btn_cb(lv_event_t* e) {
    UNUSED(e);
    GuiLock();
}

static void unlock_click_cb(lv_event_t* e) {
    UNUSED(e);
    GuiUnlock();
}

static void reboot_cb(lv_event_t* e) { UNUSED(e); HalReboot(); }
static void shutdown_cb(lv_event_t* e) { UNUSED(e); HalShutdown(); }

static lv_obj_t* create_desktop_icon(const char* text, lv_coord_t x, lv_coord_t y,
                                     OBSIN_APP_ID id, uint32_t badge_col) {
    lv_obj_t* btn = GuiCreateButton(g_desktop);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, 100, 78);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 4, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, desktop_icon_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)id);

    uint32_t glyph_index = 0;
    for (; glyph_index < USER_APP_COUNT; glyph_index++) {
        if (g_user_app_ids[glyph_index] == id) break;
    }
    lv_obj_t* badge = lv_obj_create(btn);
    lv_obj_set_size(badge, 36, 36);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 2);
    lv_obj_set_style_bg_color(badge, lv_color_hex(badge_col), 0);
    lv_obj_set_style_border_width(badge, 0, 0);
    lv_obj_set_style_radius(badge, 8, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* glyph = lv_label_create(badge);
    lv_label_set_text(glyph, glyph_index < USER_APP_COUNT ? g_user_app_glyphs[glyph_index] : "?");
    lv_obj_set_style_text_color(glyph, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(glyph);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -2);
    return btn;
}

void GuiInit(void) {
    lv_init();

    FB_INFO* fb = DrvFbGetInfo();
    if (!fb || !fb->address || fb->width == 0 || fb->height == 0) {
        HalPrintf("[GUI] No usable framebuffer; GUI initialization aborted.\n");
        return;
    }

    /* Larger strips reduce tiled flush/copy overhead; fall back to smaller
     * buffers automatically if the kernel cannot spare the extra GUI memory. */
    const uint32_t max_buffer_pixels = 393216U; /* 1.5 MiB at LV_COLOR_DEPTH=32 */
    uint32_t draw_rows = fb->height < 256U ? fb->height : 256U;
    if ((uint64_t)fb->width * draw_rows > max_buffer_pixels)
        draw_rows = max_buffer_pixels / fb->width;
    if (draw_rows == 0) draw_rows = 1;

    uint32_t buf_pixels = fb->width * draw_rows;
    lv_color_t* buf1 = NULL;
    lv_color_t* buf2 = NULL;
    while (draw_rows > 0) {
        buf_pixels = fb->width * draw_rows;
        buf1 = (lv_color_t*)ExAllocatePool((size_t)buf_pixels * sizeof(lv_color_t));
        if (!buf1) {
            if (draw_rows == 1) break;
            draw_rows /= 2;
            continue;
        }
        buf2 = (lv_color_t*)ExAllocatePool((size_t)buf_pixels * sizeof(lv_color_t));
        if (!buf2) {
            HalPrintf("[GUI] Using a single draw buffer (%u rows).\n", draw_rows);
            break;
        }
        break;
    }
    if (!buf1) {
        HalPrintf("[GUI] Could not allocate framebuffer draw buffer.\n");
        return;
    }
    lv_disp_draw_buf_init(&g_draw_buf, buf1, buf2, buf_pixels);

    lv_disp_drv_init(&g_disp_drv);
    g_disp_drv.hor_res  = (lv_coord_t)fb->width;
    g_disp_drv.ver_res  = (lv_coord_t)fb->height;
    g_disp_drv.flush_cb = disp_flush_cb;
    g_disp_drv.draw_buf = &g_draw_buf;
    lv_disp_drv_register(&g_disp_drv);

    lv_indev_drv_init(&g_mouse_drv);
    g_mouse_drv.type    = LV_INDEV_TYPE_POINTER;
    g_mouse_drv.read_cb = mouse_read_cb;
    lv_indev_t* mouse_indev = lv_indev_drv_register(&g_mouse_drv);

    lv_obj_t* cursor = lv_obj_create(lv_layer_sys());
    lv_obj_set_size(cursor, 12, 12);
    lv_obj_set_style_bg_color(cursor, lv_color_hex(0x4F8CFF), 0);
    lv_obj_set_style_border_color(cursor, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(cursor, 2, 0);
    lv_obj_set_style_radius(cursor, 6, 0);
    lv_obj_clear_flag(cursor, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_indev_set_cursor(mouse_indev, cursor);

    g_kbd_group = lv_group_create();
    lv_indev_drv_init(&g_kbd_drv);
    g_kbd_drv.type    = LV_INDEV_TYPE_KEYPAD;
    g_kbd_drv.read_cb = kbd_read_cb;
    lv_indev_t* kbd_indev = lv_indev_drv_register(&g_kbd_drv);
    lv_indev_set_group(kbd_indev, g_kbd_group);

    /* Apply persisted theme before constructing the shared app surfaces. */
    g_theme      = (OBSIN_THEME)CfgGetTheme();
    g_brightness = CfgGetBrightness();
    g_volume     = CfgGetVolume();
    DrvSoundSetEnabled(g_volume > 0);
    const OBSIN_PALETTE* pal = GuiGetPalette();

    g_desktop = lv_scr_act();
    lv_obj_set_style_bg_color(g_desktop, lv_color_hex(pal->bg_desktop), 0);
    lv_obj_clear_flag(g_desktop, LV_OBJ_FLAG_SCROLLABLE);

    wallpaper_load();
    g_wallpaper_img = lv_img_create(g_desktop);
    lv_img_set_src(g_wallpaper_img, &g_wallpaper);
    uint32_t zoom_w = (fb->width * 256U + WALLPAPER_WIDTH - 1U) / WALLPAPER_WIDTH;
    uint32_t zoom_h = (fb->height * 256U + WALLPAPER_HEIGHT - 1U) / WALLPAPER_HEIGHT;
    uint32_t zoom = zoom_w > zoom_h ? zoom_w : zoom_h;
    if (zoom > 65535U) zoom = 65535U;
    lv_img_set_zoom(g_wallpaper_img, (uint16_t)zoom);
    /* LVGL zooms around the image center; center the unscaled object first. */
    lv_obj_set_pos(g_wallpaper_img,
        (lv_coord_t)(((int32_t)fb->width - WALLPAPER_WIDTH) / 2),
        (lv_coord_t)(((int32_t)fb->height - WALLPAPER_HEIGHT) / 2));
    lv_obj_clear_flag(g_wallpaper_img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < USER_APP_COUNT; i++) {
        OBSIN_APP_ID id = g_user_app_ids[i];
        int col = i % 2;
        int row = i / 2;
        g_desktop_icons[id] = create_desktop_icon(
            g_user_app_labels[i],
            (lv_coord_t)(20 + col * 114),
            (lv_coord_t)(20 + row * 84),
            id,
            g_user_app_colors[i]);
    }

    g_taskbar = lv_obj_create(g_desktop);
    lv_obj_set_pos(g_taskbar, 0, (lv_coord_t)(fb->height - TASKBAR_HEIGHT));
    lv_obj_set_size(g_taskbar, (lv_coord_t)fb->width, TASKBAR_HEIGHT);
    set_vertical_gradient(g_taskbar, TASKBAR_GRAD_COLOR, TASKBAR_COLOR);
    lv_obj_set_style_bg_opa(g_taskbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_taskbar, 2, 0);
    lv_obj_set_style_border_color(g_taskbar, lv_color_hex(TASKBAR_BORDER), 0);
    lv_obj_set_style_radius(g_taskbar, 0, 0);
    lv_obj_set_style_pad_all(g_taskbar, 5, 0);
    lv_obj_clear_flag(g_taskbar, LV_OBJ_FLAG_SCROLLABLE);

    g_start_btn = GuiCreateButton(g_taskbar);
    lv_obj_set_size(g_start_btn, 80, 32);
    lv_obj_align(g_start_btn, LV_ALIGN_TOP_MID, 0, -2);
    style_taskbar_control(g_start_btn, 0x383838, TASKBAR_COLOR, 6);
    lv_obj_add_event_cb(g_start_btn, start_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_group_add_obj(g_kbd_group, g_start_btn);
    lv_obj_t* slbl = lv_label_create(g_start_btn);
    lv_label_set_text(slbl, "Start");
    lv_obj_set_style_text_color(slbl, lv_color_hex(pal->text), 0);
    lv_obj_center(slbl);

    g_tray_clock = lv_label_create(g_taskbar);
    lv_obj_set_pos(g_tray_clock, 6, 2);
    lv_obj_set_size(g_tray_clock, 112, 38);
    lv_obj_set_style_text_font(g_tray_clock, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_tray_clock, lv_color_hex(pal->text), 0);
    lv_obj_set_style_text_align(g_tray_clock, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text_fmt(g_tray_clock, "%04u-%02u-%02u\n%02u:%02u",
                          HalClockYear(), HalClockMonth(), HalClockDay(),
                          HalClockHours(), HalClockMinutes());

    g_tray_battery = lv_label_create(g_taskbar);
    lv_obj_set_pos(g_tray_battery, (lv_coord_t)fb->width - 256, 0);
    lv_obj_set_size(g_tray_battery, 58, 42);
    lv_obj_set_style_text_font(g_tray_battery, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(g_tray_battery, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_style_text_align(g_tray_battery, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(g_tray_battery, "BAT N/A");

    g_tray_sound = lv_label_create(g_taskbar);
    lv_obj_set_pos(g_tray_sound, (lv_coord_t)fb->width - 192, 0);
    lv_obj_set_size(g_tray_sound, 58, 42);
    lv_obj_set_style_text_font(g_tray_sound, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(g_tray_sound, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_style_text_align(g_tray_sound, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(g_tray_sound, g_volume > 0 ? "SND ON" : "SND OFF");
    lv_obj_add_flag(g_tray_sound, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_tray_sound, tray_sound_cb, LV_EVENT_CLICKED, NULL);

    g_tray_network = GuiCreateButton(g_taskbar);
    lv_obj_set_pos(g_tray_network, (lv_coord_t)fb->width - 130, 0);
    lv_obj_set_size(g_tray_network, 78, 42);
    style_taskbar_control(g_tray_network, 0x303030, TASKBAR_COLOR, 6);
    lv_obj_set_style_text_color(g_tray_network, lv_color_hex(pal->text_dim), 0);
    lv_obj_add_event_cb(g_tray_network, tray_network_cb, LV_EVENT_CLICKED, NULL);
    g_network_label = lv_label_create(g_tray_network);
    lv_label_set_text(g_network_label, "Ethernet\nN/A");
    lv_obj_set_style_text_font(g_network_label, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(g_network_label, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_style_text_align(g_network_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(g_network_label);

    g_network_notice = lv_obj_create(g_desktop);
    lv_obj_set_size(g_network_notice, 380, 300);
    lv_obj_center(g_network_notice);
    set_vertical_gradient(g_network_notice, TASKBAR_GRAD_COLOR, TASKBAR_COLOR);
    lv_obj_set_style_bg_opa(g_network_notice, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_network_notice, 1, 0);
    lv_obj_set_style_border_color(g_network_notice, lv_color_hex(TASKBAR_BORDER), 0);
    lv_obj_set_style_outline_width(g_network_notice, 0, 0);
    lv_obj_set_style_shadow_width(g_network_notice, 0, 0);
    lv_obj_set_style_radius(g_network_notice, 10, 0);
    lv_obj_set_style_pad_all(g_network_notice, 12, 0);
    lv_obj_clear_flag(g_network_notice, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_network_notice, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* network_titlebar = lv_obj_create(g_network_notice);
    lv_obj_set_size(network_titlebar, 354, 26);
    lv_obj_set_pos(network_titlebar, 0, 0);
    lv_obj_set_style_bg_opa(network_titlebar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(network_titlebar, 0, 0);
    lv_obj_set_style_pad_all(network_titlebar, 0, 0);
    lv_obj_clear_flag(network_titlebar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(network_titlebar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(network_titlebar, network_notice_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_t* network_title = lv_label_create(network_titlebar);
    lv_label_set_text(network_title, "Network status and Wi-Fi scan — drag to move");
    lv_obj_set_style_text_color(network_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_pos(network_title, 4, 2);
    g_network_message = lv_label_create(g_network_notice);
    lv_label_set_text(g_network_message,
        "QEMU e1000 uses host NAT. AX200 offers an experimental passive scan only; radio startup and scan results are not hardware-verified. No Wi-Fi association or Internet path is available yet.");
    lv_label_set_long_mode(g_network_message, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(g_network_message, 348);
    lv_obj_set_height(g_network_message, 48);
    lv_obj_set_style_text_color(g_network_message, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_pos(g_network_message, 4, 32);

    g_network_wifi_scan_label = lv_label_create(g_network_notice);
    lv_obj_set_pos(g_network_wifi_scan_label, 4, 86);
    lv_obj_set_size(g_network_wifi_scan_label, 348, 154);
    lv_label_set_long_mode(g_network_wifi_scan_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(g_network_wifi_scan_label, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_network_wifi_scan_label, lv_color_hex(pal->text), 0);
    lv_label_set_text(g_network_wifi_scan_label,
                      "Choose Scan Wi-Fi to request a passive 2.4 GHz scan.");

    lv_obj_t* wifi_scan_button = GuiCreateButton(g_network_notice);
    lv_obj_set_pos(wifi_scan_button, 4, 254);
    lv_obj_set_size(wifi_scan_button, 118, 30);
    style_taskbar_control(wifi_scan_button, 0x315A9B, 0x234477, 6);
    lv_obj_add_event_cb(wifi_scan_button, wifi_scan_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* wifi_scan_button_label = lv_label_create(wifi_scan_button);
    lv_label_set_text(wifi_scan_button_label, "Scan Wi-Fi");
    lv_obj_set_style_text_color(wifi_scan_button_label, lv_color_hex(pal->text), 0);
    lv_obj_center(wifi_scan_button_label);

    lv_obj_t* network_test = GuiCreateButton(g_network_notice);
    lv_obj_set_pos(network_test, 132, 254);
    lv_obj_set_size(network_test, 104, 30);
    style_taskbar_control(network_test, 0x315A9B, 0x234477, 6);
    lv_obj_add_event_cb(network_test, internet_check_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* network_test_label = lv_label_create(network_test);
    lv_label_set_text(network_test_label, "Test Internet");
    lv_obj_set_style_text_color(network_test_label, lv_color_hex(pal->text), 0);
    lv_obj_center(network_test_label);

    lv_obj_t* network_close = GuiCreateButton(g_network_notice);
    lv_obj_set_pos(network_close, 244, 254);
    lv_obj_set_size(network_close, 76, 30);
    style_taskbar_control(network_close, 0x333333, 0x242424, 6);
    lv_obj_add_event_cb(network_close, network_notice_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* network_close_label = lv_label_create(network_close);
    lv_label_set_text(network_close_label, "Close");
    lv_obj_set_style_text_color(network_close_label, lv_color_hex(pal->text), 0);
    lv_obj_center(network_close_label);

    lv_coord_t sm_h = 472;
    if (sm_h > (lv_coord_t)(fb->height - TASKBAR_HEIGHT - 12)) {
        sm_h = (lv_coord_t)(fb->height - TASKBAR_HEIGHT - 12);
    }
    g_start_menu = lv_obj_create(g_desktop);
    lv_obj_set_pos(g_start_menu, 0, (lv_coord_t)(fb->height - TASKBAR_HEIGHT - sm_h));
    lv_obj_set_size(g_start_menu, 456, sm_h);
    set_vertical_gradient(g_start_menu, TASKBAR_GRAD_COLOR, TASKBAR_COLOR);
    lv_obj_set_style_bg_opa(g_start_menu, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_start_menu, 1, 0);
    lv_obj_set_style_border_color(g_start_menu, lv_color_hex(TASKBAR_BORDER), 0);
    lv_obj_set_style_outline_width(g_start_menu, 0, 0);
    lv_obj_set_style_shadow_width(g_start_menu, 0, 0);
    lv_obj_set_style_radius(g_start_menu, 8, 0);
    lv_obj_set_style_pad_all(g_start_menu, 10, 0);
    lv_obj_clear_flag(g_start_menu, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_start_menu, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* sm_left = lv_obj_create(g_start_menu);
    lv_obj_set_pos(sm_left, 0, 0);
    lv_obj_set_size(sm_left, 192, sm_h - 22);
    set_vertical_gradient(sm_left, 0x292929, 0x202020);
    lv_obj_set_style_bg_opa(sm_left, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sm_left, 0, 0);
    lv_obj_set_style_outline_width(sm_left, 0, 0);
    lv_obj_set_style_shadow_width(sm_left, 0, 0);
    lv_obj_set_style_radius(sm_left, 8, 0);
    lv_obj_set_style_pad_all(sm_left, 6, 0);
    lv_obj_set_flex_flow(sm_left, LV_FLEX_FLOW_COLUMN);

    lv_obj_t* sm_hdr = lv_label_create(sm_left);
    lv_label_set_text(sm_hdr, "ObsinOS 2");
    lv_obj_set_style_text_color(sm_hdr, lv_color_hex(0xFFFFFF), 0);

    for (int i = 0; i < USER_APP_COUNT; i++) {
        OBSIN_APP_ID id = g_user_app_ids[i];
        lv_obj_t* b = GuiCreateButton(sm_left);
        lv_obj_set_size(b, lv_pct(100), 28);
        style_taskbar_control(b, 0x333333, 0x242424, 6);
        lv_obj_add_event_cb(b, desktop_icon_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)id);
        g_start_app_items[i] = b;
        if (i == 0) g_start_first_item = b;
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, g_user_app_labels[i]);
        lv_obj_set_style_text_color(l, lv_color_hex(pal->text), 0);
        lv_obj_center(l);
    }

    lv_obj_t* b_root = GuiCreateButton(sm_left);
    lv_obj_set_size(b_root, lv_pct(100), 28);
    style_taskbar_control(b_root, 0x4B3B20, 0x332A1A, 6);
    lv_obj_add_event_cb(b_root, root_access_open_cb, LV_EVENT_CLICKED, NULL);
    g_start_utility_items[0] = b_root;
    lv_obj_t* l_root = lv_label_create(b_root);
    lv_label_set_text(l_root, "Application root access...");
    lv_obj_set_style_text_color(l_root, lv_color_hex(pal->warn), 0);
    lv_obj_center(l_root);

    lv_obj_t* b_lock = GuiCreateButton(sm_left);
    lv_obj_set_size(b_lock, lv_pct(100), 26);
    style_taskbar_control(b_lock, 0x333333, 0x242424, 6);
    lv_obj_add_event_cb(b_lock, lock_btn_cb, LV_EVENT_CLICKED, NULL);
    g_start_utility_items[1] = b_lock;
    lv_obj_t* l_lock = lv_label_create(b_lock);
    lv_label_set_text(l_lock, "Lock");
    lv_obj_center(l_lock);

    lv_obj_t* b_reb = GuiCreateButton(sm_left);
    lv_obj_set_size(b_reb, lv_pct(100), 26);
    style_taskbar_control(b_reb, 0x333333, 0x242424, 6);
    lv_obj_add_event_cb(b_reb, reboot_cb, LV_EVENT_CLICKED, NULL);
    g_start_utility_items[2] = b_reb;
    lv_obj_t* l_reb = lv_label_create(b_reb);
    lv_label_set_text(l_reb, "Reboot");
    lv_obj_center(l_reb);

    lv_obj_t* b_shut = GuiCreateButton(sm_left);
    lv_obj_set_size(b_shut, lv_pct(100), 26);
    style_taskbar_control(b_shut, pal->danger, 0x4A1D26, 6);
    lv_obj_add_event_cb(b_shut, shutdown_cb, LV_EVENT_CLICKED, NULL);
    g_start_utility_items[3] = b_shut;
    lv_obj_t* l_shut = lv_label_create(b_shut);
    lv_label_set_text(l_shut, "Shutdown");
    lv_obj_center(l_shut);

    lv_obj_t* sm_right = lv_obj_create(g_start_menu);
    lv_obj_set_pos(sm_right, 202, 0);
    lv_obj_set_size(sm_right, 232, sm_h - 22);
    set_vertical_gradient(sm_right, 0x292929, 0x202020);
    lv_obj_set_style_bg_opa(sm_right, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sm_right, 0, 0);
    lv_obj_set_style_outline_width(sm_right, 0, 0);
    lv_obj_set_style_shadow_width(sm_right, 0, 0);
    lv_obj_set_style_radius(sm_right, 8, 0);
    lv_obj_set_style_pad_all(sm_right, 6, 0);

    for (int i = 0; i < USER_APP_COUNT; i++) {
        OBSIN_APP_ID id = g_user_app_ids[i];
        int row = i / 2;
        int col = i % 2;
        lv_obj_t* tile = GuiCreateButton(sm_right);
        lv_obj_set_pos(tile, col * 108, row * 78);
        lv_obj_set_size(tile, 100, 72);
        style_taskbar_control(tile, 0x343434, 0x222222, 8);
        lv_obj_add_event_cb(tile, desktop_icon_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)id);
        lv_obj_t* tl = lv_label_create(tile);
        lv_label_set_text(tl, g_user_app_labels[i]);
        lv_obj_set_style_text_color(tl, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(tl);
    }

    g_cc_panel = lv_obj_create(g_desktop);
    lv_obj_set_size(g_cc_panel, 250, 236);
    lv_obj_set_pos(g_cc_panel, (lv_coord_t)(fb->width - 258),
                   (lv_coord_t)(fb->height - TASKBAR_HEIGHT - 242));
    lv_obj_set_style_bg_color(g_cc_panel, lv_color_hex(pal->surface), 0);
    lv_obj_set_style_border_width(g_cc_panel, 1, 0);
    lv_obj_set_style_border_color(g_cc_panel, lv_color_hex(pal->border), 0);
    lv_obj_set_style_radius(g_cc_panel, 10, 0);
    lv_obj_set_style_pad_all(g_cc_panel, 12, 0);
    lv_obj_clear_flag(g_cc_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_cc_panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* cc_title = lv_label_create(g_cc_panel);
    lv_label_set_text(cc_title, "Control Center");
    lv_obj_set_style_text_color(cc_title, lv_color_hex(pal->text), 0);
    lv_obj_set_pos(cc_title, 0, 0);

    lv_obj_t* cc_theme_btn = GuiCreateButton(g_cc_panel);
    lv_obj_set_pos(cc_theme_btn, 0, 28);
    lv_obj_set_size(cc_theme_btn, 224, 34);
    lv_obj_set_style_bg_color(cc_theme_btn, lv_color_hex(pal->surface_3), 0);
    lv_obj_add_event_cb(cc_theme_btn, cc_theme_cb, LV_EVENT_CLICKED, NULL);
    g_cc_theme_lbl = lv_label_create(cc_theme_btn);
    lv_label_set_text_fmt(g_cc_theme_lbl, "Theme: %s", GuiGetThemeName(g_theme));
    lv_obj_center(g_cc_theme_lbl);

    lv_obj_t* cc_sound_btn = GuiCreateButton(g_cc_panel);
    lv_obj_set_pos(cc_sound_btn, 0, 68);
    lv_obj_set_size(cc_sound_btn, 224, 34);
    lv_obj_set_style_bg_color(cc_sound_btn, lv_color_hex(pal->surface_3), 0);
    lv_obj_add_event_cb(cc_sound_btn, cc_sound_cb, LV_EVENT_CLICKED, NULL);
    g_cc_sound_lbl = lv_label_create(cc_sound_btn);
    lv_label_set_text_fmt(g_cc_sound_lbl, "Sound: %s", (g_volume > 0) ? "ON" : "MUTE");
    lv_obj_center(g_cc_sound_lbl);

    lv_obj_t* br_lbl = lv_label_create(g_cc_panel);
    lv_label_set_text(br_lbl, "Brightness");
    lv_obj_set_style_text_color(br_lbl, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_pos(br_lbl, 0, 110);

    g_cc_bright_slider = lv_slider_create(g_cc_panel);
    lv_obj_set_pos(g_cc_bright_slider, 4, 134);
    lv_obj_set_size(g_cc_bright_slider, 216, 14);
    lv_slider_set_range(g_cc_bright_slider, 4, 20);
    lv_slider_set_value(g_cc_bright_slider, g_brightness, LV_ANIM_OFF);
    lv_obj_add_event_cb(g_cc_bright_slider, cc_bright_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t* cc_lock_btn = GuiCreateButton(g_cc_panel);
    lv_obj_set_pos(cc_lock_btn, 0, 168);
    lv_obj_set_size(cc_lock_btn, 108, 34);
    lv_obj_set_style_bg_color(cc_lock_btn, lv_color_hex(pal->accent), 0);
    lv_obj_add_event_cb(cc_lock_btn, lock_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* ccl = lv_label_create(cc_lock_btn);
    lv_label_set_text(ccl, "Lock");
    lv_obj_center(ccl);

    lv_obj_t* cc_reb_btn = GuiCreateButton(g_cc_panel);
    lv_obj_set_pos(cc_reb_btn, 116, 168);
    lv_obj_set_size(cc_reb_btn, 108, 34);
    lv_obj_set_style_bg_color(cc_reb_btn, lv_color_hex(pal->danger), 0);
    lv_obj_add_event_cb(cc_reb_btn, reboot_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* ccr = lv_label_create(cc_reb_btn);
    lv_label_set_text(ccr, "Reboot");
    lv_obj_center(ccr);

    g_desktop_context = lv_obj_create(g_desktop);
    lv_obj_set_size(g_desktop_context, 244, 106);
    lv_obj_set_style_bg_color(g_desktop_context, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_border_width(g_desktop_context, 1, 0);
    lv_obj_set_style_border_color(g_desktop_context, lv_color_hex(pal->border), 0);
    lv_obj_set_style_radius(g_desktop_context, 12, 0);
    lv_obj_set_style_pad_all(g_desktop_context, 8, 0);
    lv_obj_clear_flag(g_desktop_context, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_desktop_context, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* context_title = lv_label_create(g_desktop_context);
    lv_label_set_text(context_title, "Desktop shortcuts");
    lv_obj_set_style_text_color(context_title, lv_color_hex(pal->text), 0);
    lv_obj_set_pos(context_title, 6, 2);

    desktop_context_button(g_desktop_context, "Open Files", 4, 36, 108,
                           desktop_context_files_cb, pal);
    desktop_context_button(g_desktop_context, "Control Center", 120, 36, 108,
                           desktop_context_control_cb, pal);
    desktop_context_button(g_desktop_context, "Close", 4, 70, 224,
                           desktop_context_close_cb, pal);

    g_dim_overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_pos(g_dim_overlay, 0, 0);
    lv_obj_set_size(g_dim_overlay, (lv_coord_t)fb->width, (lv_coord_t)fb->height);
    lv_obj_set_style_bg_color(g_dim_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(g_dim_overlay, 0, 0);
    lv_obj_set_style_radius(g_dim_overlay, 0, 0);
    lv_obj_clear_flag(g_dim_overlay, LV_OBJ_FLAG_CLICKABLE);
    GuiSetBrightness(g_brightness);

    g_lock_screen = lv_obj_create(lv_layer_top());
    lv_obj_set_pos(g_lock_screen, 0, 0);
    lv_obj_set_size(g_lock_screen, (lv_coord_t)fb->width, (lv_coord_t)fb->height);
    lv_obj_set_style_bg_color(g_lock_screen, lv_color_hex(0x090D16), 0);
    lv_obj_set_style_bg_opa(g_lock_screen, LV_OPA_90, 0);
    lv_obj_set_style_border_width(g_lock_screen, 0, 0);
    lv_obj_set_style_radius(g_lock_screen, 0, 0);
    lv_obj_clear_flag(g_lock_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(g_lock_screen, unlock_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(g_lock_screen, LV_OBJ_FLAG_HIDDEN);

    g_lock_clock = lv_label_create(g_lock_screen);
    lv_obj_set_style_text_font(g_lock_clock, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(g_lock_clock, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text_fmt(g_lock_clock, "%02u:%02u", HalClockHours(), HalClockMinutes());
    lv_obj_align(g_lock_clock, LV_ALIGN_CENTER, 0, -40);

    g_lock_date = lv_label_create(g_lock_screen);
    lv_obj_set_style_text_font(g_lock_date, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(g_lock_date, lv_color_hex(0x94A3B8), 0);
    lv_label_set_text_fmt(g_lock_date, "%04u-%02u-%02u  |  ObsinOS Locked",
                          HalClockYear(), HalClockMonth(), HalClockDay());
    lv_obj_align(g_lock_date, LV_ALIGN_CENTER, 0, 4);

    lv_obj_t* lock_hint = lv_label_create(g_lock_screen);
    lv_label_set_text(lock_hint, "Click anywhere or press Enter to unlock");
    lv_obj_set_style_text_color(lock_hint, lv_color_hex(0x4F8CFF), 0);
    lv_obj_align(lock_hint, LV_ALIGN_BOTTOM_MID, 0, -36);

    HalPrintf("[GUI] ObsinOS Fluent Desktop & ObsinOS apps initialized\n");
}

void GuiTask(void) {
    static uint64_t last_gui_ms = (uint64_t)-1;
    static uint64_t last_lvgl_ms = (uint64_t)-1;
    static uint64_t last_sec = (uint64_t)-1;
    static bool last_right_button = false;
    static bool last_left_button = false;
    uint64_t now_ms = HalGetTickCount();
    /* The kernel loop wakes at 1 kHz for input/network polling. LVGL's default
       refresh cadence is 30 ms, so running its full handler every tick wastes
       CPU and increases contention while apps construct their widget trees. */
    if (last_gui_ms != (uint64_t)-1 && now_ms - last_gui_ms < 8) return;
    last_gui_ms = now_ms;
    /* LVGL callbacks default to the regular user; trusted shell/app policy can elevate one event. */
    PsSetThreadEffectiveIdentity(1000, 1000);
    MOUSE_STATE mouse;
    DrvMouseGetState(&mouse);
    windows_drag_update(&mouse);
    floating_panels_drag_update(&mouse);
    if (mouse.left_button && !last_left_button && g_desktop_context &&
        !lv_obj_has_flag(g_desktop_context, LV_OBJ_FLAG_HIDDEN)) {
        lv_area_t menu_area;
        lv_obj_get_coords(g_desktop_context, &menu_area);
        if (mouse.x < menu_area.x1 || mouse.x > menu_area.x2 ||
            mouse.y < menu_area.y1 || mouse.y > menu_area.y2) {
            desktop_context_hide();
        }
    }
    last_left_button = mouse.left_button;
    if (mouse.right_button && !last_right_button) desktop_context_right_click();
    last_right_button = mouse.right_button;
    uint64_t sec = now_ms / 1000ULL;
    bool wifi_scan_success = false;
    if (g_ax200_scan_station_initialized &&
        g_ax200_scan_station.scan_active &&
        DrvWifiScanFinished(&wifi_scan_success) &&
        DrvWifiImportScanResults(&g_ax200_scan_station))
        wifi_scan_refresh_label(wifi_scan_success);

    if (sec != last_sec) {
        last_sec = sec;
        OBSIN_TIME tm;
        HalClockGetTime(&tm);
        if (g_tray_clock) {
            lv_label_set_text_fmt(g_tray_clock, "%04u-%02u-%02u\n%02u:%02u",
                                  tm.year, tm.month, tm.day, tm.hours, tm.minutes);
        }
        if (g_locked && g_lock_clock) {
            lv_label_set_text_fmt(g_lock_clock, "%02u:%02u", tm.hours, tm.minutes);
        }
        if (g_network_notice &&
            !lv_obj_has_flag(g_network_notice, LV_OBJ_FLAG_HIDDEN)) {
        uint8_t ipv4[4];
        if (g_internet_check_pending || g_internet_check_result_shown) {
            /* Keep asynchronous test progress/results visible until reopened. */
        } else if (NetGetIpv4(ipv4)) {
            if (g_network_label)
                lv_label_set_text_fmt(g_network_label, "Ethernet\n%u.%u.%u.%u",
                                      ipv4[0], ipv4[1], ipv4[2], ipv4[3]);
            if (g_network_message)
                lv_label_set_text_fmt(g_network_message,
                    "DHCP lease: %u.%u.%u.%u. A lease is not proof of Internet access; open this panel and run Test Internet for a DNS + verified-HTTPS check. QEMU e1000 uses host NAT.",
                    ipv4[0], ipv4[1], ipv4[2], ipv4[3]);
        } else if (DrvNetIsReady()) {
            if (g_network_label) lv_label_set_text(g_network_label, "Ethernet\nDHCP...");
            if (g_network_message)
                lv_label_set_text(g_network_message,
                    "QEMU e1000 detected; waiting for DHCP. Boot QEMU with -nic user,model=e1000 for host NAT. This is wired virtual networking, not AX200 Wi-Fi.");
        } else if (DrvWifiAx200Present()) {
            const uint8_t* firmware_data = NULL;
            size_t firmware_size = 0;
            bool firmware_ready = DrvWifiGetAx200Firmware(&firmware_data, &firmware_size);
            UNUSED(firmware_data);
            const char* ax200_status = DrvWifiAx200Status();
            if (g_network_label)
                lv_label_set_text_fmt(g_network_label, "AX200\n%s", ax200_status);
            if (g_network_message) {
                if (firmware_ready)
                    lv_label_set_text_fmt(g_network_message,
                        "Intel AX200: %llu-byte firmware, state: %s. Passive scan is experimental and unverified; association/data and Internet over Wi-Fi are unavailable. e1000 remains the wired path.",
                        (unsigned long long)firmware_size, ax200_status);
                else
                    lv_label_set_text_fmt(g_network_message,
                        "Intel AX200 detected; state: %s. Add the API-77 firmware module to attempt radio startup. Wi-Fi scan requires firmware/NVM init; association is not implemented.",
                        ax200_status);
            }
        } else {
            if (g_network_label) lv_label_set_text(g_network_label, "Ethernet\nN/A");
            if (g_network_message)
                lv_label_set_text(g_network_message,
                    "No supported e1000 network device detected. Intel AX200 Wi-Fi is also not present; this build has no native Wi-Fi driver. Attach a supported e1000 NIC for wired networking.");
        }
        }
    }
    if (!g_locked) {
        AppTick(now_ms);
    }
    /* Run LVGL at its configured 16 ms refresh/read cadence instead of on
     * every 8 ms GUI/input pass; this avoids duplicate handler work while
     * keeping animations near 60 Hz. */
    if (last_lvgl_ms == (uint64_t)-1 || now_ms - last_lvgl_ms >= 16U) {
        last_lvgl_ms = now_ms;
        lv_timer_handler();
    }
    PsClearThreadEffectiveIdentity();
}
