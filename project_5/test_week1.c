// Week 1 tests: management functions, create/delete/list, free blocks. 
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fs.h"
#include "disk.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

#define D "t1.disk"

static int has_name(const char *want)
{
    char names[FS_MAX_FILES + 8][FS_MAX_NAME + 1];
    int n = fs_listfiles(names, FS_MAX_FILES + 8), i;
    for (i = 0; i < n; i++)
        if (strcmp(names[i], want) == 0) return 1;
    return 0;
}

int main(void)
{
    char names[FS_MAX_FILES + 8][FS_MAX_NAME + 1];
    char nm[32];
    int i;

    /* ---- nothing mounted: everything except make_fs/mount_fs fails ---- */
    CHECK(fs_create("a") == -1);
    CHECK(fs_delete("a") == -1);
    CHECK(fs_open("a") == -1);
    CHECK(fs_close(0) == -1);
    CHECK(fs_listfiles(names, 10) == -1);
    CHECK(fs_free_blocks() == -1);
    CHECK(umount_fs(D) == -1);

    /* ---- make_fs / mount_fs ---- */
    CHECK(make_fs(D) == 0);
    CHECK(make_fs(NULL) == -1);
    CHECK(mount_fs("does_not_exist.disk") == -1);

    CHECK(make_disk("raw.disk") == 0);            /* zeros only: no magic */
    CHECK(mount_fs("raw.disk") == -1);
    CHECK(fs_free_blocks() == -1);                /* still nothing mounted */

    { FILE *f = fopen("junk.disk", "w"); fputs("hello, not a file system", f); fclose(f); }
    CHECK(mount_fs("junk.disk") == -1);           /* tiny non-fs file */

    CHECK(mount_fs(D) == 0);
    CHECK(mount_fs(D) == -1);                     /* already mounted */
    CHECK(make_fs("other.disk") == -1);           /* make_fs while mounted */
    CHECK(fs_free_blocks() == 4096);
    CHECK(fs_listfiles(names, 10) == 0);          /* empty directory */

    /* ---- create: name validation ---- */
    CHECK(fs_create("") == -1);
    CHECK(fs_create(NULL) == -1);
    CHECK(fs_create("0123456789abcdef") == -1);   /* 16 chars: too long */
    CHECK(fs_create("0123456789abcde") == 0);     /* 15 chars: ok */
    CHECK(fs_create("0123456789abcde") == -1);    /* duplicate */
    CHECK(fs_create("a") == 0);
    CHECK(fs_create("a") == -1);
    CHECK(fs_listfiles(names, 10) == 2);
    CHECK(has_name("a") && has_name("0123456789abcde"));
    CHECK(!has_name("0123456789abcdef"));
    CHECK(fs_free_blocks() == 4096);

    /* ---- listfiles limits ---- */
    CHECK(fs_listfiles(names, 1) == 1);
    CHECK(fs_listfiles(names, 0) == 0);
    CHECK(fs_listfiles(names, -1) == -1);
    CHECK(fs_listfiles(NULL, 5) == -1);

    /* ---- delete ---- */
    CHECK(fs_delete("zzz") == -1);                /* nonexistent */
    CHECK(fs_delete("") == -1);
    CHECK(fs_delete(NULL) == -1);
    CHECK(fs_delete("a") == 0);
    CHECK(!has_name("a"));
    CHECK(fs_delete("a") == -1);                  /* already gone */
    CHECK(fs_create("a") == 0);                   /* name reusable */
    CHECK(fs_delete("a") == 0);
    CHECK(fs_delete("0123456789abcde") == 0);
    CHECK(fs_listfiles(names, 10) == 0);

    /* ---- delete refuses an open file ---- */
    CHECK(fs_create("busy") == 0);
    { int fd = fs_open("busy");
      CHECK(fd >= 0);
      CHECK(fs_delete("busy") == -1);
      CHECK(has_name("busy"));
      CHECK(fs_close(fd) == 0);
      CHECK(fs_close(fd) == -1);                  /* double close */
      CHECK(fs_delete("busy") == 0); }

    /* ---- 64-file limit ---- */
    for (i = 0; i < FS_MAX_FILES; i++) {
        sprintf(nm, "f%02d", i);
        CHECK(fs_create(nm) == 0);
    }
    CHECK(fs_create("one_too_many") == -1);
    CHECK(fs_listfiles(names, FS_MAX_FILES + 8) == FS_MAX_FILES);
    CHECK(fs_delete("f10") == 0);                 /* deleted don't count */
    CHECK(fs_create("one_too_many") == 0);
    CHECK(fs_create("again") == -1);
    for (i = 0; i < FS_MAX_FILES; i++) {          /* leave 3 files behind */
        sprintf(nm, "f%02d", i);
        if (i != 10 && i > 1) fs_delete(nm);
    }
    CHECK(fs_delete("one_too_many") == 0);
    CHECK(fs_listfiles(names, 10) == 2);          /* f00, f01 remain */

    /* ---- umount ---- */
    CHECK(umount_fs("wrong.disk") == -1);
    CHECK(umount_fs(NULL) == -1);
    CHECK(fs_free_blocks() == 4096);              /* still mounted */
    CHECK(umount_fs(D) == 0);
    CHECK(umount_fs(D) == -1);
    CHECK(fs_create("x") == -1);

    /* ---- directory survives unmount/remount (in same process) ---- */
    CHECK(mount_fs(D) == 0);
    CHECK(has_name("f00") && has_name("f01"));
    CHECK(fs_listfiles(names, 10) == 2);
    CHECK(fs_free_blocks() == 4096);
    CHECK(umount_fs(D) == 0);

    remove(D); remove("raw.disk"); remove("junk.disk");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
