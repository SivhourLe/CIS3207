// Persistent test 2: verify the contents of a persistent file directory
#include <stdio.h>
#include <string.h>
#include "fs.h"

#define N0 10000
#define N1 100000

int main(int argc, char **argv)
{
    char *disk = argc > 1 ? argv[1] : "persist.disk";
    char names[FS_MAX_FILES][FS_MAX_NAME + 1];
    static unsigned char data[N1 + 10];
    char nm[32];
    int i, n, fd, got, bad = 0;

    if (mount_fs(disk) != 0) { puts("mount failed"); return 1; }

    n = fs_listfiles(names, FS_MAX_FILES);
    if (n != 8) { printf("expected 8 files, got %d\n", n); bad = 1; }
    for (i = 0; i < 10; i++) {
        int j, found = 0;
        sprintf(nm, "file%02d", i);
        for (j = 0; j < n; j++) if (strcmp(names[j], nm) == 0) found = 1;
        if (found != (i != 3 && i != 7)) { printf("wrong state for %s\n", nm); bad = 1; }
    }
    if (fs_free_blocks() != 4096 - 3 - 25) { printf("free blocks %d\n", fs_free_blocks()); bad = 1; }

    fd = fs_open("file00");
    got = fs_read(fd, data, N0 + 10);
    if (fs_get_filesize(fd) != N0 || got != N0) { puts("file00 size wrong"); bad = 1; }
    for (i = 0; i < N0; i++)
        if (data[i] != ((i * 7 + 1) & 0xff)) { printf("file00 byte %d wrong\n", i); bad = 1; break; }
    fs_close(fd);

    fd = fs_open("file01");
    got = fs_read(fd, data, N1 + 10);
    if (fs_get_filesize(fd) != N1 || got != N1) { puts("file01 size wrong"); bad = 1; }
    for (i = 0; i < N1; i++)
        if (data[i] != ((i * 13 + 2) & 0xff)) { printf("file01 byte %d wrong\n", i); bad = 1; break; }
    fs_close(fd);

    if (fs_create("file03") != 0) { puts("cannot reuse deleted name"); bad = 1; }
    if (umount_fs(disk) != 0) { puts("umount failed"); return 1; }
    puts(bad ? "persist_check: FAILED" : "persist_check: ok");
    return bad;
}