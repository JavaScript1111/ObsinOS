#include "../include/types.h"
#include "../include/hal.h"
#include "../include/mm.h"
#include "../include/ob.h"
#include "../include/ps.h"
#include "../include/fs.h"
#include "../include/drivers.h"
#include "../include/pci.h"
#include "../include/gui.h"
#include "limine.h"

__attribute__((used, section(".limine_requests")))
static volatile LIMINE_BASE_REVISION(2);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request g_fb_req = {
    .id = LIMINE_FRAMEBUFFER_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request g_memmap_req = {
    .id = LIMINE_MEMMAP_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request g_hhdm_req = {
    .id = LIMINE_HHDM_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_rsdp_request g_rsdp_req = {
    .id = LIMINE_RSDP_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request g_module_req = {
    .id = LIMINE_MODULE_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile LIMINE_REQUESTS_END_MARKER;

static bool contains_text(const char* text, const char* needle) {
    if (!text || !needle || !*needle) return false;
    for (const char* start = text; *start; start++) {
        const char* a = start;
        const char* b = needle;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*b) return true;
    }
    return false;
}

static bool nettest_module_present(const struct limine_module_response* modules) {
    if (!modules || !modules->modules) return false;
    for (uint64_t i = 0; i < modules->module_count; i++) {
        const struct limine_file* file = modules->modules[i];
        if (file && (contains_text(file->path, "obsinos-nettest") ||
                     contains_text(file->cmdline, "obsinos-nettest"))) return true;
    }
    return false;
}

void KeMain(void) {
    HalCli();
    HalSerialInit();
    /* Port 0xE9 is a passive QEMU/Bochs debug sink; it is harmless when absent. */
    HalDebugconEnable(true);
    HalPrintf("\n========================================\n");
    HalPrintf("  ObsinOS v1.0.0\n");
    HalPrintf("  64-bit x86_64 NT-style Hybrid Kernel\n");
    HalPrintf("========================================\n");

    if (!LIMINE_BASE_REVISION_SUPPORTED) {
        HalPrintf("[KE] Limine base revision not supported!\n");
        for (;;) HalHlt();
    }

    if (!g_fb_req.response || g_fb_req.response->framebuffer_count < 1 ||
        !g_memmap_req.response || !g_hhdm_req.response) {
        HalPrintf("[KE] Missing Limine bootloader responses!\n");
        for (;;) HalHlt();
    }

    uint64_t hhdm_offset = g_hhdm_req.response->offset;
    uint64_t rsdp_addr = g_rsdp_req.response ? (uint64_t)g_rsdp_req.response->address : 0;

    HalInitGdt();
    HalInitIdt();
    HalInitPic();
    HalInitApic(hhdm_offset);
    HalAcpiInit(rsdp_addr, hhdm_offset);
    HalClockInit();

    MmInitPmm(g_memmap_req.response, hhdm_offset);
    MmInitVmm();
    MmInitPool();

    ObInit();
    PsInit();
    FsInit();

    struct limine_framebuffer* fb = g_fb_req.response->framebuffers[0];
    DrvFbInit(fb);
    PciEnumerate();
    DrvWifiInit(g_module_req.response);
    if (nettest_module_present(g_module_req.response)) NetInternetSelfTestEnable();
    (void)DrvNetInit();
    NetInit();
    DrvKeyboardInit();
    DrvMouseInit((int32_t)fb->width, (int32_t)fb->height);
    DrvSoundInit();
    DrvAtaInit();
    VolInit();
    CfgInit();

    HalInitTimer(1000);
    HalSti();

    GuiInit();
    DrvSoundPlayStartup();

    HalPrintf("[KE] ObsinOS boot complete. Entering GUI loop.\n");
    for (;;) {
        DrvInputPoll();
        DrvWifiPoll();
        NetPoll();
        GuiTask();
        HalHlt();
    }
}
