/* Week 2 tests: open/close, read, write, lseek, filesize. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fs.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

#define D "t2.disk"
#define MAXF 200000

/* model of what file "a" should contain */
static unsigned char model[MAXF];
static int msize = 0;

/* write n pattern bytes at offset off through fd, and update the model */
static void mwrite(int fd, int off, int n, int seed)
{
    static unsigned char data[MAXF];
    int i;
    for (i = 0; i < n; i++) data[i] = (i * 7 + seed + off) & 0xff;
    CHECK(fs_lseek(fd, off) == 0);
    CHECK(fs_write(fd, data, n) == n);
    memcpy(model + off, data, n);
    if (off + n > msize) msize = off + n;
}

/* read the whole file in odd-sized chunks and compare with the model */
static int matches_model(int fd)
{
    static unsigned char buf[MAXF + 10];
    int got = 0, n;
    if (fs_lseek(fd, 0) != 0) return 0;
    while ((n = fs_read(fd, buf + got, 777)) > 0) got += n;
    return n == 0 && got == msize && memcmp(buf, model, msize) == 0;
}

int main(void)
{
    char buf[100];
    int fd, fd2, i, fds[40];

    /* ---- nothing mounted ---- */
    CHECK(fs_get_filesize(0) == -1);
    CHECK(fs_lseek(0, 0) == -1);
    CHECK(fs_read(0, buf, 10) == -1);
    CHECK(fs_write(0, buf, 10) == -1);

    CHECK(make_fs(D) == 0);
    CHECK(mount_fs(D) == 0);
    CHECK(fs_open("a") == -1);                      /* does not exist */
    CHECK(fs_create("a") == 0);
    fd = fs_open("a");
    CHECK(fd == 0);

    /* ---- empty file ---- */
    CHECK(fs_get_filesize(fd) == 0);
    CHECK(fs_read(fd, buf, 10) == 0);
    CHECK(fs_write(fd, buf, 0) == 0);
    CHECK(fs_lseek(fd, 1) == -1);                   /* past end */
    CHECK(fs_lseek(fd, -1) == -1);
    CHECK(fs_lseek(fd, 0) == 0);

    /* ---- write spanning several blocks ---- */
    mwrite(fd, 0, 10000, 1);                        /* 3 blocks */
    CHECK(fs_get_filesize(fd) == 10000);
    CHECK(fs_free_blocks() == 4096 - 3);
    CHECK(matches_model(fd));
    CHECK(fs_read(fd, buf, 10) == 0);               /* at end of file */

    /* ---- read starting mid-block, crossing a boundary ---- */
    CHECK(fs_lseek(fd, 4090) == 0);
    CHECK(fs_read(fd, buf, 20) == 20);
    CHECK(memcmp(buf, model + 4090, 20) == 0);
    CHECK(fs_read(fd, buf, 100) == 100);            /* offset advanced */
    CHECK(memcmp(buf, model + 4110, 100) == 0);
    CHECK(fs_lseek(fd, 9990) == 0);
    CHECK(fs_read(fd, buf, 100) == 10);             /* short read at EOF */

    /* ---- overwrite the middle: size and blocks unchanged ---- */
    mwrite(fd, 5000, 3000, 99);
    CHECK(fs_get_filesize(fd) == 10000);
    CHECK(fs_free_blocks() == 4096 - 3);
    CHECK(matches_model(fd));
    mwrite(fd, 4090, 20, 5);                        /* tiny write across boundary */
    mwrite(fd, 4096, 4096, 6);                      /* exactly one block */
    CHECK(matches_model(fd));

    /* ---- extend: from mid-file, and from exactly the end ---- */
    mwrite(fd, 9990, 100, 3);                       /* overwrites 10, extends 90 */
    CHECK(fs_get_filesize(fd) == 10090);
    mwrite(fd, 10090, 2006, 4);                     /* now exactly 12096 */
    mwrite(fd, 12096, 4096 * 2, 8);                 /* append from block boundary? */
    CHECK(matches_model(fd));
    CHECK(fs_free_blocks() == 4096 - (msize + 4095) / 4096);

    /* append at a size that is an exact multiple of the block size */
    {
        int pad = (4096 - msize % 4096) % 4096;
        if (pad) mwrite(fd, msize, pad, 10);
        CHECK(msize % 4096 == 0);
        mwrite(fd, msize, 500, 11);
        CHECK(matches_model(fd));
        CHECK(fs_free_blocks() == 4096 - (msize + 4095) / 4096);
    }

    /* ---- two descriptors on the same file ---- */
    fd2 = fs_open("a");
    CHECK(fd2 == 1);
    CHECK(fs_lseek(fd, 100) == 0);
    CHECK(fs_read(fd2, buf, 50) == 50);             /* fd2 starts at 0 */
    CHECK(memcmp(buf, model, 50) == 0);
    CHECK(fs_read(fd, buf, 50) == 50);              /* fd is still at 100 */
    CHECK(memcmp(buf, model + 100, 50) == 0);
    {
        int before = fs_get_filesize(fd2);
        mwrite(fd, msize, 3000, 12);                /* extend through fd... */
        CHECK(fs_get_filesize(fd2) == before + 3000);   /* ...visible via fd2 */
        CHECK(matches_model(fd2));
    }
    CHECK(fs_close(fd2) == 0);

    /* ---- bad descriptors ---- */
    CHECK(fs_read(-1, buf, 1) == -1);
    CHECK(fs_read(32, buf, 1) == -1);
    CHECK(fs_read(fd2, buf, 1) == -1);              /* closed */
    CHECK(fs_write(fd2, buf, 1) == -1);
    CHECK(fs_lseek(fd2, 0) == -1);
    CHECK(fs_get_filesize(fd2) == -1);
    CHECK(fs_close(fd2) == -1);

    /* ---- delete refuses an open file; works after close; frees blocks ---- */
    CHECK(fs_delete("a") == -1);
    CHECK(fs_close(fd) == 0);
    CHECK(fs_delete("a") == 0);
    CHECK(fs_free_blocks() == 4096);

    /* ---- 32 descriptor limit ---- */
    CHECK(fs_create("b") == 0);
    for (i = 0; i < 32; i++) { fds[i] = fs_open("b"); CHECK(fds[i] == i); }
    CHECK(fs_open("b") == -1);
    CHECK(fs_close(fds[5]) == 0);
    CHECK(fs_open("b") == 5);                       /* lowest free slot reused */
    for (i = 0; i < 32; i++) fs_close(fds[i]);

    /* ---- file data survives unmount/remount ---- */
    CHECK(fs_create("a") == 0);
    fd = fs_open("a");
    msize = 0;
    mwrite(fd, 0, 50000, 21);
    CHECK(fs_close(fd) == 0);
    CHECK(umount_fs(D) == 0);
    CHECK(mount_fs(D) == 0);
    fd = fs_open("a");
    CHECK(fs_get_filesize(fd) == 50000);
    CHECK(matches_model(fd));
    CHECK(fs_close(fd) == 0);
    CHECK(fs_delete("a") == 0);

    /* ---- fill the disk: a file can reach 16 MB, then writes stop ---- */
    {
        int total = 4096 * 4096;
        char *big = malloc(total + 100);
        memset(big, 'z', total + 100);
        CHECK(fs_create("big") == 0);
        fd = fs_open("big");
        CHECK(fs_write(fd, big, total + 100) == total);   /* partial write */
        CHECK(fs_free_blocks() == 0);
        CHECK(fs_get_filesize(fd) == total);
        CHECK(fs_write(fd, big, 10) == 0);                /* no space at all */
        CHECK(fs_create("small") == 0);                   /* directory still works */
        fd2 = fs_open("small");
        CHECK(fs_write(fd2, big, 1) == 0);
        CHECK(fs_lseek(fd, total - 5) == 0);              /* overwrite still works */
        CHECK(fs_write(fd, "12345", 5) == 5);
        CHECK(fs_close(fd) == 0);
        CHECK(fs_close(fd2) == 0);
        CHECK(fs_delete("big") == 0);
        CHECK(fs_free_blocks() == 4096);                  /* space reclaimed */
        free(big);
    }

    CHECK(umount_fs(D) == 0);
    remove(D);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
