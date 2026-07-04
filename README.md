# FooSH — A FAT-based Virtual Disk Shell (C)

A user-space simulation of a **FAT (File Allocation Table) style file system**, backed by a POSIX shared-memory segment acting as a "virtual disk," with a small interactive shell (`foosh`) to navigate and manipulate it — much like a stripped-down `cmd.exe`/`sh` talking to a real disk.

## Overview

The project has two executables that share a virtual disk through **System V shared memory**:

| Binary | Purpose |
|---|---|
| `diskmanager` | Creates or destroys the virtual disk (formats it with a superblock, free-block bitmap, and root directory) |
| `foosh` | Interactive shell that mounts the disk and lets you run filesystem commands against it |

Because the disk lives in shared memory, it persists across multiple runs of `foosh` until explicitly removed with `diskmanager remove` — just like a real disk survives program restarts.

## Disk Layout

The virtual disk is a flat array of **65536 blocks × 1024 bytes** (64 MB total), laid out as:

| Blocks | Contents |
|---|---|
| `0` | Superblock — total blocks, free blocks, root directory block number |
| `1–8` | Free-block bitmap (8192 bits, one per reserved region) |
| `9–264` | File Allocation Table (FAT) — one 4-byte entry per data block, chaining a file's blocks together |
| `265` | Root directory block (contains `.` and `..` entries) |
| `266+` | Data blocks for files and directories |

Each directory entry (`struct metadata`) stores a type flag (file/directory), a 23-character name, a size, and the block number where its data (or FAT chain) begins.

## Building

```bash
make        # builds both diskmanager and foosh
make clean  # removes the binaries
```

Requires `gcc` and a POSIX-compliant OS (uses `sys/ipc.h`, `sys/shm.h`).

## Usage

**1. Create the virtual disk:**
```bash
./diskmanager create
```

**2. Launch the shell:**
```bash
./foosh
```
```
+++ Number of blocks = 65536
+++ Number of free blocks = 65270
+++ First block of the root directory = 265
[foosh] VD:/> 
```

**3. Supported commands:**

| Command | Aliases | Description |
|---|---|---|
| `cd <path>` | `chdir` | Change directory (no argument returns to root) |
| `ls [path]` | | List entries in a directory |
| `dir` | | List entries in the current directory (Windows-style) |
| `md <name>` | `mkdir` | Create a new directory |
| `cp <src> <dest>` | `copy` | Copy a file into the virtual disk, between directories, or out to the host filesystem |
| `prn <path>` | `type` | Print the contents of a file |
| `exit` | `quit` | Unmount the disk and exit |

**4. Tear down the virtual disk** (when completely done):
```bash
./diskmanager remove
```

## Files

- `diskutils.h` — shared constants, the on-disk `metadata` struct, and public function prototypes
- `diskutils.c` — core filesystem logic: FAT management, free-block allocation, path resolution, and all `do_*` command implementations
- `diskmanager.c` — formats/tears down the shared-memory-backed virtual disk
- `foosh.c` — the interactive shell: command parsing, working-directory tracking, and path normalization
- `makefile` — build rules for both binaries

## Notes

- The disk is addressed entirely through shared memory (`shmget`/`shmat`), so no actual disk image file is written — this keeps the simulation fast and simple while still exercising the low-level mechanics (bitmaps, FAT chains, directory blocks) of a real file system.
- Run `diskmanager create` again after a `remove` to reset the disk to a fresh, empty state.