#include "../include/gui.h"
#include "../include/hal.h"
#include "../include/mm.h"
#include "../include/ps.h"
#include "../include/fs.h"
#include "../include/drivers.h"
#include "../include/rtl.h"
#include "../include/c_subset.h"

#define FILES_EDITOR_MAX_BYTES 32768U

static lv_obj_t* g_files_list = NULL;
static lv_obj_t* g_files_editor = NULL;
static lv_obj_t* g_files_name = NULL;
static lv_obj_t* g_files_status = NULL;
static char g_files_selected_name[FS_MAX_FILENAME];
static bool g_files_selected_volume = false;
static bool g_files_selected_editable = false;

static lv_obj_t* g_notepad_ta = NULL;
static lv_obj_t* g_notepad_status = NULL;

static lv_obj_t* g_cmd_output = NULL;
static lv_obj_t* g_cmd_input  = NULL;

static lv_obj_t* g_calc_display = NULL;
static int64_t   g_calc_acc = 0;
static int64_t   g_calc_cur = 0;
static char      g_calc_op  = 0;
static bool      g_calc_new = true;

static lv_obj_t* g_set_info = NULL;
static lv_obj_t* g_set_wallpaper_status = NULL;
static lv_obj_t* g_set_theme_lbl = NULL;
static lv_obj_t* g_set_sound_lbl = NULL;
static lv_obj_t* g_set_brightness_lbl = NULL;
static lv_obj_t* g_set_brightness_slider = NULL;
static lv_obj_t* g_set_volume_lbl = NULL;
static lv_obj_t* g_set_volume_slider = NULL;

static lv_obj_t* g_ccompiler_source = NULL;
static lv_obj_t* g_ccompiler_output = NULL;


void AppSystemOnClosed(OBSIN_APP_ID id) {
    if (id == APP_MY_COMPUTER) {
        g_files_list = NULL;
        g_files_editor = NULL;
        g_files_name = NULL;
        g_files_status = NULL;
        g_files_selected_name[0] = '\0';
        g_files_selected_volume = false;
        g_files_selected_editable = false;
    } else if (id == APP_NOTEPAD) {
        g_notepad_ta = NULL;
        g_notepad_status = NULL;
    } else if (id == APP_CMD) {
        g_cmd_output = NULL;
        g_cmd_input = NULL;
    } else if (id == APP_CALCULATOR) {
        g_calc_display = NULL;
    } else if (id == APP_ABOUT) {
        g_set_info = NULL;
        g_set_wallpaper_status = NULL;
        g_set_theme_lbl = NULL;
        g_set_sound_lbl = NULL;
        g_set_brightness_lbl = NULL;
        g_set_brightness_slider = NULL;
        g_set_volume_lbl = NULL;
        g_set_volume_slider = NULL;
    } else if (id == APP_C_COMPILER) {
        g_ccompiler_source = NULL;
        g_ccompiler_output = NULL;
    } else if (id == APP_BROWSER) {
        AppBrowserOnClosed();
    }
}

static bool files_app_can_read_node(const FS_NODE* node) {
    if (!node || !node->in_use) return false;
    if (GuiAppHasRootAccess(APP_MY_COMPUTER)) return true;
    /* GUI callbacks currently run as UID 0; default Files view is public-read only. */
    return (node->mode & 0004) != 0;
}

static bool files_buffer_has_nul(const char* data, size_t length) {
    for (size_t i = 0; i < length; i++) {
        if (data[i] == '\0') return true;
    }
    return false;
}

static void files_editor_set(const char* text, bool editable) {
    if (!g_files_editor) return;
    g_files_selected_editable = editable;
    lv_textarea_set_text(g_files_editor, text ? text : "");
    if (editable) lv_obj_clear_state(g_files_editor, LV_STATE_DISABLED);
    else lv_obj_add_state(g_files_editor, LV_STATE_DISABLED);
}

static FS_NODE* files_find_ram_node(const char* name) {
    size_t count = 0;
    FS_NODE* nodes = FsGetFileList(&count);
    for (size_t i = 0; i < count; i++) {
        if (nodes[i].in_use && strcasecmp(nodes[i].name, name) == 0) return &nodes[i];
    }
    return NULL;
}

static void files_open_ram_cb(lv_event_t* e) {
    const char* name = (const char*)lv_event_get_user_data(e);
    if (!g_files_editor || !name) return;
    FS_NODE* node = files_find_ram_node(name);
    if (!files_app_can_read_node(node)) {
        if (g_files_status) lv_label_set_text(g_files_status,
            "This system file requires Files root access. Enable it from Start.");
        return;
    }
    strncpy(g_files_selected_name, name, sizeof(g_files_selected_name) - 1);
    g_files_selected_name[sizeof(g_files_selected_name) - 1] = '\0';
    g_files_selected_volume = false;
    if (g_files_name) lv_textarea_set_text(g_files_name, name);

    char path[FS_MAX_PATH];
    snprintf(path, sizeof(path), "C:\\%s", name);
    HANDLE h = FsOpen(path, false);
    if (h == INVALID_HANDLE_VALUE) {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status, "Could not open file.");
        return;
    }
    char* buf = (char*)ExAllocatePool(FILES_EDITOR_MAX_BYTES + 1U);
    if (!buf) {
        FsClose(h);
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status, "Not enough memory to load this file.");
        return;
    }
    memset(buf, 0, FILES_EDITOR_MAX_BYTES + 1U);
    size_t read = 0;
    NTSTATUS read_status = FsRead(h, buf, FILES_EDITOR_MAX_BYTES + 1U, &read);
    FsClose(h);
    if (!NT_SUCCESS(read_status)) {
        ExFreePool(buf);
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status, "Read denied by filesystem permissions.");
        return;
    }
    bool text_file = read <= FILES_EDITOR_MAX_BYTES && !files_buffer_has_nul(buf, read);
    if (text_file) {
        buf[read] = '\0';
        files_editor_set(buf, true);
        if (g_files_status) lv_label_set_text(g_files_status, "RAM disk · text file loaded");
    } else {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status,
            "Binary or file over 32 KiB; editing is disabled to avoid damaging it.");
    }
    ExFreePool(buf);
}

