#include "diskutils.h"
#include <time.h>

//---------- global definitions ---------- 
unsigned char *D;
unsigned int   NBLOCKS;
unsigned int   NFREEBLOCKS;
unsigned int   RBN;

/* ---------- forward declarations for file-private helpers ---------- */
static void         free_file_blocks(unsigned int first_block);
static void         update_dir_entry(unsigned int dir_block, const char *name,
                                     unsigned int new_size,
                                     unsigned int new_firstblock);
static int          add_directory_entry(unsigned int dir_block,
                                        struct metadata *new_entry);
static void         split_path(const char *path, char *parent, char *child);
static void         clean_path(const char *raw, char *clean, int *is_hd);
static int          get_metadata(const char *path, unsigned int current_block,
                                 struct metadata *out_meta);


//  Disk attach / detach
void joindisk(void)
{
    key_t key  = ftok("diskmanager.c", 65);   /* must match diskmanager.c */
    int   shmid = shmget(key, SHM_SIZE, 0666);
    if (shmid == -1) {
        perror("Error: Virtual disk not found. Run diskmanager create first.");
        exit(1);
    }

    D = (unsigned char *)shmat(shmid, NULL, 0);
    if (D == (unsigned char *)(-1)) {
        perror("shmat failed");
        exit(1);
    }

    memcpy(&NBLOCKS,     D + 0, 4);
    memcpy(&NFREEBLOCKS, D + 4, 4);
    memcpy(&RBN,         D + 8, 4);
    srand((unsigned int)time(NULL));
}

void leavedisk(void)
{
    shmdt(D);
}

//  Block allocation (random free-block search)
unsigned int getfreeblock(void)
{
    if (NFREEBLOCKS == 0) return 0;

    while (1) {
        unsigned int rand_block = (unsigned int)(rand() % (int)NBLOCKS);
        int byte_idx = (int)(rand_block / 8);
        int bit_idx  = (int)(rand_block % 8);
        if ((D[BLOCK_SIZE + byte_idx] & (1 << bit_idx)) == 0) {
            D[BLOCK_SIZE + byte_idx] |= (unsigned char)(1 << bit_idx);
            NFREEBLOCKS--;
            memcpy(D + 4, &NFREEBLOCKS, 4);
            return rand_block;
        }
    }
}

void freeblock(unsigned int block_num)
{
    int byte_idx = (int)(block_num / 8);
    int bit_idx  = (int)(block_num % 8);
    D[BLOCK_SIZE + byte_idx] &= (unsigned char)(~(1 << bit_idx));
    memcpy(&NFREEBLOCKS, D + 4, 4);
    NFREEBLOCKS++;
    memcpy(D + 4, &NFREEBLOCKS, 4);
}

// Walk a file's FAT chain and release every block. 
static void free_file_blocks(unsigned int first_block)
{
    unsigned int curr = first_block;
    while (curr != 0) {
        unsigned int next = get_fat_entry(curr);
        freeblock(curr);
        set_fat_entry(curr, 0);
        curr = next;
    }
}


//  FAT helpers
unsigned int get_fat_entry(unsigned int block)
{
    unsigned int next_block;
    memcpy(&next_block,
           D + (9 * BLOCK_SIZE) + (block * 4),
           4);
    return next_block;
}

void set_fat_entry(unsigned int block, unsigned int next_block)
{
    memcpy(D + (9 * BLOCK_SIZE) + (block * 4),
           &next_block,
           4);
}

//  Directory helpers
int find_in_dir(unsigned int dir_block, const char *name,
                struct metadata *out_meta)
{
    struct metadata dir_info;
    memcpy(&dir_info, D + (dir_block * BLOCK_SIZE), sizeof(struct metadata));
    int entries_to_check = (int)dir_info.size;

    unsigned int current_block = dir_block;
    int checked = 0;

    while (current_block != 0 && checked < entries_to_check) {
        int i;
        for (i = 0; i < 32 && checked < entries_to_check; i++) {
            struct metadata current_meta;
            memcpy(&current_meta,
                   D + (current_block * BLOCK_SIZE)
                     + (i * (int)sizeof(struct metadata)),
                   sizeof(struct metadata));
            if (strcmp(current_meta.name, name) == 0) {
                if (out_meta != NULL) *out_meta = current_meta;
                return i;
            }
            checked++;
        }
        current_block = get_fat_entry(current_block);
    }
    return -1;
}

