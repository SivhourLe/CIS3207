/* Week 3 tests: fs_truncate (and its interaction with read/write/delete). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fs.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

#define D "t3.disk"
#define MAXF 200000

static unsigned char model[MAXF];      /* what file "n" should contain */
static int msize = 0;

static int blocks(int n) { return (n + 4095) / 4096; }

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

/* (re)create file "n" containing size bytes; returns an open fd */
static int make_file(int size)
{
    int fd;
    fs_delete("n");
    CHECK(fs_create("n") == 0);
    fd = fs_open("n");
    CHECK(fd >= 0);
    msize = 0;
    if (size) mwrite(fd, 0, size, 1);
    return fd;
}

/* truncate an old-byte file to newlen: check size, prefix, and freed blocks */
static void case_truncate(int old, int newlen)
{
    int fd = make_file(old);
    int before = fs_free_blocks();

    CHECK(fs_truncate(fd, newlen) == 0);
    CHECK(fs_free_blocks() - before == blocks(old) - blocks(newlen));
    CHECK(fs_get_filesize(fd) == newlen);
    msize = newlen;
    CHECK(matches_model(fd));                 /* surviving prefix intact */
    CHECK(fs_close(fd) == 0);
    CHECK(fs_delete("n") == 0);
    CHECK(fs_free_blocks() == 4096);          /* nothing leaked */
}

