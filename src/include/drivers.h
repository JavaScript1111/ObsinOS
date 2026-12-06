#ifndef OBSINOS_DRIVERS_H
#define OBSINOS_DRIVERS_H

#include "types.h"
#include "limine.h"
#include "wifi_scan.h"

#define OBSIN_KEY_NONE   0x0000
#define OBSIN_KEY_UP     0x0100
#define OBSIN_KEY_RIGHT  0x0101
#define OBSIN_KEY_DOWN   0x0102
#define OBSIN_KEY_LEFT   0x0103
#define OBSIN_KEY_HOME   0x0104
#define OBSIN_KEY_END    0x0105
#define OBSIN_KEY_PGUP   0x0106
#define OBSIN_KEY_PGDN   0x0107
#define OBSIN_KEY_DEL    0x0108

typedef struct {
    uint8_t  scancode;
    uint16_t keycode;
    char     ascii;
    bool     pressed;
    bool     shift;
    bool     ctrl;
    bool     alt;
} KEY_EVENT;

void DrvKeyboardInit(void);
bool DrvKeyboardHasChar(void);
char DrvKeyboardGetChar(void);
bool DrvKeyboardGetEvent(KEY_EVENT* ev);
void DrvKeyboardFeedByte(uint8_t scancode);

typedef struct {
    int32_t x;
    int32_t y;
    int32_t wheel;
    bool    left_button;
    bool    right_button;
    bool    middle_button;
    bool    available;
} MOUSE_STATE;

void    DrvMouseInit(int32_t screen_width, int32_t screen_height);
void    DrvMouseGetState(MOUSE_STATE* state);
int32_t DrvMouseConsumeWheel(void);
bool    DrvMouseIsAvailable(void);
void    DrvMouseFeedByte(uint8_t data);
void    DrvInputPoll(void);

typedef struct {
    uint32_t* address;
    uint32_t  width;
    uint32_t  height;
    uint32_t  pitch;
    uint16_t  bpp;
} FB_INFO;

void     DrvFbInit(struct limine_framebuffer* fb);
FB_INFO* DrvFbGetInfo(void);
void     DrvFbPutPixel(uint32_t x, uint32_t y, uint32_t color);
void     DrvFbBlitRect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint32_t* pixels);

/* Polling driver for the QEMU Intel 82540EM (e1000) virtual Ethernet device. */
bool DrvNetInit(void);
bool DrvNetIsReady(void);
/* AX200 discovery and optional Limine-loaded firmware. Device support is still staged. */
void DrvWifiInit(const struct limine_module_response* modules);
void DrvWifiPoll(void);
bool DrvWifiAx200Present(void);
bool DrvWifiGetAx200Firmware(const uint8_t** data, size_t* size);
const char* DrvWifiAx200Status(void);
bool DrvWifiStartPassiveScan(void);
bool DrvWifiStationStartScan(void* context);
size_t DrvWifiScanResultCount(void);
bool DrvWifiGetScanResult(size_t index, WIFI_BSS_INFO* bss,
                          int8_t* rssi_dbm);
int DrvWifiScanState(void);
bool DrvWifiScanFinished(bool* success);
struct WIFI_STATION;
/* Copy a completed AX200 scan into an active station coordinator scan cache. */
bool DrvWifiImportScanResults(struct WIFI_STATION* station);
bool DrvWifiBindStationRx(struct WIFI_STATION* station);
bool DrvNetGetMac(uint8_t mac[6]);
bool DrvNetSendFrame(const void* frame, uint16_t length);
bool DrvNetReceiveFrame(void* frame, uint16_t capacity, uint16_t* length);
void NetInit(void);
void NetPoll(void);
/* Explicit opt-in test mode, enabled only by the special Limine test module. */
void NetInternetSelfTestEnable(void);
bool NetHasDhcpLease(void);
bool NetGetIpv4(uint8_t address[4]);

typedef struct {
    uint16_t hertz;
    uint16_t ticks;
} SOUND_NOTE;

void DrvSoundInit(void);
void DrvSoundTick(void);
void DrvSoundPlay(const SOUND_NOTE* notes, uint16_t count, bool repeat);
void DrvSoundStop(void);
bool DrvSoundIsPlaying(void);
void DrvSoundSetEnabled(bool enabled);
bool DrvSoundIsEnabled(void);
void DrvSoundPlayStartup(void);
void DrvSoundPlayMarch(void);
void DrvSoundPlayWaltz(void);
void DrvSoundPlayNom(void);
void DrvSoundPlayBurp(void);
void DrvSoundBeep(void);
void DrvSoundAlert(void);

bool        DrvAtaInit(void);
bool        DrvAtaPresent(void);
uint32_t    DrvAtaSectors(void);
const char* DrvAtaModel(void);
bool        DrvAtaRead(uint32_t lba, void* buffer, uint16_t count);
bool        DrvAtaWrite(uint32_t lba, const void* buffer, uint16_t count);
bool        DrvAtaFlush(void);

#endif
