#ifndef OBSINOS_GUI_H
#define OBSINOS_GUI_H

#include "types.h"
#include "fs.h"
#include "drivers.h"
#include "lvgl.h"

typedef enum {
    APP_MY_COMPUTER = 0,
    APP_NOTEPAD,
    APP_CMD,
    APP_CALCULATOR,
    APP_PAINT,
    APP_SNAKE,
    APP_MINES,
    APP_MUSIC,
    APP_CHEESY,
    APP_ABOUT,
    APP_C_COMPILER,
    APP_BROWSER,
    APP_COUNT
} OBSIN_APP_ID;

typedef struct {
    uint32_t bg_desktop;
    uint32_t surface;
    uint32_t surface_2;
    uint32_t surface_3;
    uint32_t border;
    uint32_t accent;
    uint32_t text;
    uint32_t text_dim;
    uint32_t danger;
    uint32_t good;
    uint32_t warn;
} OBSIN_PALETTE;

void GuiInit(void);
void GuiTask(void);
lv_obj_t* GuiCreateButton(lv_obj_t* parent);
void GuiOpenApp(OBSIN_APP_ID app_id);
void GuiCloseApp(OBSIN_APP_ID app_id);
/* Session-only Files callback privilege; not a process-isolation boundary. */
bool GuiAppHasRootAccess(OBSIN_APP_ID app_id);
void GuiLock(void);
void GuiUnlock(void);
bool GuiIsLocked(void);
void GuiSelectTheme(OBSIN_THEME theme);
bool GuiChangeWallpaper(void);
bool GuiWallpaperIsPersistent(void);
OBSIN_THEME GuiGetTheme(void);
const char* GuiGetThemeName(OBSIN_THEME theme);
const OBSIN_PALETTE* GuiGetPalette(void);
void GuiSetBrightness(uint8_t level);
uint8_t GuiGetBrightness(void);
void GuiSetVolume(uint8_t level);
uint8_t GuiGetVolume(void);

lv_obj_t* GuiCreateWindowFrame(OBSIN_APP_ID id, const char* title,
                               lv_coord_t x, lv_coord_t y,
                               lv_coord_t w, lv_coord_t h);
void GuiFocusObject(lv_obj_t* obj);
bool GuiIsWindowOpen(OBSIN_APP_ID id);
bool GuiIsWindowActive(OBSIN_APP_ID id);

void AppOpenFiles(void);
void AppRefreshFiles(void);
void AppOpenNotepad(void);
void AppOpenTerminal(void);
void AppOpenCalculator(void);
void AppOpenSettings(void);
void AppOpenCCompiler(void);
void AppOpenBrowser(void);
void AppBrowserOnClosed(void);

void AppOpenPaint(void);
void AppOpenSnake(void);
void AppOpenMines(void);
void AppOpenMusic(void);
void AppOpenCheesy(void);

void AppOnWindowClosed(OBSIN_APP_ID id);
void AppWindowGeometryChanged(OBSIN_APP_ID id);
void AppTick(uint64_t now_ms);
void AppHandleKey(const KEY_EVENT* ev);

#endif
