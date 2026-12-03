#include "../include/fs.h"
#include "../include/mm.h"
#include "../include/hal.h"
#include "../include/rtl.h"
#include "../include/ob.h"
#include "../include/ps.h"

static FS_NODE g_files[FS_MAX_FILES];
static const uint16_t g_root_dir_mode = 0755;

static bool fs_has_access(const FS_NODE* node, uint16_t owner_bit,
                          uint16_t group_bit, uint16_t other_bit) {
    if (!node || !node->in_use) return false;
    uint32_t uid = PsGetCurrentUid();
    uint32_t gid = PsGetCurrentGid();
    if (uid == 0) return true;
    if (uid == node->owner_uid) return (node->mode & owner_bit) != 0;
    if (gid == node->owner_gid) return (node->mode & group_bit) != 0;
    return (node->mode & other_bit) != 0;
}

bool FsNodeCanRead(const FS_NODE* node) {
    return fs_has_access(node, 0400, 0040, 0004);
}

bool FsNodeCanWrite(const FS_NODE* node) {
    return fs_has_access(node, 0200, 0020, 0002);
}

bool FsNodeCanDelete(const FS_NODE* node) {
    UNUSED(node);
    /* All RAM-disk entries live in / owned by root with mode 0755. */
    return PsGetCurrentUid() == 0 || (g_root_dir_mode & 0002) != 0;
}

static const char* strip_drive(const char* path) {
    if (!path) return "";
    if ((path[0] == 'C' || path[0] == 'c') && path[1] == ':') {
        path += 2;
    }
    while (*path == '\\' || *path == '/') {
        path++;
    }
    return path;
}

static NTSTATUS fs_create_node(const char* path, bool is_directory) {
    const char* clean = strip_drive(path);
    if (!clean || clean[0] == '\0' || strlen(clean) >= FS_MAX_FILENAME) return STATUS_INVALID_PARAMETER;
    for (const char* p = clean; *p; p++) {
        if (*p == '/' || *p == '\\') return STATUS_INVALID_PARAMETER;
    }
    for (size_t i = 0; i < FS_MAX_FILES; i++) {
        if (g_files[i].in_use && strcasecmp(g_files[i].name, clean) == 0)
            return STATUS_UNSUCCESSFUL;
    }
    for (size_t i = 0; i < FS_MAX_FILES; i++) {
        if (!g_files[i].in_use) {
            FS_NODE* node = &g_files[i];
            memset(node, 0, sizeof(*node));
            strncpy(node->name, clean, FS_MAX_FILENAME - 1);
            node->is_directory = is_directory;
            node->owner_uid = PsGetCurrentUid();
            node->owner_gid = PsGetCurrentGid();
            node->mode = is_directory ? 0755 : 0644;
            node->in_use = true;
            if (!is_directory) {
                node->capacity = 1024;
                node->data = (uint8_t*)ExAllocatePool(node->capacity);
                if (!node->data) {
                    memset(node, 0, sizeof(*node));
                    return STATUS_NO_MEMORY;
                }
            }
            return STATUS_SUCCESS;
        }
    }
    return STATUS_NO_MEMORY;
}

NTSTATUS FsCreateFile(const char* path) {
    if (PsGetCurrentUid() != 0 && (g_root_dir_mode & 0002) == 0)
        return STATUS_ACCESS_DENIED;
    return fs_create_node(path, false);
}

NTSTATUS FsCreateDirectory(const char* path) {
    if (PsGetCurrentUid() != 0 && (g_root_dir_mode & 0002) == 0)
        return STATUS_ACCESS_DENIED;
    return fs_create_node(path, true);
}

static void create_default_file(const char* name, const char* content) {
    HANDLE h = FsOpen(name, true);
    if (h != INVALID_HANDLE_VALUE) {
        size_t written = 0;
        FsWrite(h, content, strlen(content), &written);
        FsClose(h);
    }
}

