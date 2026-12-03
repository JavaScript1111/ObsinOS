#include "../include/mm.h"
#include "../include/hal.h"
#include "../include/rtl.h"

#define MMIO_VIRT_BASE       0xFFFFC00000000000ULL
#define MMIO_VIRT_CAPACITY   0x40000000ULL
#define MMIO_MAX_MAP_SIZE    (16U * 1024U * 1024U)
#define MMIO_GUARD_SIZE      PAGE_SIZE

static uint64_t* g_kernel_pml4 = NULL;
static uint64_t g_mmio_next_offset;
static bool g_mmio_slot_reserved;

void MmInitVmm(void) {
    uint64_t cr3 = 0;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    g_kernel_pml4 = (uint64_t*)((cr3 & ~0xFFFULL) + MmGetHhdmOffset());
    g_mmio_next_offset = 0;
    g_mmio_slot_reserved = false;
    HalPrintf("[MM] VMM initialized (Kernel PML4 at %p)\n", g_kernel_pml4);
}

uint64_t* MmGetKernelPml4(void) {
    return g_kernel_pml4;
}

static uint64_t* get_next_level(uint64_t* table, size_t index, bool allocate, uint64_t flags) {
    if (table[index] & PTE_PRESENT) {
        return (uint64_t*)((table[index] & 0x000FFFFFFFFFF000ULL) + MmGetHhdmOffset());
    }
    if (!allocate) {
        return NULL;
    }
    uint64_t new_page = MmAllocPage();
    if (!new_page) {
        return NULL;
    }
    table[index] = new_page | PTE_PRESENT | PTE_WRITABLE | (flags & PTE_USER);
    return (uint64_t*)(new_page + MmGetHhdmOffset());
}

bool MmMapPage(uint64_t* pml4, uint64_t virt, uint64_t phys, uint64_t flags) {
    if (!pml4) pml4 = g_kernel_pml4;
    if (!pml4 || (virt & (PAGE_SIZE - 1U)) || (phys & (PAGE_SIZE - 1U))) return false;

    size_t pml4_idx = (virt >> 39) & 0x1FF;
    size_t pdpt_idx = (virt >> 30) & 0x1FF;
    size_t pd_idx   = (virt >> 21) & 0x1FF;
    size_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t* pdpt = get_next_level(pml4, pml4_idx, true, flags);
    if (!pdpt) return false;

    uint64_t* pd = get_next_level(pdpt, pdpt_idx, true, flags);
    if (!pd) return false;

    uint64_t* pt = get_next_level(pd, pd_idx, true, flags);
    if (!pt || (pt[pt_idx] & PTE_PRESENT)) return false;

    pt[pt_idx] = (phys & 0x000FFFFFFFFFF000ULL) | flags | PTE_PRESENT;
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    return true;
}

void MmUnmapPage(uint64_t* pml4, uint64_t virt) {
    if (!pml4) pml4 = g_kernel_pml4;
    if (!pml4) return;

    size_t pml4_idx = (virt >> 39) & 0x1FF;
    size_t pdpt_idx = (virt >> 30) & 0x1FF;
    size_t pd_idx   = (virt >> 21) & 0x1FF;
    size_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t* pdpt = get_next_level(pml4, pml4_idx, false, 0);
    if (!pdpt) return;

    uint64_t* pd = get_next_level(pdpt, pdpt_idx, false, 0);
    if (!pd) return;

    uint64_t* pt = get_next_level(pd, pd_idx, false, 0);
    if (!pt) return;

    pt[pt_idx] = 0;
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

bool MmMapDeviceMemory(uint64_t phys_addr, size_t length, volatile void** mapped) {
    if (!g_kernel_pml4 || !mapped || length == 0 || length > MMIO_MAX_MAP_SIZE ||
        phys_addr > UINT64_MAX - (uint64_t)length) return false;

    uint64_t last = phys_addr + (uint64_t)length - 1U;
    if (last > 0x000FFFFFFFFFFFFFULL) return false;
    uint64_t page_offset = phys_addr & (PAGE_SIZE - 1U);
    uint64_t phys_page = phys_addr & ~(uint64_t)(PAGE_SIZE - 1U);
    uint64_t span = ALIGN_UP(page_offset + (uint64_t)length, PAGE_SIZE);
    uint64_t reserve = span + MMIO_GUARD_SIZE;
    if (reserve > MMIO_VIRT_CAPACITY - g_mmio_next_offset) return false;

    if (!g_mmio_slot_reserved) {
        size_t pml4_index = (MMIO_VIRT_BASE >> 39) & 0x1FF;
        if (g_kernel_pml4[pml4_index] != 0) return false;
        g_mmio_slot_reserved = true;
    }

    uint64_t virtual_page = MMIO_VIRT_BASE + g_mmio_next_offset;
    size_t page_count = (size_t)(span / PAGE_SIZE);
    size_t mapped_pages = 0;
    /* PWT|PCD select the uncached device type in the default x86 PAT.
       Avoid NX until the kernel explicitly enables EFER.NXE. */
    const uint64_t flags = PTE_WRITABLE | (1ULL << 3) | (1ULL << 4);
    for (; mapped_pages < page_count; mapped_pages++) {
        if (!MmMapPage(g_kernel_pml4, virtual_page + mapped_pages * PAGE_SIZE,
                       phys_page + mapped_pages * PAGE_SIZE, flags)) break;
    }
    if (mapped_pages != page_count) {
        while (mapped_pages > 0) {
            mapped_pages--;
            MmUnmapPage(g_kernel_pml4,
                        virtual_page + mapped_pages * PAGE_SIZE);
        }
        return false;
    }

    g_mmio_next_offset += reserve;
    *mapped = (volatile void*)(uintptr_t)(virtual_page + page_offset);
    return true;
}

uint64_t MmGetPhysAddr(uint64_t* pml4, uint64_t virt) {
    if (!pml4) pml4 = g_kernel_pml4;
    if (!pml4) return 0;

    size_t pml4_idx = (virt >> 39) & 0x1FF;
    size_t pdpt_idx = (virt >> 30) & 0x1FF;
    size_t pd_idx   = (virt >> 21) & 0x1FF;
    size_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t* pdpt = get_next_level(pml4, pml4_idx, false, 0);
    if (!pdpt) return 0;

    uint64_t* pd = get_next_level(pdpt, pdpt_idx, false, 0);
    if (!pd) return 0;

    uint64_t* pt = get_next_level(pd, pd_idx, false, 0);
    if (!pt || !(pt[pt_idx] & PTE_PRESENT)) return 0;

    return (pt[pt_idx] & 0x000FFFFFFFFFF000ULL) | (virt & 0xFFF);
}