// Update the size and firstblock of a named entry inside a directory.
static void update_dir_entry(unsigned int dir_block, const char *name,
                              unsigned int new_size, unsigned int new_firstblock)
{
    struct metadata dir_info;
    memcpy(&dir_info, D + (dir_block * BLOCK_SIZE), sizeof(struct metadata));
    int entries_to_check = (int)dir_info.size;

    unsigned int current_block = dir_block;
    int checked = 0;

    while (current_block != 0 && checked < entries_to_check) {
        int i;
        for (i = 0; i < 32 && checked < entries_to_check; i++) {
            struct metadata meta;
            memcpy(&meta,
                   D + (current_block * BLOCK_SIZE)
                     + (i * (int)sizeof(struct metadata)),
                   sizeof(struct metadata));
            if (strcmp(meta.name, name) == 0) {
                meta.size       = new_size;
                meta.firstblock = new_firstblock;
                memcpy(D + (current_block * BLOCK_SIZE)
                         + (i * (int)sizeof(struct metadata)),
                       &meta, sizeof(struct metadata));
                return;
            }
            checked++;
        }
        current_block = get_fat_entry(current_block);
    }
}


static int add_directory_entry(unsigned int dir_block,
                                struct metadata *new_entry)
{
    struct metadata dir_info;
    memcpy(&dir_info, D + (dir_block * BLOCK_SIZE), sizeof(struct metadata));
    int total_entries = (int)dir_info.size;

    unsigned int curr_block = dir_block;
    int block_count = total_entries / 32;
    int offset      = total_entries % 32;
    int i;

    for (i = 0; i < block_count; i++) {
        unsigned int next_block = get_fat_entry(curr_block);
        if (next_block == 0) {
            next_block = getfreeblock();
            if (next_block == 0) return -1;
            set_fat_entry(curr_block, next_block);
            memset(D + (next_block * BLOCK_SIZE), 0, BLOCK_SIZE);
        }
        curr_block = next_block;
    }

    memcpy(D + (curr_block * BLOCK_SIZE)
             + (offset * (int)sizeof(struct metadata)),
           new_entry, sizeof(struct metadata));

    dir_info.size++;
    memcpy(D + (dir_block * BLOCK_SIZE), &dir_info, sizeof(struct metadata));
    return 0;
}

// Split `path` into parent directory and final component. 
static void split_path(const char *path, char *parent, char *child)
{
    char  temp[1024];
    char *last;

    strncpy(temp, path, sizeof(temp) - 1);
    temp[sizeof(temp) - 1] = '\0';

    // Strip trailing slash unless it's the root 
    {
        size_t len = strlen(temp);
        if (len > 1 && temp[len - 1] == '/') temp[len - 1] = '\0';
    }

    last = strrchr(temp, '/');
    if (last != NULL) {
        if (last == temp) {
            strcpy(parent, "/");
        } else {
            *last = '\0';
            strcpy(parent, temp);
        }
        strcpy(child, last + 1);
    } else {
        strcpy(parent, ".");
        strcpy(child, temp);
    }
}


static int get_metadata(const char *path, unsigned int current_block,
                         struct metadata *out_meta)
{
    char path_copy[1024];
    char *token;
    unsigned int curr_block;
    struct metadata meta;
    int found;

    if (path == NULL || strlen(path) == 0) return 0;

    strncpy(path_copy, path, sizeof(path_copy) - 1);
    path_copy[sizeof(path_copy) - 1] = '\0';

    // Strip trailing slash unless root 
    {
        int plen = (int)strlen(path_copy);
        if (plen > 1 && path_copy[plen - 1] == '/') path_copy[plen - 1] = '\0';
    }

    curr_block = current_block;
    if (path_copy[0] == '/') curr_block = RBN;

    if (strcmp(path_copy, "/") == 0) {
        memcpy(out_meta, D + (RBN * BLOCK_SIZE), sizeof(struct metadata));
        return 1;
    }

    token = strtok(path_copy, "/");
    found = 0;

    while (token != NULL) {
        if (find_in_dir(curr_block, token, &meta) != -1) {
            curr_block = meta.firstblock;
            found = 1;
        } else {
            return 0;
        }
        token = strtok(NULL, "/");
        if (token != NULL && meta.type != 'd') return 0;
    }

    if (!found) return 0;

    // For directories refresh size from the dir's own "." entry
    if (meta.type == 'd') {
        struct metadata dot_entry;
        memcpy(&dot_entry,
               D + (meta.firstblock * BLOCK_SIZE),
               sizeof(struct metadata));
        meta.size = dot_entry.size;
    }