void FsInit(void) {
    memset(g_files, 0, sizeof(g_files));

    create_default_file("C:\\README.TXT",
        "Welcome to ObsinOS v1.0.0!\r\n"
        "64-bit x86_64 Operating System with NT-style Hybrid Kernel.\r\n"
        "Drive C:\\ is mounted in RAM-disk.\r\n"
        "IDE FAT12 persistence & CONFIG.CFG supported when a disk is attached.\r\n");

    create_default_file("C:\\NOTES.TXT",
        "My Notes in ObsinOS Notepad.\r\n"
        "You can edit and save this file!\r\n");

    HalPrintf("[FS] RAM-Disk File System mounted at C:\\\n");
}

HANDLE FsOpen(const char* path, bool create_if_missing) {
    const char* clean = strip_drive(path);
    if (!clean || clean[0] == '\0') return INVALID_HANDLE_VALUE;

    FS_NODE* target = NULL;
    for (size_t i = 0; i < FS_MAX_FILES; i++) {
        if (g_files[i].in_use && strcmp(g_files[i].name, clean) == 0) {
            target = &g_files[i];
            break;
        }
    }

    if (!target && create_if_missing && PsGetCurrentUid() == 0) {
        for (size_t i = 0; i < FS_MAX_FILES; i++) {
            if (!g_files[i].in_use) {
                target = &g_files[i];
                memset(target, 0, sizeof(FS_NODE));
                strncpy(target->name, clean, FS_MAX_FILENAME - 1);
                target->in_use = true;
                target->owner_uid = PsGetCurrentUid();
                target->owner_gid = PsGetCurrentGid();
                target->mode = 0644;
                target->capacity = 1024;
                target->data = (uint8_t*)ExAllocatePool(target->capacity);
                if (!target->data) {
                    memset(target, 0, sizeof(*target));
                    return INVALID_HANDLE_VALUE;
                }
                break;
            }
        }
    }

    if (!target || target->is_directory || !target->data) return INVALID_HANDLE_VALUE;

    FS_FILE_HANDLE* fh = (FS_FILE_HANDLE*)ExAllocatePool(sizeof(FS_FILE_HANDLE));
    if (!fh) return INVALID_HANDLE_VALUE;
    fh->node = target;
    fh->offset = 0;
    return (HANDLE)fh;
}

NTSTATUS FsRead(HANDLE file, void* buffer, size_t size, size_t* bytes_read) {
    if (file == INVALID_HANDLE_VALUE || !buffer) return STATUS_INVALID_PARAMETER;
    FS_FILE_HANDLE* fh = (FS_FILE_HANDLE*)file;
    if (!fh->node || !fh->node->in_use) return STATUS_NOT_FOUND;
    if (!FsNodeCanRead(fh->node)) return STATUS_ACCESS_DENIED;

    size_t avail = (fh->offset < fh->node->size) ? (fh->node->size - fh->offset) : 0;
    size_t to_read = (size < avail) ? size : avail;
    if (to_read > 0) {
        memcpy(buffer, fh->node->data + fh->offset, to_read);
        fh->offset += to_read;
    }
    if (bytes_read) *bytes_read = to_read;
    return STATUS_SUCCESS;
}

NTSTATUS FsWrite(HANDLE file, const void* buffer, size_t size, size_t* bytes_written) {
    if (file == INVALID_HANDLE_VALUE || !buffer) return STATUS_INVALID_PARAMETER;
    FS_FILE_HANDLE* fh = (FS_FILE_HANDLE*)file;
    if (!fh->node || !fh->node->in_use) return STATUS_NOT_FOUND;
    if (!FsNodeCanWrite(fh->node)) return STATUS_ACCESS_DENIED;

    size_t needed = fh->offset + size;
    if (needed > fh->node->capacity) {
        size_t new_cap = ALIGN_UP(needed, 1024);
        uint8_t* new_data = (uint8_t*)ExReallocatePool(fh->node->data, new_cap);
        if (!new_data) return STATUS_NO_MEMORY;
        fh->node->data = new_data;
        fh->node->capacity = new_cap;
    }

    memcpy(fh->node->data + fh->offset, buffer, size);
    fh->offset += size;
    if (fh->offset > fh->node->size) {
        fh->node->size = fh->offset;
    }
    if (bytes_written) *bytes_written = size;
    return STATUS_SUCCESS;
}

