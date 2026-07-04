#include "diskutils.h"

unsigned int CBN;
char         CWD[1024];

static void update_cwd(char *cwd, const char *arg)
{
    char  raw[2048];
    char  tmp[2048];
    char *parts[256];
    int   n = 0;
    char *tok;
    int   i;

    // Build unsimplified absolute path
    if (arg[0] == '/') {
        strncpy(raw, arg, sizeof(raw) - 1);
        raw[sizeof(raw) - 1] = '\0';
    } else {
        if (strcmp(cwd, "/") == 0)
            snprintf(raw, sizeof(raw), "/%s", arg);
        else
            snprintf(raw, sizeof(raw), "%s/%s", cwd, arg);
    }

    // Tokenise and resolve "." / ".." components 
    strncpy(tmp, raw, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';

    tok = strtok(tmp, "/");
    while (tok != NULL) {
        if (strcmp(tok, ".") == 0) {
        } else if (strcmp(tok, "..") == 0) {
            if (n > 0) n--;      
        } else {
            parts[n++] = tok;
        }
        tok = strtok(NULL, "/");
    }

    // Reconstruct the normalised path
    strcpy(cwd, "/");
    for (i = 0; i < n; i++) {
        if (strcmp(cwd, "/") != 0) strcat(cwd, "/");
        strcat(cwd, parts[i]);
    }
}

int main(void)
{
    char input[1024];
    char command[256];
    char arg1[256];
    char arg2[256];

    joindisk();

    CBN = RBN;
    strcpy(CWD, "/");

    printf("+++ Number of blocks = %u\n",                        NBLOCKS);
    printf("+++ Number of free blocks = %u\n",                   NFREEBLOCKS);
    printf("+++ First block of the root directory = %u\n",       RBN);

    while (1) {
        int args_parsed;

        printf("[foosh] VD:%s> ", CWD);
        fflush(stdout);

        if (fgets(input, (int)sizeof(input), stdin) == NULL) break;
        input[strcspn(input, "\n")] = '\0';
        if (strlen(input) == 0) continue;

        command[0] = '\0';
        arg1[0]    = '\0';
        arg2[0]    = '\0';
        args_parsed = sscanf(input, "%255s %255s %255s", command, arg1, arg2);

        if (strcmp(command, "exit") == 0 || strcmp(command, "quit") == 0) {
            break;

        } else if (strcmp(command, "cd") == 0
                || strcmp(command, "chdir") == 0) {
            if (args_parsed < 2) {
                
                CBN = RBN;
                strcpy(CWD, "/");
            } else {
                unsigned int new_block = do_cd(arg1, CBN);
                if (new_block != 0) {
                    CBN = new_block;
                    update_cwd(CWD, arg1);  
                } else {
                    printf("*** Error: unable to change to directory %s\n", arg1);
                }
            }

        } else if (strcmp(command, "md") == 0
                || strcmp(command, "mkdir") == 0) {
            if (args_parsed > 1)
                do_mkdir(arg1, CBN);
            else
                printf("Usage: md <directory_name>\n");

        } else if (strcmp(command, "dir") == 0) {
            do_dir(".", CBN);

        } else if (strcmp(command, "ls") == 0) {
            if (args_parsed > 1)
                do_ls(arg1, CBN);
            else
                do_ls(".", CBN);

        } else if (strcmp(command, "cp") == 0
                || strcmp(command, "copy") == 0) {
            if (args_parsed == 3)
                do_cp(arg1, arg2, CBN);
            else
                printf("Usage: cp <source> <destination>\n");

        } else if (strcmp(command, "prn") == 0
                || strcmp(command, "type") == 0) {
            if (args_parsed > 1)
                do_prn(arg1, CBN);
            else
                printf("Usage: prn <filename>\n");

        } else {
            printf("Unknown command: %s\n", command);
        }
    }

    leavedisk();
    printf("+++ Number of free blocks = %u\n", NFREEBLOCKS);
    return 0;
}