    *out_meta = meta;
    return 1;
}

// Resolve a path to its first block number (0 = not found).
unsigned int resolve_path(const char *path, unsigned int current_block)
{
    struct metadata meta;
    if (path[0] == '/' && path[1] == '\0') return RBN;
    if (get_metadata(path, current_block, &meta)) return meta.firstblock;
    return 0;
}


//  Shell commands
unsigned int do_cd(const char *path, unsigned int current_block)
{
    struct metadata meta;
    if (!get_metadata(path, current_block, &meta)) return 0;
    if (meta.type != 'd') return 0;
    return meta.firstblock;
}


void do_ls(const char *path, unsigned int current_block)
{
    struct metadata meta;
    unsigned int curr;
    int total_entries, entries_printed;

    if (!get_metadata(path, current_block, &meta)) {
        printf("*** Error: Invalid path for ls\n");
        return;
    }

    /* Single file */
    if (meta.type != 'd') {
        printf("%u %c %u %s\n",
               meta.firstblock, meta.type, meta.size, path);
        return;
    }

    curr           = meta.firstblock;
    total_entries  = (int)meta.size;
    entries_printed = 0;

    printf("Total %d entries\n", total_entries);
    printf("-----------------------------------------------------------------------\n");
    printf("TYPE  NAME                    SIZE    FIRST BLOCK\n");
    printf("-----------------------------------------------------------------------\n");

    while (curr != 0 && entries_printed < total_entries) {
        int i;
        for (i = 0; i < 32 && entries_printed < total_entries; i++) {
            struct metadata entry;
            char display_name[26];
            unsigned int display_size;

            memcpy(&entry,
                   D + (curr * BLOCK_SIZE)
                     + (i * (int)sizeof(struct metadata)),
                   sizeof(struct metadata));

            
            strncpy(display_name, entry.name, sizeof(display_name) - 2);
            display_name[sizeof(display_name) - 2] = '\0';
            if (entry.type == 'd') strcat(display_name, "/");

            display_size = entry.size;
            if (entry.type == 'd') {
                struct metadata dot;
                memcpy(&dot,
                       D + (entry.firstblock * BLOCK_SIZE),
                       sizeof(struct metadata));
                display_size = dot.size;
            }

            printf(" %c  %-23s  %-7u %u\n",
                   entry.type, display_name, display_size, entry.firstblock);
            entries_printed++;
        }
        curr = get_fat_entry(curr);
    }
    printf("-----------------------------------------------------------------------\n");
}


// 4-column layout; "/" appended to all directory entries.
void do_dir(const char *path, unsigned int current_block)
{
    struct metadata meta;
    unsigned int curr;
    int total_entries, entries_printed, col;

    if (!get_metadata(path, current_block, &meta)) {
        printf("*** Error: Invalid path for dir\n");
        return;
    }
    if (meta.type != 'd') {
        printf("%s\n", meta.name);
        return;
    }

    curr           = meta.firstblock;
    total_entries  = (int)meta.size;
    entries_printed = 0;
    col             = 0;

    while (curr != 0 && entries_printed < total_entries) {
        int i;
        for (i = 0; i < 32 && entries_printed < total_entries; i++) {
            struct metadata entry;
            char display_name[26];

            memcpy(&entry,
                   D + (curr * BLOCK_SIZE)
                     + (i * (int)sizeof(struct metadata)),
                   sizeof(struct metadata));

            strncpy(display_name, entry.name, sizeof(display_name) - 2);
            display_name[sizeof(display_name) - 2] = '\0';
            if (entry.type == 'd') strcat(display_name, "/");

            printf(" %-24s", display_name);
            col++;
            if (col % 4 == 0) printf("\n");
            entries_printed++;
        }
        curr = get_fat_entry(curr);
    }
    if (col % 4 != 0) printf("\n");
}

