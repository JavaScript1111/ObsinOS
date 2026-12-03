#include "../include/mm.h"
#include "../include/hal.h"
#include "../include/rtl.h"

#define POOL_INITIAL_PAGES 2048

typedef struct _POOL_BLOCK {
    size_t              size;
    bool                free;
    struct _POOL_BLOCK* next;
} POOL_BLOCK;

static POOL_BLOCK* g_heap_head = NULL;
static POOL_BLOCK* g_heap_rover = NULL;

void MmInitPool(void) {
    size_t pages = 4096;
    uint64_t first_phys = MmAllocContiguousPages(pages);
    if (!first_phys) {
        pages = POOL_INITIAL_PAGES;
        first_phys = MmAllocContiguousPages(pages);
    }
    if (!first_phys) {
        HalPrintf("[MM] Pool init failed: no memory\n");
        return;
    }

    g_heap_head = (POOL_BLOCK*)(first_phys + MmGetHhdmOffset());
    g_heap_head->size = (pages * PAGE_SIZE) - sizeof(POOL_BLOCK);
    g_heap_head->free = true;
    g_heap_head->next = NULL;
    g_heap_rover = g_heap_head;

    HalPrintf("[MM] Kernel Pool initialized (%u KB)\n", (uint32_t)(g_heap_head->size / 1024));
}

void* ExAllocatePool(size_t size) {
    if (size == 0) return NULL;
    size = ALIGN_UP(size, 16);

    if (!g_heap_head) return NULL;
    POOL_BLOCK* start = g_heap_rover ? g_heap_rover : g_heap_head;
    POOL_BLOCK* curr = start;
    do {
        if (curr->free && curr->size >= size) {
            if (curr->size >= size + sizeof(POOL_BLOCK) + 16) {
                POOL_BLOCK* next_block = (POOL_BLOCK*)((uint8_t*)curr + sizeof(POOL_BLOCK) + size);
                next_block->size = curr->size - size - sizeof(POOL_BLOCK);
                next_block->free = true;
                next_block->next = curr->next;

                curr->size = size;
                curr->next = next_block;
            }
            curr->free = false;
            g_heap_rover = curr->next ? curr->next : g_heap_head;
            void* ptr = (void*)((uint8_t*)curr + sizeof(POOL_BLOCK));
            memset(ptr, 0, size);
            return ptr;
        }
        curr = curr->next ? curr->next : g_heap_head;
    } while (curr != start);

    HalPrintf("[MM] ExAllocatePool(%llu) failed: out of heap!\n", (uint64_t)size);
    return NULL;
}

void ExFreePool(void* ptr) {
    if (!ptr) return;

    POOL_BLOCK* block = (POOL_BLOCK*)((uint8_t*)ptr - sizeof(POOL_BLOCK));
    block->free = true;

    /* Coalesce adjacent free blocks */
    POOL_BLOCK* curr = g_heap_head;
    while (curr) {
        if (curr->free && curr->next && curr->next->free) {
            if ((uint8_t*)curr + sizeof(POOL_BLOCK) + curr->size == (uint8_t*)curr->next) {
                if (g_heap_rover == curr->next) g_heap_rover = curr;
                curr->size += sizeof(POOL_BLOCK) + curr->next->size;
                curr->next = curr->next->next;
                continue;
            }
        }
        curr = curr->next;
    }
}

void* ExReallocatePool(void* ptr, size_t new_size) {
    if (!ptr) return ExAllocatePool(new_size);
    if (new_size == 0) {
        ExFreePool(ptr);
        return NULL;
    }

    POOL_BLOCK* block = (POOL_BLOCK*)((uint8_t*)ptr - sizeof(POOL_BLOCK));
    if (block->size >= new_size) {
        return ptr;
    }

    void* new_ptr = ExAllocatePool(new_size);
    if (new_ptr) {
        memcpy(new_ptr, ptr, block->size);
        ExFreePool(ptr);
    }
    return new_ptr;
}
