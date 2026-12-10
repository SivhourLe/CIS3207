// Persistent test 1: build a file system, create 10 files, delete 2, then exit.  A separate process will mount the disk and verify the directory.
#include <stdio.h>
#include "fs.h"

#define N0 10000      /* file00: 3 blocks   */
#define N1 100000     /* file01: 25 blocks  */

int main(int argc, char **argv)
{
    char *disk = argc > 1 ? argv[1] : "persist.disk";
    static unsigned char data[N1];
    char nm[32];
    int i, fd, off;

    if (make_fs(disk) != 0 || mount_fs(disk) != 0) { puts("setup failed"); return 1; }
    for (i = 0; i < 10; i++) {
        sprintf(nm, "file%02d", i);
        if (fs_create(nm) != 0) { puts("create failed"); return 1; }
    }
    if (fs_delete("file03") != 0 || fs_delete("file07") != 0) { puts("delete failed"); return 1; }

    /* file00: one write; file01: odd-sized writes that cross block boundaries */
    for (i = 0; i < N0; i++) data[i] = (i * 7 + 1) & 0xff;
    fd = fs_open("file00");
    if (fd < 0 || fs_write(fd, data, N0) != N0) { puts("write 0 failed"); return 1; }
    fs_close(fd);

    for (i = 0; i < N1; i++) data[i] = (i * 13 + 2) & 0xff;
    fd = fs_open("file01");
    for (off = 0; off < N1; off += 777) {
        int n = N1 - off < 777 ? N1 - off : 777;
        if (fd < 0 || fs_write(fd, data + off, n) != n) { puts("write 1 failed"); return 1; }
    }
    fs_close(fd);

    if (umount_fs(disk) != 0) { puts("umount failed"); return 1; }
    puts("persist_write: ok");
    return 0;
}