static void files_open_vol_cb(lv_event_t* e) {
    uint16_t slot = (uint16_t)(uintptr_t)lv_event_get_user_data(e);
    if (!g_files_editor) return;
    char name[VOLUME_NAME_LENGTH];
    uint32_t size = 0;
    bool is_directory = false;
    if (!VolGetEntry(slot, name, &size, &is_directory)) return;
    strncpy(g_files_selected_name, name, sizeof(g_files_selected_name) - 1);
    g_files_selected_name[sizeof(g_files_selected_name) - 1] = '\0';
    g_files_selected_volume = true;
    if (g_files_name) lv_textarea_set_text(g_files_name, name);
    if (is_directory) {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status,
            "FAT12 directory entry; subdirectory browsing is not implemented.");
        return;
    }
    if (strcasecmp(name, "WALLPAPR.RAW") == 0) {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text_fmt(g_files_status,
            "Binary wallpaper image (%u bytes); edit via Settings instead.", (unsigned)size);
        return;
    }
    if (size > FILES_EDITOR_MAX_BYTES) {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status,
            "File over 32 KiB; editing is disabled to avoid damaging it.");
        return;
    }
    char* buf = (char*)ExAllocatePool((size_t)size + 1U);
    if (!buf) {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status, "Not enough memory to load this file.");
        return;
    }
    memset(buf, 0, (size_t)size + 1U);
    uint32_t read = VolReadFile(name, buf, size);
    bool text_file = read == size && !files_buffer_has_nul(buf, read);
    if (text_file) {
        buf[read] = '\0';
        files_editor_set(buf, true);
        if (g_files_status) lv_label_set_text(g_files_status, "IDE FAT12 · text file loaded");
    } else {
        files_editor_set("", false);
        if (g_files_status) lv_label_set_text(g_files_status,
            "Binary file; editing is disabled to avoid damaging it.");
    }
    ExFreePool(buf);
}

static void files_new_btn_cb(lv_event_t* e) {
    UNUSED(e);
    g_files_selected_name[0] = '\0';
    g_files_selected_volume = false;
    if (g_files_name) lv_textarea_set_text(g_files_name, "");
    files_editor_set("", true);
    if (g_files_status) lv_label_set_text(g_files_status,
        "New RAM-disk text file · enter a name and content, then Save.");
}

static void files_save_btn_cb(lv_event_t* e) {
    UNUSED(e);
    if (!g_files_editor || !g_files_name) return;
    if (!GuiAppHasRootAccess(APP_MY_COMPUTER)) {
        if (g_files_status) lv_label_set_text(g_files_status,
            "Save/create requires Files root access. Enable it from Start.");
        return;
    }
    if (!g_files_selected_editable) {
        if (g_files_status) lv_label_set_text(g_files_status,
            "Select an editable text file or choose New first.");
        return;
    }
    const char* text = lv_textarea_get_text(g_files_editor);
    bool saved = false;
    if (g_files_selected_name[0] != '\0') {
        if (g_files_selected_volume) {
            saved = VolWriteFile(g_files_selected_name, text, (uint32_t)strlen(text));
        } else {
            char path[FS_MAX_PATH];
            snprintf(path, sizeof(path), "C:\\%s", g_files_selected_name);
            saved = NT_SUCCESS(FsReplaceFile(path, text, strlen(text)));
        }
    } else {
        const char* name = lv_textarea_get_text(g_files_name);
        if (!name || name[0] == '\0') {
            if (g_files_status) lv_label_set_text(g_files_status, "Enter a filename first.");
            return;
        }
        char path[FS_MAX_PATH];
        snprintf(path, sizeof(path), "C:\\%s", name);
        saved = NT_SUCCESS(FsReplaceFile(path, text, strlen(text)));
        if (saved) {
            strncpy(g_files_selected_name, name, sizeof(g_files_selected_name) - 1);
            g_files_selected_name[sizeof(g_files_selected_name) - 1] = '\0';
            g_files_selected_volume = false;
        }
    }
    if (g_files_status) lv_label_set_text(g_files_status,
        saved ? "Saved to selected storage." : "Save failed: check filename, disk space, and permissions.");
    if (saved) AppRefreshFiles();
}

static void files_refresh_btn_cb(lv_event_t* e) {
    UNUSED(e);
    AppRefreshFiles();
}

static void files_delete_btn_cb(lv_event_t* e) {
    UNUSED(e);
    if (!g_files_editor || g_files_selected_name[0] == '\0') {
        if (g_files_status) lv_label_set_text(g_files_status, "Select a file first.");
        return;
    }
    if (!GuiAppHasRootAccess(APP_MY_COMPUTER)) {
        if (g_files_status) lv_label_set_text(g_files_status,
            "Delete requires Files root access. Enable it from Start for this session.");
        return;
    }
    bool deleted = false;
    if (g_files_selected_volume) {
        deleted = VolDeleteFile(g_files_selected_name);
    } else {
        char path[FS_MAX_PATH];
        snprintf(path, sizeof(path), "C:\\%s", g_files_selected_name);
        deleted = NT_SUCCESS(FsDelete(path));
    }
    if (deleted) {
        if (g_files_status) lv_label_set_text_fmt(g_files_status, "Deleted: %s", g_files_selected_name);
        g_files_selected_name[0] = '\0';
        g_files_selected_editable = false;
        if (g_files_name) lv_textarea_set_text(g_files_name, "");
        files_editor_set("", false);
        AppRefreshFiles();
    } else {
        if (g_files_status) lv_label_set_text(g_files_status,
            "Delete failed or unsupported (regular files only); check disk status.");
    }
}

