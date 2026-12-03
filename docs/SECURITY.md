# Identity and filesystem permissions

The process table now carries a UID and GID. The initial `System` process runs as UID 0 (`root`), and threads/apps execute in that process context. `PsCreateProcessAsUser` allows the kernel to assign credentials when it creates a process.

RAM-disk nodes carry an owner and Unix-style mode bits. Reads and writes are checked at the filesystem API; UID 0 bypasses those discretionary checks. The RAM-disk root directory is root-owned and mode `0755`, so creating or deleting entries requires UID 0. FAT12 volume formatting, directory creation, file writes, and deletion are also restricted to UID 0. The Files app has a real Delete action for regular files in the RAM disk and the mounted FAT12 volume; it displays RAM-file ownership/mode and the active UID. The Terminal `id` command prints the current UID/GID.

## Important security boundary

This kernel currently has no user-mode application execution, syscall boundary, per-process address-space isolation, account database, or login/password flow. The GUI and its apps run in ring 0 as the `System` process, so they currently inherit UID 0. These UID checks are real kernel/filesystem policy checks, but they are **not a security boundary against arbitrary kernel code** and do not make this a secure multi-user OS.

The filesystem currently exposes a flat RAM disk and an optional FAT12 data volume. It does not mount the boot ISO/EFI system partition or expose the loaded kernel image as a file. Therefore the Files app can permanently delete files on the mounted FAT12 volume, but it cannot delete the currently loaded kernel or bootloader files through the current filesystem namespace.