void do_mkdir(const char *path, unsigned int current_block)
{
    char parent_path[1024];
    char new_dir_name[256];
    unsigned int parent_block, new_block;

    split_path(path, parent_path, new_dir_name);

    if (strlen(new_dir_name) == 0) {
        printf("*** Error: Invalid directory name.\n");
        return;
    }

    parent_block = resolve_path(parent_path, current_block);
    if (parent_block == 0) {
        printf("*** Error: Parent directory does not exist.\n");
        return;
    }

    if (find_in_dir(parent_block, new_dir_name, NULL) != -1) {
        printf("*** Error: Directory already exists.\n");
        return;
    }

    new_block = getfreeblock();
    if (new_block == 0) {
        printf("*** Error: Disk full.\n");
        return;
    }

    {
        struct metadata self_meta;
        struct metadata parent_meta;
        struct metadata new_entry_meta;

        memset(D + (new_block * BLOCK_SIZE), 0, BLOCK_SIZE);

        self_meta.type = 'd';
        memset(self_meta.name, 0, sizeof(self_meta.name));
        strncpy(self_meta.name, ".", 22);
        self_meta.size       = 2;
        self_meta.firstblock = new_block;

        parent_meta.type = 'd';
        memset(parent_meta.name, 0, sizeof(parent_meta.name));
        strncpy(parent_meta.name, "..", 22);
        parent_meta.size       = 0;
        parent_meta.firstblock = parent_block;

        memcpy(D + (new_block * BLOCK_SIZE),
               &self_meta, sizeof(struct metadata));
        memcpy(D + (new_block * BLOCK_SIZE) + sizeof(struct metadata),
               &parent_meta, sizeof(struct metadata));

        new_entry_meta.type = 'd';
        memset(new_entry_meta.name, 0, sizeof(new_entry_meta.name));
        strncpy(new_entry_meta.name, new_dir_name, 22);
        new_entry_meta.size       = 2;
        new_entry_meta.firstblock = new_block;

        add_directory_entry(parent_block, &new_entry_meta);
    }
}

// Strip a leading backtick from a path and set *is_hd accordingly.
static void clean_path(const char *raw, char *clean, int *is_hd)
{
    int start = 0;
    int end   = (int)strlen(raw) - 1;
    int len;

    *is_hd = 0;
    if (raw[start] == '`') { *is_hd = 1; start++; }

    len = end - start + 1;
    if (len > 0) {
        strncpy(clean, raw + start, (size_t)len);
        clean[len] = '\0';
    } else {
        clean[0] = '\0';
    }
}

