#include "diskutils.h"

int main(int argc, char *argv[])
{
    if (argc != 2) {
        printf("Usage: %s <create|remove>\n", argv[0]);
        return 1;
    }

    key_t key = ftok("diskmanager.c", 65);
    if (key == -1) {
        perror("ftok failed");
        return 1;
    }

    if (strcmp(argv[1], "create") == 0) {

        int shmid = shmget(key, SHM_SIZE, 0666 | IPC_CREAT);
        if (shmid == -1) {
            perror("shmget failed");
            return 1;
        }

        unsigned char *disk = (unsigned char *)shmat(shmid, NULL, 0);
        if (disk == (unsigned char *)(-1)) {
            perror("shmat failed");
            return 1;
        }

        unsigned int total_blocks = TOTAL_BLOCKS;
        unsigned int free_blocks  = TOTAL_BLOCKS - RESERVED_BLOCKS;
        unsigned int root_block   = 265;

        /* Block 0 : superblock */
        memcpy(disk + 0, &total_blocks, 4);
        memcpy(disk + 4, &free_blocks,  4);
        memcpy(disk + 8, &root_block,   4);

        // Blocks 1-8  : bitmap (8 blocks × 1024 bytes = 8192 bits)
        memset(disk + BLOCK_SIZE, 0, 8 * BLOCK_SIZE);
        {
            int i;
            for (i = 0; i < RESERVED_BLOCKS; i++) {
                int byte_idx = i / 8;
                int bit_idx  = i % 8;
                disk[BLOCK_SIZE + byte_idx] |= (unsigned char)(1 << bit_idx);
            }
        }

        memset(disk + (9 * BLOCK_SIZE), 0, 256 * BLOCK_SIZE);

        memset(disk + (265 * BLOCK_SIZE), 0, BLOCK_SIZE);

        {
            struct metadata root_self   = { 'd', ".",  2, 265 };
            struct metadata root_parent = { 'd', "..", 0, 265 };

            memcpy(disk + (265 * BLOCK_SIZE),
                   &root_self,   sizeof(struct metadata));
            memcpy(disk + (265 * BLOCK_SIZE) + sizeof(struct metadata),
                   &root_parent, sizeof(struct metadata));
        }

        printf("Virtual disk created and formatted successfully.\n");
        shmdt(disk);

    } else if (strcmp(argv[1], "remove") == 0) {

        int shmid = shmget(key, SHM_SIZE, 0666);
        if (shmid == -1) {
            perror("shmget failed (disk might not exist)");
            return 1;
        }
        if (shmctl(shmid, IPC_RMID, NULL) == -1) {
            perror("shmctl failed");
            return 1;
        }
        printf("Virtual disk removed successfully.\n");

    } else {
        printf("Invalid argument. Use 'create' or 'remove'.\n");
    }

    return 0;
}
