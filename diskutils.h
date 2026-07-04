#ifndef DISKUTILS_H
#define DISKUTILS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/types.h>

#define SHM_SIZE      (64 * 1024 * 1024)   // 64 MB 
#define BLOCK_SIZE    1024
#define TOTAL_BLOCKS  65536
#define RESERVED_BLOCKS 266                 

// shared global variables
extern unsigned char *D;
extern unsigned int   NBLOCKS;
extern unsigned int   NFREEBLOCKS;
extern unsigned int   RBN;

// on-disk directory entry
struct metadata {
    char         type;
    char         name[23];
    unsigned int size;
    unsigned int firstblock;
};

// public function prototypes
void         joindisk(void);
void         leavedisk(void);
unsigned int getfreeblock(void);
void         freeblock(unsigned int block_num);

unsigned int get_fat_entry(unsigned int block);
void         set_fat_entry(unsigned int block, unsigned int next_block);
int          find_in_dir(unsigned int dir_block, const char *name,
                         struct metadata *out_meta);
unsigned int resolve_path(const char *path, unsigned int current_block);

unsigned int do_cd   (const char *path, unsigned int current_block);
void         do_ls   (const char *path, unsigned int current_block);
void         do_dir  (const char *path, unsigned int current_block);
void         do_mkdir(const char *path, unsigned int current_block);
void         do_cp   (const char *src,  const char *dest,
                      unsigned int current_block);
void         do_prn  (const char *path, unsigned int current_block);

#endif