void do_cp(const char *src, const char *dest, unsigned int current_block)
{
    int  src_is_hd, dest_is_hd;
    char src_clean[1024], dest_clean[1024];
    char target_name[256];
    char dest_parent_path[1024];
    unsigned int parent_block = 0;
    struct metadata dest_meta;

    clean_path(src,  src_clean,  &src_is_hd);
    clean_path(dest, dest_clean, &dest_is_hd);

    if (src_is_hd && dest_is_hd) {
        printf("*** Error: HD to HD copy not supported.\n");
        return;
    }

    if (!dest_is_hd) {
        if (get_metadata(dest_clean, current_block, &dest_meta)
                && dest_meta.type == 'd') {
            parent_block = dest_meta.firstblock;
            {
                char src_parent_tmp[1024];
                split_path(src_clean, src_parent_tmp, target_name);
            }
        } else {
            split_path(dest_clean, dest_parent_path, target_name);
            parent_block = resolve_path(dest_parent_path, current_block);
            if (parent_block == 0) {
                printf("*** Error: Destination parent directory does not exist.\n");
                return;
            }
        }
    }

    //HD -> VD
    if (src_is_hd && !dest_is_hd) {
        FILE *in = fopen(src_clean, "rb");
        int index;
        unsigned int file_size, first_block, curr_block, bytes_left;

        if (!in) {
            printf("*** Error: Unable to read input file %s\n", src_clean);
            return;
        }

        fseek(in, 0, SEEK_END);
        file_size = (unsigned int)ftell(in);
        fseek(in, 0, SEEK_SET);

        index = find_in_dir(parent_block, target_name, &dest_meta);
        if (index != -1 && dest_meta.type == 'd') {
            printf("*** Error: Cannot overwrite a directory with a file.\n");
            fclose(in);
            return;
        }
        if (index != -1) free_file_blocks(dest_meta.firstblock);

        first_block = 0;
        curr_block  = 0;
        bytes_left  = file_size;

        if (file_size == 0) {
            first_block = getfreeblock();
            if (first_block == 0) {
                printf("*** Error: Disk full.\n");
                fclose(in);
                return;
            }
        } else {
            while (bytes_left > 0) {
                unsigned int new_b    = getfreeblock();
                unsigned int to_read;
                if (new_b == 0) {
                    printf("*** Error: Disk full.\n");
                    fclose(in);
                    return;
                }
                if (first_block == 0) first_block = new_b;
                else set_fat_entry(curr_block, new_b);
                curr_block = new_b;
                to_read = (bytes_left < BLOCK_SIZE) ? bytes_left : BLOCK_SIZE;
                fread(D + (curr_block * BLOCK_SIZE), 1, to_read, in);
                bytes_left -= to_read;
            }
        }
        fclose(in);

        if (index != -1) {
            update_dir_entry(parent_block, target_name, file_size, first_block);
        } else {
            struct metadata new_entry;
            new_entry.type = 'f';
            memset(new_entry.name, 0, sizeof(new_entry.name));
            strncpy(new_entry.name, target_name, 22);
            new_entry.size       = file_size;
            new_entry.firstblock = first_block;
            add_directory_entry(parent_block, &new_entry);
        }

    //VD -> HD 
    } else if (!src_is_hd && dest_is_hd) {
        struct metadata src_meta;
        FILE *out;
        unsigned int curr, bytes_left;

        if (!get_metadata(src_clean, current_block, &src_meta)
                || src_meta.type == 'd') {
            printf("*** Error: Source file invalid or is a directory.\n");
            return;
        }
        out = fopen(dest_clean, "wb");
        if (!out) {
            printf("*** Error: Cannot write to HD path %s\n", dest_clean);
            return;
        }

        curr       = src_meta.firstblock;
        bytes_left = src_meta.size;
        while (curr != 0 && bytes_left > 0) {
            unsigned int to_write =
                (bytes_left < BLOCK_SIZE) ? bytes_left : BLOCK_SIZE;
            fwrite(D + (curr * BLOCK_SIZE), 1, to_write, out);
            bytes_left -= to_write;
            curr = get_fat_entry(curr);
        }
        fclose(out);

    //VD -> VD
    } else {
        struct metadata src_meta;
        unsigned int file_size, first_block, curr_write, curr_read, bytes_left;
        int index;

        if (!get_metadata(src_clean, current_block, &src_meta)
                || src_meta.type == 'd') {
            printf("*** Error: Source file invalid or is a directory.\n");
            return;
        }

        index = find_in_dir(parent_block, target_name, &dest_meta);
        if (index != -1 && dest_meta.type == 'd') {
            printf("*** Error: Cannot overwrite a directory with a file.\n");
            return;
        }
        if (index != -1) free_file_blocks(dest_meta.firstblock);

        file_size   = src_meta.size;
        first_block = 0;
        curr_write  = 0;
        curr_read   = src_meta.firstblock;
        bytes_left  = file_size;

        if (file_size == 0) {
            first_block = getfreeblock();
            if (first_block == 0) { printf("*** Error: Disk full.\n"); return; }
        } else {
            while (bytes_left > 0) {
                unsigned int new_b = getfreeblock();
                unsigned int chunk;
                if (new_b == 0) { printf("*** Error: Disk full.\n"); return; }
                if (first_block == 0) first_block = new_b;
                else set_fat_entry(curr_write, new_b);
                curr_write = new_b;
                chunk = (bytes_left < BLOCK_SIZE) ? bytes_left : BLOCK_SIZE;
                memcpy(D + (curr_write * BLOCK_SIZE),
                       D + (curr_read  * BLOCK_SIZE), chunk);
                bytes_left -= chunk;
                curr_read = get_fat_entry(curr_read);
            }
        }

        if (index != -1) {
            update_dir_entry(parent_block, target_name, file_size, first_block);
        } else {
            struct metadata new_entry;
            new_entry.type = 'f';
            memset(new_entry.name, 0, sizeof(new_entry.name));
            strncpy(new_entry.name, target_name, 22);
            new_entry.size       = file_size;
            new_entry.firstblock = first_block;
            add_directory_entry(parent_block, &new_entry);
        }
    }
}

void do_prn(const char *path, unsigned int current_block)
{
    struct metadata meta;
    unsigned int curr, bytes_left;

    if (!get_metadata(path, current_block, &meta)) {
        printf("*** Error: Invalid path for prn\n");
        return;
    }
    if (meta.type == 'd') {
        printf("*** Error: Cannot print a directory\n");
        return;
    }

    curr       = meta.firstblock;
    bytes_left = meta.size;
    while (curr != 0 && bytes_left > 0) {
        unsigned int chunk = (bytes_left < BLOCK_SIZE) ? bytes_left : BLOCK_SIZE;
        unsigned int i;
        for (i = 0; i < chunk; i++)
            putchar(D[curr * BLOCK_SIZE + i]);
        bytes_left -= chunk;
        curr = get_fat_entry(curr);
    }
    printf("\n");
}