NTSTATUS FsReplaceFile(const char* path, const void* data, size_t size) {
    if (!path || (!data && size != 0)) return STATUS_INVALID_PARAMETER;
    const char* clean = strip_drive(path);
    if (!clean || clean[0] == '\0' || strlen(clean) >= FS_MAX_FILENAME)
        return STATUS_INVALID_PARAMETER;
    for (const char* p = clean; *p; p++) {
        if (*p == '/' || *p == '\\') return STATUS_INVALID_PARAMETER;
    }

    FS_NODE* node = NULL;
    for (size_t i = 0; i < FS_MAX_FILES; i++) {
        if (g_files[i].in_use && strcasecmp(g_files[i].name, clean) == 0) {
            node = &g_files[i];
            break;
        }
    }
    if (!node) {
        NTSTATUS create_status = FsCreateFile(path);
        if (!NT_SUCCESS(create_status)) return create_status;
        for (size_t i = 0; i < FS_MAX_FILES; i++) {
            if (g_files[i].in_use && strcasecmp(g_files[i].name, clean) == 0) {
                node = &g_files[i];
                break;
            }
        }
    }
    if (!node || node->is_directory || !node->data) return STATUS_INVALID_PARAMETER;
    if (!FsNodeCanWrite(node)) return STATUS_ACCESS_DENIED;

    if (size > node->capacity) {
        size_t capacity = ALIGN_UP(size, 1024);
        uint8_t* replacement = (uint8_t*)ExReallocatePool(node->data, capacity);
        if (!replacement) return STATUS_NO_MEMORY;
        node->data = replacement;
        node->capacity = capacity;
    }
    if (size != 0) memcpy(node->data, data, size);
    node->size = size;
    return STATUS_SUCCESS;
}

void FsClose(HANDLE file) {
    if (file != INVALID_HANDLE_VALUE) {
        ExFreePool((void*)file);
    }
}

NTSTATUS FsDelete(const char* path) {
    const char* clean = strip_drive(path);
    for (size_t i = 0; i < FS_MAX_FILES; i++) {
        if (g_files[i].in_use && strcmp(g_files[i].name, clean) == 0) {
            if (!FsNodeCanDelete(&g_files[i])) return STATUS_ACCESS_DENIED;
            if (g_files[i].data) ExFreePool(g_files[i].data);
            memset(&g_files[i], 0, sizeof(FS_NODE));
            return STATUS_SUCCESS;
        }
    }
    return STATUS_NOT_FOUND;
}

size_t FsListDir(const char* path, char* out_buf, size_t buf_size) {
    UNUSED(path);
    if (!out_buf || buf_size == 0) return 0;
    size_t pos = 0;
    for (size_t i = 0; i < FS_MAX_FILES; i++) {
        if (g_files[i].in_use && FsNodeCanRead(&g_files[i]) && pos < buf_size) {
            int n = snprintf(out_buf + pos, (buf_size > pos) ? (buf_size - pos) : 0,
                             "C:\\%s  (%llu bytes)\n", g_files[i].name, (uint64_t)g_files[i].size);
            if (n > 0) {
                size_t remaining = buf_size - pos;
                pos += ((size_t)n < remaining) ? (size_t)n : remaining - 1;
            }
        }
    }
    return pos;
}

FS_NODE* FsGetFileList(size_t* count) {
    if (count) *count = FS_MAX_FILES;
    return g_files;
}