void AppRefreshFiles(void) {
    if (!g_files_list) return;
    if (!g_files_selected_volume && g_files_selected_name[0] != '\0') {
        FS_NODE* selected = files_find_ram_node(g_files_selected_name);
        if (selected && !files_app_can_read_node(selected)) {
            g_files_selected_name[0] = '\0';
            g_files_selected_editable = false;
            if (g_files_name) lv_textarea_set_text(g_files_name, "");
            if (g_files_editor) lv_textarea_set_text(g_files_editor, "");
            if (g_files_status) lv_label_set_text(g_files_status, "Root access was revoked; protected content cleared.");
        }
    }
    lv_obj_clean(g_files_list);
    const OBSIN_PALETTE* pal = GuiGetPalette();

    lv_obj_t* hdr1 = lv_label_create(g_files_list);
    lv_label_set_text_fmt(hdr1, "RAM-Disk (C:\\) | Files root: %s",
                          GuiAppHasRootAccess(APP_MY_COMPUTER) ? "ON" : "OFF (public files only)");
    lv_obj_set_style_text_color(hdr1, lv_color_hex(pal->accent), 0);

    size_t count = 0;
    FS_NODE* nodes = FsGetFileList(&count);
    for (size_t i = 0; i < count; i++) {
        if (!files_app_can_read_node(&nodes[i])) continue;
        if (nodes[i].is_directory) {
            lv_obj_t* row = lv_label_create(g_files_list);
            lv_label_set_text_fmt(row, "[DIR] C:\\%s uid=%u mode=%04o",
                                  nodes[i].name, nodes[i].owner_uid, nodes[i].mode);
            lv_obj_set_style_text_color(row, lv_color_hex(pal->text_dim), 0);
            continue;
        }
        lv_obj_t* btn = GuiCreateButton(g_files_list);
        lv_obj_set_size(btn, lv_pct(100), 28);
        lv_obj_set_style_bg_color(btn, lv_color_hex(pal->surface_2), 0);
        lv_obj_add_event_cb(btn, files_open_ram_cb, LV_EVENT_CLICKED, (void*)nodes[i].name);
        lv_obj_t* l = lv_label_create(btn);
        lv_label_set_text_fmt(l, "C:\\%s (%u B) uid=%u %04o", nodes[i].name,
                              (unsigned)nodes[i].size, nodes[i].owner_uid, nodes[i].mode);
        lv_obj_set_style_text_color(l, lv_color_hex(pal->text), 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
    }

    lv_obj_t* hdr2 = lv_label_create(g_files_list);
    lv_obj_set_style_text_color(hdr2, lv_color_hex(pal->good), 0);
    if (VolPresent()) {
        lv_label_set_text_fmt(hdr2, "IDE FAT12 (%u KB free):",
                              (unsigned)(VolFreeBytes() / 1024U));
        uint16_t vcount = VolEntryCount();
        for (uint16_t i = 0; i < vcount; i++) {
            char name[VOLUME_NAME_LENGTH];
            uint32_t sz = 0;
            bool is_directory = false;
            if (!VolGetEntry(i, name, &sz, &is_directory)) break;
            lv_obj_t* btn = GuiCreateButton(g_files_list);
            lv_obj_set_size(btn, lv_pct(100), 28);
            lv_obj_set_style_bg_color(btn, lv_color_hex(pal->surface_2), 0);
            lv_obj_add_event_cb(btn, files_open_vol_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
            lv_obj_t* l = lv_label_create(btn);
            if (is_directory) lv_label_set_text_fmt(l, "[DIR] %s", name);
            else lv_label_set_text_fmt(l, "%s (%u B)", name, (unsigned)sz);
            lv_obj_set_style_text_color(l, lv_color_hex(pal->text), 0);
            lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
        }
    } else if (DrvAtaPresent()) {
        lv_label_set_text(hdr2, "IDE Disk unformatted (Terminal: FORMAT YES)");
    } else {
        lv_label_set_text(hdr2, "No IDE disk attached");
    }
}

void AppOpenFiles(void) {
    lv_obj_t* c = GuiCreateWindowFrame(APP_MY_COMPUTER, "Files", 38, 38, 720, 460);
    if (!c) return;
    const OBSIN_PALETTE* pal = GuiGetPalette();

    lv_obj_t* ref = GuiCreateButton(c);
    lv_obj_set_size(ref, 72, 26);
    lv_obj_set_pos(ref, 0, 0);
    lv_obj_set_style_bg_color(ref, lv_color_hex(pal->accent), 0);
    lv_obj_add_event_cb(ref, files_refresh_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* rl = lv_label_create(ref);
    lv_label_set_text(rl, "Refresh");
    lv_obj_center(rl);

    lv_obj_t* new_btn = GuiCreateButton(c);
    lv_obj_set_size(new_btn, 72, 26);
    lv_obj_set_pos(new_btn, 78, 0);
    lv_obj_set_style_bg_color(new_btn, lv_color_hex(pal->surface_3), 0);
    lv_obj_add_event_cb(new_btn, files_new_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* new_label = lv_label_create(new_btn);
    lv_label_set_text(new_label, "New");
    lv_obj_center(new_label);

    lv_obj_t* save = GuiCreateButton(c);
    lv_obj_set_size(save, 72, 26);
    lv_obj_set_pos(save, 156, 0);
    lv_obj_set_style_bg_color(save, lv_color_hex(pal->good), 0);
    lv_obj_add_event_cb(save, files_save_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* save_label = lv_label_create(save);
    lv_label_set_text(save_label, "Save");
    lv_obj_center(save_label);

    lv_obj_t* del = GuiCreateButton(c);
    lv_obj_set_size(del, 72, 26);
    lv_obj_set_pos(del, 234, 0);
    lv_obj_set_style_bg_color(del, lv_color_hex(pal->danger), 0);
    lv_obj_add_event_cb(del, files_delete_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* dl = lv_label_create(del);
    lv_label_set_text(dl, "Delete");
    lv_obj_center(dl);

    g_files_selected_name[0] = '\0';
    g_files_selected_volume = false;
    g_files_selected_editable = false;
    g_files_list = lv_obj_create(c);
    lv_obj_set_pos(g_files_list, 0, 34);
    lv_obj_set_size(g_files_list, 280, 368);
    lv_obj_set_style_bg_color(g_files_list, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_border_width(g_files_list, 0, 0);
    lv_obj_set_style_pad_all(g_files_list, 6, 0);
    lv_obj_set_flex_flow(g_files_list, LV_FLEX_FLOW_COLUMN);

    lv_obj_t* view_box = lv_obj_create(c);
    lv_obj_set_pos(view_box, 288, 0);
    lv_obj_set_size(view_box, 402, 402);
    lv_obj_set_style_bg_color(view_box, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_border_width(view_box, 1, 0);
    lv_obj_set_style_border_color(view_box, lv_color_hex(pal->border), 0);
    lv_obj_set_style_pad_all(view_box, 8, 0);

    g_files_name = lv_textarea_create(view_box);
    lv_textarea_set_one_line(g_files_name, true);
    lv_textarea_set_max_length(g_files_name, FS_MAX_FILENAME - 1);
    lv_obj_set_pos(g_files_name, 0, 0);
    lv_obj_set_size(g_files_name, 154, 28);
    lv_textarea_set_placeholder_text(g_files_name, "C: filename");
    lv_obj_set_style_bg_color(g_files_name, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_text_color(g_files_name, lv_color_hex(pal->text), 0);

    g_files_status = lv_label_create(view_box);
    lv_obj_set_pos(g_files_status, 160, 5);
    lv_obj_set_width(g_files_status, 222);
    lv_label_set_long_mode(g_files_status, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(g_files_status, lv_color_hex(pal->text_dim), 0);
    lv_label_set_text(g_files_status, "Choose a file. Root access enables create, edit, and delete.");

    g_files_editor = lv_textarea_create(view_box);
    lv_obj_set_pos(g_files_editor, 0, 36);
    lv_obj_set_size(g_files_editor, 382, 350);
    lv_textarea_set_max_length(g_files_editor, FILES_EDITOR_MAX_BYTES);
    lv_textarea_set_placeholder_text(g_files_editor, "Select a text file or choose New...");
    lv_obj_set_style_bg_color(g_files_editor, lv_color_hex(pal->surface), 0);
    lv_obj_set_style_text_color(g_files_editor, lv_color_hex(pal->text), 0);
    lv_obj_add_state(g_files_editor, LV_STATE_DISABLED);

    AppRefreshFiles();
}

static void notepad_save_cb(lv_event_t* e) {
    UNUSED(e);
    if (!g_notepad_ta) return;
    const char* txt = lv_textarea_get_text(g_notepad_ta);
    bool ram_ok = false;
    HANDLE h = FsOpen("C:\\NOTES.TXT", true);
    if (h != INVALID_HANDLE_VALUE) {
        size_t written = 0;
        ram_ok = NT_SUCCESS(FsWrite(h, txt, strlen(txt), &written));
        FsClose(h);
    }
    bool disk_ok = false;
    if (VolPresent()) {
        disk_ok = VolWriteFile("NOTES.TXT", txt, (uint32_t)strlen(txt));
    }
    if (g_notepad_status) {
        const char* status = ram_ok && disk_ok ? "Saved to C:\\ & FAT12" :
                             ram_ok ? "Saved to C:\\" :
                             disk_ok ? "Saved to FAT12" : "Save denied or failed";
        lv_label_set_text(g_notepad_status, status);
    }
    DrvSoundBeep();
    AppRefreshFiles();
}

void AppOpenNotepad(void) {
    lv_obj_t* c = GuiCreateWindowFrame(APP_NOTEPAD, "Notepad - C:\\NOTES.TXT", 120, 74, 470, 340);
    if (!c) return;
    const OBSIN_PALETTE* pal = GuiGetPalette();

    lv_obj_t* btn_save = GuiCreateButton(c);
    lv_obj_set_size(btn_save, 96, 28);
    lv_obj_set_style_bg_color(btn_save, lv_color_hex(pal->accent), 0);
    lv_obj_set_style_radius(btn_save, 6, 0);
    lv_obj_add_event_cb(btn_save, notepad_save_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* slbl = lv_label_create(btn_save);
    lv_label_set_text(slbl, "Save");
    lv_obj_center(slbl);

    g_notepad_status = lv_label_create(c);
    lv_obj_set_pos(g_notepad_status, 110, 6);
    lv_obj_set_style_text_color(g_notepad_status, lv_color_hex(pal->text_dim), 0);
    lv_label_set_text(g_notepad_status, "Ready");

    g_notepad_ta = lv_textarea_create(c);
    lv_obj_set_pos(g_notepad_ta, 0, 36);
    lv_obj_set_size(g_notepad_ta, lv_pct(100), 246);
    lv_obj_set_style_bg_color(g_notepad_ta, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_text_color(g_notepad_ta, lv_color_hex(pal->text), 0);

    char text[512];
    memset(text, 0, sizeof(text));
    if (VolPresent() && VolReadFile("NOTES.TXT", text, sizeof(text) - 1) > 0) {

    } else {
        HANDLE h = FsOpen("C:\\NOTES.TXT", false);
        if (h != INVALID_HANDLE_VALUE) {
            size_t r = 0;
            FsRead(h, text, sizeof(text) - 1, &r);
            FsClose(h);
        }
    }
    lv_textarea_set_text(g_notepad_ta, text);
    GuiFocusObject(g_notepad_ta);
}

static void term_append(const char* text) {
    if (!g_cmd_output || !text) return;
    const char* old = lv_label_get_text(g_cmd_output);
    size_t old_len = strlen(old);
    size_t add_len = strlen(text);
    /* Trim oldest lines if output gets very long */
    if (old_len > 2048) {
        const char* cut = strchr(old + (old_len - 1500), '\n');
        old = cut ? (cut + 1) : (old + old_len - 1500);
        old_len = strlen(old);
    }
    char* combined = (char*)ExAllocatePool(old_len + add_len + 2);
    if (combined) {
        strcpy(combined, old);
        strcat(combined, text);
        lv_label_set_text(g_cmd_output, combined);
        lv_obj_scroll_to_view(g_cmd_output, LV_ANIM_OFF);
        ExFreePool(combined);
    }
}

static void cmd_exec_cb(lv_event_t* e) {
    PsSetThreadEffectiveIdentity(1000, 1000);
    UNUSED(e);
    if (!g_cmd_input || !g_cmd_output) return;
    const char* raw = lv_textarea_get_text(g_cmd_input);
    if (!raw || raw[0] == '\0') return;

    char line[256];
    strncpy(line, raw, sizeof(line) - 1);
    line[sizeof(line) - 1] = '\0';

    /* Trim leading spaces */
    char* cmd = line;
    while (*cmd == ' ') cmd++;
    if (*cmd == '\0') {
        lv_textarea_set_text(g_cmd_input, "");
        return;
    }

    char* arg = cmd;
    while (*arg != '\0' && *arg != ' ') arg++;
    if (*arg == ' ') {
        *arg++ = '\0';
        while (*arg == ' ') arg++;
    }

    char buf[768];
    if (strcasecmp(cmd, "help") == 0) {
        snprintf(buf, sizeof(buf),
            "\nC:\\>%s\n"
            "  dir | type <f> | del <f> | disk | save <n> <txt> | load <n>\n"
            "  format yes | time | date | mem | ver | id | theme | beep | lock | cls\n"
            "  apps: notepad, snake, settings\n",
            raw);
    } else if (strcasecmp(cmd, "ver") == 0) {
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nObsinOS v1.0.0 [x86_64 Long Mode + ObsinOS suite]\n", raw);
    } else if (strcasecmp(cmd, "id") == 0) {
        uint32_t uid = PsGetCurrentUid();
        uint32_t gid = PsGetCurrentGid();
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nuid=%u gid=%u%s\n",
                 raw, uid, gid, uid == 0 ? " (root/superuser)" : "");
    } else if (strcasecmp(cmd, "mem") == 0) {
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nTotal RAM: %lu MB | Free RAM: %lu MB\n",
                 raw, (unsigned long)(MmGetTotalMemory() / (1024 * 1024)),
                 (unsigned long)(MmGetFreeMemory() / (1024 * 1024)));
    } else if (strcasecmp(cmd, "time") == 0) {
        OBSIN_TIME tm;
        HalClockGetTime(&tm);
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nTime: %02u:%02u:%02u\n",
                 raw, tm.hours, tm.minutes, tm.seconds);
    } else if (strcasecmp(cmd, "date") == 0) {
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nDate: %04u-%02u-%02u\n",
                 raw, HalClockYear(), HalClockMonth(), HalClockDay());
    } else if (strcasecmp(cmd, "dir") == 0) {
        char list[384];
        memset(list, 0, sizeof(list));
        FsListDir("C:\\", list, sizeof(list));
        if (VolPresent()) {
            char vline[96];
            snprintf(vline, sizeof(vline), "-- IDE FAT12 (%u entries) --\n", VolEntryCount());
            strncat_safe: ;
            size_t cur = strlen(list);
            if (cur + strlen(vline) < sizeof(list)) strcat(list, vline);
            for (uint16_t i = 0; i < VolEntryCount(); i++) {
                char fn[VOLUME_NAME_LENGTH];
                uint32_t sz = 0;
                bool is_directory = false;
                if (VolGetEntry(i, fn, &sz, &is_directory)) {
                    if (is_directory) snprintf(vline, sizeof(vline), "[DIR] %s\n", fn);
                    else snprintf(vline, sizeof(vline), "%s (%u B)\n", fn, (unsigned)sz);
                    if (strlen(list) + strlen(vline) < sizeof(list)) strcat(list, vline);
                }
            }
            (void)&&strncat_safe;
        }
        snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s", raw, list);
    } else if (strcasecmp(cmd, "type") == 0) {
        if (*arg == '\0') {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nUsage: type <filename>\n", raw);
        } else {
            char fpath[96];
            snprintf(fpath, sizeof(fpath), "C:\\%s", arg);
            HANDLE h = FsOpen(fpath, false);
            char data[256];
            memset(data, 0, sizeof(data));
            if (h != INVALID_HANDLE_VALUE) {
                size_t r = 0;
                FsRead(h, data, sizeof(data) - 1, &r);
                FsClose(h);
                snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s\n", raw, data);
            } else if (VolPresent() && VolReadFile(arg, data, sizeof(data) - 1) > 0) {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s\n", raw, data);
            } else {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nNo such file: %s\n", raw, arg);
            }
        }
    } else if (strcasecmp(cmd, "del") == 0) {
        if (*arg == '\0') {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nUsage: del <filename>\n", raw);
        } else {
            NTSTATUS delete_status = FsDelete(arg);
            if (NT_SUCCESS(delete_status)) {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nDeleted %s from C:\\\n", raw, arg);
                AppRefreshFiles();
            } else if (delete_status == STATUS_ACCESS_DENIED) {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nPermission denied deleting %s (uid=%u)\n",
                         raw, arg, PsGetCurrentUid());
            } else if (VolPresent() && VolDeleteFile(arg)) {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nDeleted %s from IDE disk\n", raw, arg);
                AppRefreshFiles();
            } else {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nNo such file: %s\n", raw, arg);
            }
        }
    } else if (strcasecmp(cmd, "disk") == 0) {
        if (!DrvAtaPresent()) {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nNo IDE disk on primary channel\n", raw);
        } else if (!VolPresent()) {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s (%u sectors) - unformatted (FORMAT YES)\n",
                     raw, DrvAtaModel(), DrvAtaSectors());
        } else {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s: %u KB total, %u KB free, %u files\n",
                     raw, DrvAtaModel(),
                     (unsigned)(VolTotalBytes() / 1024U),
                     (unsigned)(VolFreeBytes() / 1024U),
                     VolFileCount());
        }
    } else if (strcasecmp(cmd, "save") == 0) {
        char fname[VOLUME_NAME_LENGTH];
        uint16_t i = 0;
        while (arg[i] && arg[i] != ' ' && i < VOLUME_NAME_LENGTH - 1) {
            fname[i] = arg[i];
            i++;
        }
        fname[i] = '\0';
        const char* txt = &arg[i];
        while (*txt == ' ') txt++;
        if (fname[0] == '\0') {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nUsage: save NOTES.TXT hello\n", raw);
        } else if (VolPresent()) {
            bool ok = VolWriteFile(fname, txt, (uint32_t)strlen(txt));
            snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s\n", raw,
                     ok ? "Saved to FAT12 disk" : "Failed (use 8.3 name)");
            AppRefreshFiles();
        } else {
            char fpath[64];
            snprintf(fpath, sizeof(fpath), "C:\\%s", fname);
            HANDLE h = FsOpen(fpath, true);
            if (h != INVALID_HANDLE_VALUE) {
                size_t w = 0;
                FsWrite(h, txt, strlen(txt), &w);
                FsClose(h);
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nSaved to RAM-disk C:\\\n", raw);
                AppRefreshFiles();
            } else {
                snprintf(buf, sizeof(buf), "\nC:\\>%s\nSave failed\n", raw);
            }
        }
    } else if (strcasecmp(cmd, "load") == 0) {
        char data[256];
        memset(data, 0, sizeof(data));
        if (*arg == '\0') {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nUsage: load NOTES.TXT\n", raw);
        } else if (VolPresent() && VolReadFile(arg, data, sizeof(data) - 1) > 0) {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\n%s\n", raw, data);
        } else {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nNothing saved under %s\n", raw, arg);
        }
    } else if (strcasecmp(cmd, "format") == 0) {
        if (strcasecmp(arg, "yes") != 0) {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nType 'format yes' to format IDE disk\n", raw);
        } else if (VolFormat()) {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nFormatted FAT12 volume.\n", raw);
            AppRefreshFiles();
        } else {
            snprintf(buf, sizeof(buf), "\nC:\\>%s\nNo IDE disk to format.\n", raw);
        }
    } else if (strcasecmp(cmd, "theme") == 0) {
        OBSIN_THEME next = (OBSIN_THEME)((GuiGetTheme() + 1) % THEME_COUNT);
        GuiSelectTheme(next);
        CfgSave((uint8_t)next, GuiGetBrightness(), GuiGetVolume());
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nTheme: %s\n", raw, GuiGetThemeName(next));
    } else if (strcasecmp(cmd, "beep") == 0) {
        DrvSoundPlayStartup();
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nPlayed startup chime.\n", raw);
    } else if (strcasecmp(cmd, "lock") == 0) {
        lv_textarea_set_text(g_cmd_input, "");
        GuiLock();
        return;
    } else if (strcasecmp(cmd, "cls") == 0 || strcasecmp(cmd, "clear") == 0) {
        lv_label_set_text(g_cmd_output, "ObsinOS Terminal [v1.0]\nType 'help' for commands.");
        lv_textarea_set_text(g_cmd_input, "");
        return;
    } else if (strcasecmp(cmd, "notepad") == 0) {
        GuiOpenApp(APP_NOTEPAD);
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nOpened Notepad.\n", raw);
    } else if (strcasecmp(cmd, "snake") == 0) {
        GuiOpenApp(APP_SNAKE);
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nOpened Snake.\n", raw);
    } else if (strcasecmp(cmd, "settings") == 0) {
        GuiOpenApp(APP_ABOUT);
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nOpened Settings.\n", raw);
    } else if (strcasecmp(cmd, "reboot") == 0) {
        HalReboot();
        return;
    } else if (strcasecmp(cmd, "shutdown") == 0) {
        HalShutdown();
        return;
    } else {
        snprintf(buf, sizeof(buf), "\nC:\\>%s\nUnknown command: %s\n", raw, cmd);
    }

    term_append(buf);
    lv_textarea_set_text(g_cmd_input, "");
}

void AppOpenTerminal(void) {
    lv_obj_t* c = GuiCreateWindowFrame(APP_CMD, "Terminal", 180, 96, 540, 350);
    if (!c) return;
    const OBSIN_PALETTE* pal = GuiGetPalette();
    lv_obj_set_style_bg_color(c, lv_color_hex(pal->surface), 0);

    lv_obj_t* out_scroll = lv_obj_create(c);
    lv_obj_set_pos(out_scroll, 0, 0);
    lv_obj_set_size(out_scroll, lv_pct(100), 250);
    lv_obj_set_style_bg_opa(out_scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(out_scroll, 0, 0);
    lv_obj_set_style_pad_all(out_scroll, 2, 0);

    g_cmd_output = lv_label_create(out_scroll);
    lv_obj_set_width(g_cmd_output, lv_pct(100));
    lv_obj_set_style_text_color(g_cmd_output, lv_color_hex(pal->good), 0);
    lv_label_set_text(g_cmd_output, "ObsinOS Terminal [v1.0]\nType 'help' for commands.");

    g_cmd_input = lv_textarea_create(c);
    lv_textarea_set_one_line(g_cmd_input, true);
    lv_obj_set_size(g_cmd_input, 420, 34);
    lv_obj_align(g_cmd_input, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_style_bg_color(g_cmd_input, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_text_color(g_cmd_input, lv_color_hex(pal->text), 0);
    lv_textarea_set_placeholder_text(g_cmd_input, "C:\\> enter command");
    lv_obj_add_event_cb(g_cmd_input, cmd_exec_cb, LV_EVENT_READY, NULL);
    GuiFocusObject(g_cmd_input);

    lv_obj_t* run_btn = GuiCreateButton(c);
    lv_obj_set_size(run_btn, 88, 34);
    lv_obj_align(run_btn, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_set_style_bg_color(run_btn, lv_color_hex(pal->accent), 0);
    lv_obj_add_event_cb(run_btn, cmd_exec_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* rlbl = lv_label_create(run_btn);
    lv_label_set_text(rlbl, "Run");
    lv_obj_center(rlbl);
}

static void calc_apply_pending(void) {
    if (g_calc_op == '+') g_calc_cur = g_calc_acc + g_calc_cur;
    else if (g_calc_op == '-') g_calc_cur = g_calc_acc - g_calc_cur;
    else if (g_calc_op == '*') g_calc_cur = g_calc_acc * g_calc_cur;
    else if (g_calc_op == '/' && g_calc_cur != 0) g_calc_cur = g_calc_acc / g_calc_cur;
}

static void calc_btn_cb(lv_event_t* e) {
    const char* txt = (const char*)lv_event_get_user_data(e);
    if (!g_calc_display || !txt) return;
    char ch = txt[0];

    if (ch >= '0' && ch <= '9') {
        if (g_calc_new) { g_calc_cur = 0; g_calc_new = false; }
        g_calc_cur = g_calc_cur * 10 + (ch - '0');
        lv_label_set_text_fmt(g_calc_display, "%ld", (long)g_calc_cur);
    } else if (ch == 'C') {
        g_calc_acc = 0; g_calc_cur = 0; g_calc_op = 0; g_calc_new = true;
        lv_label_set_text(g_calc_display, "0");
    } else if (ch == '~') {
        g_calc_cur = -g_calc_cur;
        lv_label_set_text_fmt(g_calc_display, "%ld", (long)g_calc_cur);
    } else if (ch == '=') {
        calc_apply_pending();
        g_calc_op = 0;
        g_calc_new = true;
        lv_label_set_text_fmt(g_calc_display, "%ld", (long)g_calc_cur);
    } else {
        if (!g_calc_new && g_calc_op != 0) {
            calc_apply_pending();
        }
        g_calc_acc = g_calc_cur;
        g_calc_op = ch;
        g_calc_new = true;
        lv_label_set_text_fmt(g_calc_display, "%ld", (long)g_calc_cur);
    }
    DrvSoundBeep();
}

void AppOpenCalculator(void) {
    lv_obj_t* c = GuiCreateWindowFrame(APP_CALCULATOR, "Calculator", 320, 86, 260, 344);
    if (!c) return;
    const OBSIN_PALETTE* pal = GuiGetPalette();

    g_calc_acc = 0; g_calc_cur = 0; g_calc_op = 0; g_calc_new = true;

    lv_obj_t* disp_bg = lv_obj_create(c);
    lv_obj_set_pos(disp_bg, 0, 0);
    lv_obj_set_size(disp_bg, 236, 46);
    lv_obj_set_style_bg_color(disp_bg, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_border_width(disp_bg, 0, 0);
    lv_obj_set_style_radius(disp_bg, 8, 0);
    lv_obj_clear_flag(disp_bg, LV_OBJ_FLAG_SCROLLABLE);

    g_calc_display = lv_label_create(disp_bg);
    lv_obj_set_width(g_calc_display, lv_pct(100));
    lv_obj_set_style_text_font(g_calc_display, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(g_calc_display, lv_color_hex(pal->text), 0);
    lv_obj_set_style_text_align(g_calc_display, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(g_calc_display, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_label_set_text(g_calc_display, "0");

    static const char* keys[16] = {
        "7","8","9","/",
        "4","5","6","*",
        "1","2","3","-",
        "C","0","=","+"
    };
    for (int i = 0; i < 16; i++) {
        int row = i / 4;
        int col = i % 4;
        bool is_op = (col == 3 || keys[i][0] == '=');
        lv_obj_t* b = GuiCreateButton(c);
        lv_obj_set_pos(b, col * 60, 56 + row * 58);
        lv_obj_set_size(b, 54, 50);
        lv_obj_set_style_bg_color(b, lv_color_hex(is_op ? pal->warn : pal->surface_3), 0);
        lv_obj_set_style_radius(b, 10, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_shadow_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_set_style_shadow_spread(b, 0, 0);
        lv_obj_set_style_shadow_ofs_y(b, 0, 0);
        lv_obj_add_event_cb(b, calc_btn_cb, LV_EVENT_CLICKED, (void*)keys[i]);
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, keys[i]);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(pal->text), 0);
        lv_obj_center(l);
    }
}

static void settings_refresh(void) {
    if (g_set_info) {
        FB_INFO* fb = DrvFbGetInfo();
        OBSIN_TIME tm;
        HalClockGetTime(&tm);

        char disk_line[64];
        if (DrvAtaPresent()) {
            snprintf(disk_line, sizeof(disk_line), "%s", DrvAtaModel());
        } else {
            strcpy(disk_line, "None");
        }

        char vol_line[64];
        if (VolPresent()) {
            snprintf(vol_line, sizeof(vol_line), "FAT12 %u/%u KB free",
                     (unsigned)(VolFreeBytes() / 1024U),
                     (unsigned)(VolTotalBytes() / 1024U));
        } else {
            strcpy(vol_line, "Not formatted");
        }

        lv_label_set_text_fmt(g_set_info,
            "ObsinOS v1.0.0 (x86_64 Long Mode)\n"
            "Display: %ux%u (%u bpp)\n"
            "Memory: %lu / %lu MB free\n"
            "Tasks: %u procs | %u threads\n"
            "PS/2 Mouse: %s\n"
            "IDE Disk: %s\n"
            "Volume: %s\n"
            "Config: %s\n"
            "RTC: %04u-%02u-%02u %02u:%02u:%02u",
            fb->width, fb->height, fb->bpp,
            (unsigned long)(MmGetFreeMemory() / (1024 * 1024)),
            (unsigned long)(MmGetTotalMemory() / (1024 * 1024)),
            PsGetProcessCount(), PsGetThreadCount(),
            DrvMouseIsAvailable() ? "Active (IRQ12)" : "No",
            disk_line, vol_line,
            CfgIsSaved() ? "Saved in CONFIG.CFG" : "Session only",
            tm.year, tm.month, tm.day, tm.hours, tm.minutes, tm.seconds);
    }
    if (g_set_theme_lbl) {
        lv_label_set_text_fmt(g_set_theme_lbl, "Theme: %s", GuiGetThemeName(GuiGetTheme()));
    }
    if (g_set_sound_lbl) {
        lv_label_set_text_fmt(g_set_sound_lbl, "Sound: %s",
                              DrvSoundIsEnabled() ? "ON" : "MUTE");
    }
    if (g_set_brightness_lbl) {
        lv_label_set_text_fmt(g_set_brightness_lbl, "Brightness: %u%%",
                              (unsigned)(GuiGetBrightness() * 5));
    }
    if (g_set_brightness_slider) {
        lv_slider_set_value(g_set_brightness_slider, GuiGetBrightness(), LV_ANIM_OFF);
    }
    if (g_set_volume_lbl) {
        lv_label_set_text_fmt(g_set_volume_lbl, "Volume: %u%%",
                              (unsigned)(GuiGetVolume() * 5));
    }
    if (g_set_volume_slider) {
        lv_slider_set_value(g_set_volume_slider, GuiGetVolume(), LV_ANIM_OFF);
    }
}

static void settings_slider_cb(lv_event_t* e) {
    lv_obj_t* slider = lv_event_get_target(e);
    int32_t value = lv_slider_get_value(slider);
    if (slider == g_set_brightness_slider) {
        GuiSetBrightness((uint8_t)value);
    } else if (slider == g_set_volume_slider) {
        GuiSetVolume((uint8_t)value);
    }
    settings_refresh();
}

static void set_theme_cb(lv_event_t* e) {
    UNUSED(e);
    OBSIN_THEME next = (OBSIN_THEME)((GuiGetTheme() + 1) % THEME_COUNT);
    GuiSelectTheme(next);
    CfgSave((uint8_t)next, GuiGetBrightness(), GuiGetVolume());
    settings_refresh();
}

static void set_sound_cb(lv_event_t* e) {
    UNUSED(e);
    GuiSetVolume(GuiGetVolume() > 0 ? 0 : 10);
    if (GuiGetVolume() > 0) DrvSoundPlayStartup();
    CfgSave((uint8_t)GuiGetTheme(), GuiGetBrightness(), GuiGetVolume());
    settings_refresh();
}

static void set_chime_cb(lv_event_t* e) {
    UNUSED(e);
    DrvSoundPlayStartup();
}

static void set_save_cfg_cb(lv_event_t* e) {
    UNUSED(e);
    CfgSave((uint8_t)GuiGetTheme(), GuiGetBrightness(), GuiGetVolume());
    DrvSoundBeep();
    settings_refresh();
}

static void set_wallpaper_cb(lv_event_t* e) {
    UNUSED(e);
    bool saved = GuiChangeWallpaper();
    if (g_set_wallpaper_status) {
        lv_label_set_text(g_set_wallpaper_status,
            saved ? "Wallpaper changed and saved to IDE disk."
                  : "Wallpaper changed in memory only; connect a disk to persist it.");
    }
    DrvSoundBeep();
}

static void set_lock_cb(lv_event_t* e) { UNUSED(e); GuiLock(); }
static void set_reboot_cb(lv_event_t* e) { UNUSED(e); HalReboot(); }
static void set_shut_cb(lv_event_t* e) { UNUSED(e); HalShutdown(); }

void AppOpenSettings(void) {
    lv_obj_t* c = GuiCreateWindowFrame(APP_ABOUT, "Settings", 220, 90, 560, 320);
    if (!c) return;
    const OBSIN_PALETTE* pal = GuiGetPalette();

    lv_obj_t* left = lv_obj_create(c);
    lv_obj_set_pos(left, 0, 0);
    lv_obj_set_size(left, 300, 262);
    lv_obj_set_style_bg_color(left, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_border_width(left, 1, 0);
    lv_obj_set_style_border_color(left, lv_color_hex(pal->border), 0);
    lv_obj_set_style_radius(left, 8, 0);
    lv_obj_set_style_pad_all(left, 10, 0);

    lv_obj_t* info_title = lv_label_create(left);
    lv_label_set_text(info_title, "System overview");
    lv_obj_set_style_text_color(info_title, lv_color_hex(pal->accent), 0);
    lv_obj_set_style_text_font(info_title, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(info_title, 0, 0);

    g_set_info = lv_label_create(left);
    lv_obj_set_pos(g_set_info, 0, 28);
    lv_obj_set_width(g_set_info, lv_pct(100));
    lv_obj_set_style_text_color(g_set_info, lv_color_hex(pal->text), 0);

    g_set_wallpaper_status = lv_label_create(left);
    lv_obj_set_pos(g_set_wallpaper_status, 0, 190);
    lv_obj_set_width(g_set_wallpaper_status, 270);
    lv_obj_set_style_text_color(g_set_wallpaper_status, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_style_text_font(g_set_wallpaper_status, &lv_font_montserrat_12, 0);
    lv_label_set_text(g_set_wallpaper_status,
        GuiWallpaperIsPersistent() ? "Wallpaper image is saved on the IDE disk."
                                   : "No saved wallpaper file; changes may be temporary.");

    lv_obj_t* b_wallpaper = GuiCreateButton(left);
    lv_obj_set_pos(b_wallpaper, 0, 220);
    lv_obj_set_size(b_wallpaper, 270, 30);
    lv_obj_set_style_bg_color(b_wallpaper, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_border_color(b_wallpaper, lv_color_hex(pal->border), 0);
    lv_obj_set_style_border_width(b_wallpaper, 1, 0);
    lv_obj_set_style_radius(b_wallpaper, 10, 0);
    lv_obj_add_event_cb(b_wallpaper, set_wallpaper_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* wallpaper_label = lv_label_create(b_wallpaper);
    lv_label_set_text(wallpaper_label, "Change wallpaper (save to disk)");
    lv_obj_center(wallpaper_label);

    lv_obj_t* b_theme = GuiCreateButton(c);
    lv_obj_set_pos(b_theme, 312, 0);
    lv_obj_set_size(b_theme, 224, 34);
    lv_obj_set_style_bg_color(b_theme, lv_color_hex(pal->accent), 0);
    lv_obj_set_style_radius(b_theme, 6, 0);
    lv_obj_add_event_cb(b_theme, set_theme_cb, LV_EVENT_CLICKED, NULL);
    g_set_theme_lbl = lv_label_create(b_theme);
    lv_obj_center(g_set_theme_lbl);

    lv_obj_t* b_snd = GuiCreateButton(c);
    lv_obj_set_pos(b_snd, 312, 40);
    lv_obj_set_size(b_snd, 110, 32);
    lv_obj_set_style_bg_color(b_snd, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_radius(b_snd, 6, 0);
    lv_obj_add_event_cb(b_snd, set_sound_cb, LV_EVENT_CLICKED, NULL);
    g_set_sound_lbl = lv_label_create(b_snd);
    lv_obj_center(g_set_sound_lbl);

    lv_obj_t* b_chime = GuiCreateButton(c);
    lv_obj_set_pos(b_chime, 428, 40);
    lv_obj_set_size(b_chime, 108, 32);
    lv_obj_set_style_bg_color(b_chime, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_radius(b_chime, 6, 0);
    lv_obj_add_event_cb(b_chime, set_chime_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* lc = lv_label_create(b_chime);
    lv_label_set_text(lc, "Test sound");
    lv_obj_center(lc);

    g_set_brightness_lbl = lv_label_create(c);
    lv_obj_set_pos(g_set_brightness_lbl, 312, 80);
    lv_obj_set_style_text_color(g_set_brightness_lbl, lv_color_hex(pal->text_dim), 0);
    g_set_brightness_slider = lv_slider_create(c);
    lv_obj_set_pos(g_set_brightness_slider, 312, 100);
    lv_obj_set_size(g_set_brightness_slider, 224, 14);
    lv_slider_set_range(g_set_brightness_slider, 4, 20);
    lv_obj_set_style_bg_color(g_set_brightness_slider, lv_color_hex(pal->surface_3), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_set_brightness_slider, lv_color_hex(pal->accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_set_brightness_slider, lv_color_hex(pal->text), LV_PART_KNOB);
    lv_obj_add_event_cb(g_set_brightness_slider, settings_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);

    g_set_volume_lbl = lv_label_create(c);
    lv_obj_set_pos(g_set_volume_lbl, 312, 122);
    lv_obj_set_style_text_color(g_set_volume_lbl, lv_color_hex(pal->text_dim), 0);
    g_set_volume_slider = lv_slider_create(c);
    lv_obj_set_pos(g_set_volume_slider, 312, 142);
    lv_obj_set_size(g_set_volume_slider, 224, 14);
    lv_slider_set_range(g_set_volume_slider, 0, 20);
    lv_obj_set_style_bg_color(g_set_volume_slider, lv_color_hex(pal->surface_3), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_set_volume_slider, lv_color_hex(pal->accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_set_volume_slider, lv_color_hex(pal->text), LV_PART_KNOB);
    lv_obj_add_event_cb(g_set_volume_slider, settings_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t* b_save = GuiCreateButton(c);
    lv_obj_set_pos(b_save, 312, 166);
    lv_obj_set_size(b_save, 224, 30);
    lv_obj_set_style_bg_color(b_save, lv_color_hex(pal->surface_3), 0);
    lv_obj_set_style_radius(b_save, 6, 0);
    lv_obj_add_event_cb(b_save, set_save_cfg_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* ls = lv_label_create(b_save);
    lv_label_set_text(ls, "Save settings");
    lv_obj_center(ls);

    lv_obj_t* b_lock = GuiCreateButton(c);
    lv_obj_set_pos(b_lock, 312, 204);
    lv_obj_set_size(b_lock, 224, 30);
    lv_obj_set_style_bg_color(b_lock, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_radius(b_lock, 6, 0);
    lv_obj_add_event_cb(b_lock, set_lock_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* ll = lv_label_create(b_lock);
    lv_label_set_text(ll, "Lock screen");
    lv_obj_center(ll);

    lv_obj_t* b_reb = GuiCreateButton(c);
    lv_obj_set_pos(b_reb, 312, 242);
    lv_obj_set_size(b_reb, 108, 30);
    lv_obj_set_style_bg_color(b_reb, lv_color_hex(pal->warn), 0);
    lv_obj_set_style_radius(b_reb, 6, 0);
    lv_obj_add_event_cb(b_reb, set_reboot_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* lr = lv_label_create(b_reb);
    lv_label_set_text(lr, "Restart");
    lv_obj_center(lr);

    lv_obj_t* b_sh = GuiCreateButton(c);
    lv_obj_set_pos(b_sh, 428, 242);
    lv_obj_set_size(b_sh, 108, 30);
    lv_obj_set_style_bg_color(b_sh, lv_color_hex(pal->danger), 0);
    lv_obj_set_style_radius(b_sh, 6, 0);
    lv_obj_add_event_cb(b_sh, set_shut_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* lsh = lv_label_create(b_sh);
    lv_label_set_text(lsh, "Shutdown");
    lv_obj_center(lsh);

    settings_refresh();
}

static void ccompiler_compile_cb(lv_event_t* e) {
    UNUSED(e);
    if (!g_ccompiler_source || !g_ccompiler_output) return;
    int32_t result = 0;
    char program_output[256];
    if (!CSubsetCompile(lv_textarea_get_text(g_ccompiler_source), &result,
                         program_output, sizeof(program_output))) {
        lv_label_set_text(g_ccompiler_output,
            "C subset compile error. Supported:\n"
            "int main(void) with int locals, assignments, return, puts, printf\n"
            "Arithmetic: + - * / and parentheses; printf: %d, %i, %%\n"
            "No loops, pointers, native code, or full ISO C yet.");
        return;
    }
    if (program_output[0]) {
        lv_label_set_text_fmt(g_ccompiler_output,
            "Program output\n\n%s\nExit code: %ld\n"
            "Safe C subset interpreter; it does not execute native binaries.",
            program_output, (long)result);
    } else {
        lv_label_set_text_fmt(g_ccompiler_output,
            "Program output\n\n(no text output)\nExit code: %ld\n"
            "Safe C subset interpreter; it does not execute native binaries.",
            (long)result);
    }
}

void AppOpenCCompiler(void) {
    lv_obj_t* c = GuiCreateWindowFrame(APP_C_COMPILER, "C Compiler (safe subset)", 120, 54, 700, 470);
    if (!c) return;
    const OBSIN_PALETTE* pal = GuiGetPalette();

    lv_obj_t* hint = lv_label_create(c);
    lv_label_set_text(hint, "Safe C subset: int locals, arithmetic, assignments, puts, printf.");
    lv_obj_set_style_text_color(hint, lv_color_hex(pal->text_dim), 0);
    lv_obj_set_pos(hint, 0, 0);

    g_ccompiler_source = lv_textarea_create(c);
    lv_obj_set_pos(g_ccompiler_source, 0, 24);
    lv_obj_set_size(g_ccompiler_source, lv_pct(100), 220);
    lv_obj_set_style_bg_color(g_ccompiler_source, lv_color_hex(pal->surface_2), 0);
    lv_obj_set_style_text_color(g_ccompiler_source, lv_color_hex(pal->text), 0);
    lv_textarea_set_text(g_ccompiler_source,
        "#include <stdio.h>\n\n"
        "int main(void) {\n"
        "    puts(\"Hello, world!\");\n"
        "    return 0;\n"
        "}\n");

    lv_obj_t* compile = GuiCreateButton(c);
    lv_obj_set_pos(compile, 0, 252);
    lv_obj_set_size(compile, 110, 32);
    lv_obj_set_style_bg_color(compile, lv_color_hex(pal->surface_3), 0);
    lv_obj_add_event_cb(compile, ccompiler_compile_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* compile_lbl = lv_label_create(compile);
    lv_label_set_text(compile_lbl, "Run");
    lv_obj_center(compile_lbl);

    g_ccompiler_output = lv_label_create(c);
    lv_obj_set_pos(g_ccompiler_output, 0, 292);
    lv_obj_set_width(g_ccompiler_output, lv_pct(100));
    lv_obj_set_style_text_color(g_ccompiler_output, lv_color_hex(pal->text), 0);
    lv_label_set_text(g_ccompiler_output,
        "Press Run to see the Hello, world! program output.\n"
        "This safe C subset preview does not launch native binaries.");
    GuiFocusObject(g_ccompiler_source);
}