int main(void)
{
    unsigned char buf[100];
    int olds[] = {1, 4095, 4096, 4097, 8192, 10000, 100000};
    int fd, fd1, i, j;

    /* ---- nothing mounted ---- */
    CHECK(fs_truncate(0, 0) == -1);

    CHECK(make_fs(D) == 0);
    CHECK(mount_fs(D) == 0);

    /* ---- the slide example: 10,000 -> 4,096 frees two blocks ---- */
    case_truncate(10000, 4096);
    case_truncate(10000, 4097);               /* keep two, free one */
    case_truncate(10000, 0);                  /* free the whole chain */

    /* ---- many old/new size combinations (block-edge cases) ---- */
    for (i = 0; i < 7; i++) {
        int old = olds[i];
        int news[] = {0, 1, 4095, 4096, 4097, old - 1, old / 2};
        for (j = 0; j < 7; j++)
            if (news[j] >= 0 && news[j] < old)
                case_truncate(old, news[j]);
    }

    /* ---- same length is a no-op that succeeds ---- */
    fd = make_file(10000);
    {
        int before = fs_free_blocks();
        CHECK(fs_truncate(fd, 10000) == 0);
        CHECK(fs_free_blocks() == before);
        CHECK(fs_get_filesize(fd) == 10000);
        CHECK(matches_model(fd));
    }

    /* ---- rejected calls leave everything unchanged ---- */
    CHECK(fs_lseek(fd, 7000) == 0);
    {
        int before = fs_free_blocks();
        CHECK(fs_truncate(fd, -1) == -1);
        CHECK(fs_truncate(fd, 10001) == -1);          /* no growing */
        CHECK(fs_get_filesize(fd) == 10000);
        CHECK(fs_free_blocks() == before);
        CHECK(fs_read(fd, buf, 10) == 10);            /* offset untouched */
        CHECK(memcmp(buf, model + 7000, 10) == 0);
        CHECK(matches_model(fd));
    }
    CHECK(fs_close(fd) == 0);

    /* ---- bad descriptors ---- */
    CHECK(fs_truncate(-1, 0) == -1);
    CHECK(fs_truncate(32, 0) == -1);
    CHECK(fs_truncate(fd, 0) == -1);                  /* closed */

    /* ---- every fd on the file is clamped, not just the one used ---- */
    fd = make_file(10000);
    fd1 = fs_open("n");
    CHECK(fs_lseek(fd, 2000) == 0);
    CHECK(fs_lseek(fd1, 9000) == 0);
    CHECK(fs_truncate(fd, 4096) == 0);                /* fd1 is the far one */
    msize = 4096;
    CHECK(fs_get_filesize(fd1) == 4096);              /* both see new size */
    CHECK(fs_read(fd1, buf, 10) == 0);                /* clamped to EOF */
    CHECK(fs_read(fd, buf, 10) == 10);                /* fd stayed at 2000 */
    CHECK(memcmp(buf, model + 2000, 10) == 0);

    CHECK(fs_lseek(fd, 4000) == 0);                   /* now truncate via fd1 */
    CHECK(fs_lseek(fd1, 0) == 0);
    CHECK(fs_truncate(fd1, 1000) == 0);
    msize = 1000;
    CHECK(fs_read(fd, buf, 10) == 0);                 /* fd was clamped to 1000 */
    CHECK(fs_read(fd1, buf, 10) == 10);               /* fd1 stayed at 0 */
    CHECK(memcmp(buf, model, 10) == 0);

    /* ---- append again after truncating (fd offset is clamped to 1000) ---- */
    mwrite(fd, 1000, 500, 5);
    CHECK(fs_get_filesize(fd1) == 1500);
    CHECK(matches_model(fd1));
    CHECK(fs_close(fd1) == 0);
    CHECK(fs_close(fd) == 0);

    /* ---- truncate mid-block, then grow across several blocks ---- */
    fd = make_file(10000);
    CHECK(fs_truncate(fd, 5000) == 0);
    msize = 5000;
    mwrite(fd, 5000, 7000, 3);
    CHECK(matches_model(fd));
    CHECK(fs_free_blocks() == 4096 - blocks(12000));
    CHECK(fs_truncate(fd, 4096) == 0);                /* exact block edge */
    msize = 4096;
    mwrite(fd, 4096, 4096 * 2, 4);                    /* append whole blocks */
    CHECK(matches_model(fd));
    CHECK(fs_free_blocks() == 4096 - 3);
    CHECK(fs_close(fd) == 0);

    /* ---- truncate to 0 clears first_block: the file can be rewritten ---- */
    fd = make_file(10000);
    CHECK(fs_truncate(fd, 0) == 0);
    CHECK(fs_free_blocks() == 4096);
    CHECK(fs_get_filesize(fd) == 0);
    CHECK(fs_read(fd, buf, 10) == 0);
    CHECK(fs_truncate(fd, 0) == 0);                   /* already empty */
    msize = 0;
    mwrite(fd, 0, 6000, 9);
    CHECK(matches_model(fd));
    CHECK(fs_free_blocks() == 4096 - 2);
    CHECK(fs_close(fd) == 0);
    CHECK(fs_delete("n") == 0);

    /* ---- truncation survives unmount / remount ---- */
    fd = make_file(50000);
    CHECK(fs_truncate(fd, 20000) == 0);
    msize = 20000;
    CHECK(fs_close(fd) == 0);
    CHECK(umount_fs(D) == 0);
    CHECK(mount_fs(D) == 0);
    fd = fs_open("n");
    CHECK(fs_get_filesize(fd) == 20000);
    CHECK(matches_model(fd));
    CHECK(fs_free_blocks() == 4096 - 5);
    CHECK(fs_close(fd) == 0);
    CHECK(fs_delete("n") == 0);

    /* ---- fill the disk, reclaim space with truncate, reuse it ---- */
    {
        int total = 4096 * 4096, half = total / 2;
        unsigned char *big = malloc(total + 100);
        unsigned char *back = malloc(total);
        int fdb, fds_, got = 0, n;

        for (i = 0; i < total + 100; i++) big[i] = (i * 7 + 1) & 0xff;
        CHECK(fs_create("big") == 0);
        fdb = fs_open("big");
        CHECK(fs_write(fdb, big, total + 100) == total);   /* short write, not an error */
        CHECK(fs_free_blocks() == 0);

        CHECK(fs_truncate(fdb, half) == 0);
        CHECK(fs_free_blocks() == 2048);
        CHECK(fs_get_filesize(fdb) == half);
        CHECK(fs_lseek(fdb, 0) == 0);
        while ((n = fs_read(fdb, back + got, 65536)) > 0) got += n;
        CHECK(got == half && memcmp(back, big, half) == 0);   /* prefix intact */

        CHECK(fs_create("small") == 0);                    /* freed space is usable */
        fds_ = fs_open("small");
        CHECK(fs_write(fds_, big, 100) == 100);
        CHECK(fs_free_blocks() == 2047);

        CHECK(fs_lseek(fdb, half) == 0);                   /* refill big to full */
        CHECK(fs_write(fdb, big + half, half + 50) == 2047 * 4096);
        CHECK(fs_free_blocks() == 0);

        CHECK(fs_truncate(fdb, 0) == 0);
        CHECK(fs_free_blocks() == 4095);                   /* only "small" remains */
        CHECK(fs_close(fdb) == 0);
        CHECK(fs_close(fds_) == 0);
        CHECK(fs_delete("big") == 0);
        CHECK(fs_delete("small") == 0);
        CHECK(fs_free_blocks() == 4096);
        free(big);
        free(back);
    }

    CHECK(umount_fs(D) == 0);
    remove(D);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
