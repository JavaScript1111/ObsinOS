#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../src/include/mm.h"

void HalPrintf(const char* format, ...) { (void)format; }

int main(void) {
    const size_t memory_size = 32U * 1024U * 1024U;
    void* memory = aligned_alloc(PAGE_SIZE, memory_size);
    assert(memory != NULL);
    memset(memory, 0, memory_size);

    struct limine_memmap_entry usable = {
        .base = 0,
        .length = memory_size,
        .type = LIMINE_MEMMAP_USABLE
    };
    struct limine_memmap_entry* entries[] = { &usable };
    struct limine_memmap_response map = {
        .entry_count = 1,
        .entries = entries
    };
    uint64_t hhdm = (uint64_t)(uintptr_t)memory;
    MmInitPmm(&map, hhdm);

    const uint64_t dma_limit = 4U * 1024U * 1024U;
    uint64_t first = MmAllocDmaPages(700, dma_limit);
    assert(first != 0);
    assert((first & (PAGE_SIZE - 1U)) == 0);
    assert(first + 700U * PAGE_SIZE <= dma_limit);
    assert(MmAllocDmaPages(69, dma_limit) == 0);

    MmFreeContiguousPages(first, 700);
    uint64_t second = MmAllocDmaPages(768, dma_limit);
    assert(second != 0);
    assert(second + 768U * PAGE_SIZE <= dma_limit);
    assert(MmAllocDmaPages(1, dma_limit) == 0);

    free(memory);
    puts("bounded contiguous DMA page allocator vectors passed");
    return 0;
}
