#include <stdio.h>
#include <string.h>
#include "disk.h"
#include "fs.h"
 
#define MAGIC       0x46415331
#define DIR_BLOCK   1
#define FAT_BLOCK   2
#define FAT_BLOCKS  4
#define DATA_START  4096
#define DATA_BLOCKS 4096

#define FAT_FREE    (-1)   
#define FAT_EOF     (-2)   

typedef struct {           
    int magic;
    int dir_block, fat_block, data_start;
} super_t; // super block 0

typedef struct {          
    char name[FS_MAX_NAME + 1];
    int  size;
    int  first_block;     // FAT indexing
    int  in_use;
} entry_t; // 28b directory entry

typedef struct {           
    int   in_use;
    int   file;            
    off_t offset;         
} fd_t;

static int     mounted = 0;
static char    mounted_name[256];
static entry_t dir[FS_MAX_FILES];
static int     fat[DATA_BLOCKS];
static fd_t    fds[FS_MAX_FD];

// -------------------------------------------
// helper funcs

static int valid_name(const char *name)
{
    return name != NULL && name[0] != '\0' && strlen(name) <= FS_MAX_NAME;
}

// return desired file index, or -1 if not found
static int find_file(const char *name)
{
    for (int i = 0; i < FS_MAX_FILES; i++)
        if (dir[i].in_use && strcmp(dir[i].name, name) == 0)
            return i;
    return -1;
}

// is fildes an open descriptor?
static int valid_fd(int fildes)
{
    return mounted && fildes >= 0 && fildes < FS_MAX_FD && fds[fildes].in_use;
}

// first free data block (FAT index), or -1 if the disk is full
static int alloc_block(void)
{
    for (int i = 0; i < DATA_BLOCKS; i++)
        if (fat[i] == FAT_FREE)
            return i;
    return -1;
}

// free every block in a chain, starting at b (FAT_EOF = empty chain)
static void free_chain(int b)
{
    while (b != FAT_EOF) {
        int next = fat[b];        // save the link before clearing it
        fat[b] = FAT_FREE;
        b = next;
    }
}

// copy dir[] and fat[] to/from disk, one full block at a time 
static int save_meta(void)
{
    char buf[BLOCK_SIZE] = {0};

    memcpy(buf, dir, sizeof(dir));
    if (block_write(DIR_BLOCK, buf) < 0)
        return -1;
    for (int i = 0; i < FAT_BLOCKS; i++) {
        memcpy(buf, (char *)fat + i * BLOCK_SIZE, BLOCK_SIZE);
        if (block_write(FAT_BLOCK + i, buf) < 0)
            return -1;
    }
    return 0;
}

// metadata to memory
static int load_meta(void)
{
    char buf[BLOCK_SIZE];

    if (block_read(DIR_BLOCK, buf) < 0)
        return -1;
    memcpy(dir, buf, sizeof(dir));
    for (int i = 0; i < FAT_BLOCKS; i++) {
        if (block_read(FAT_BLOCK + i, buf) < 0)
            return -1;
        memcpy((char *)fat + i * BLOCK_SIZE, buf, BLOCK_SIZE);
    }
    return 0;
}

// -------------------------------------------
// manage the virtual disk and its file system
int make_fs(char *disk_name)
{
    char    buf[BLOCK_SIZE] = {0};
    super_t sb = { MAGIC, DIR_BLOCK, FAT_BLOCK, DATA_START };

    if (disk_name == NULL || mounted)
        return -1;
    if (make_disk(disk_name) < 0 || open_disk(disk_name) < 0)
        return -1;

    memset(dir, 0, sizeof(dir));
    for (int i = 0; i < DATA_BLOCKS; i++)
        fat[i] = FAT_FREE;

    memcpy(buf, &sb, sizeof(sb));
    if (block_write(0, buf) < 0 || save_meta() < 0) {
        close_disk();
        return -1;
    }
    return close_disk();
}

int mount_fs(char *disk_name)
{
    char    buf[BLOCK_SIZE] = {0};
    super_t sb;

    if (disk_name == NULL || mounted || strlen(disk_name) >= sizeof(mounted_name))
        return -1;
    if (open_disk(disk_name) < 0)
        return -1;

    if (block_read(0, buf) < 0) {
        close_disk();
        return -1;
    }
    memcpy(&sb, buf, sizeof(sb));
    if (sb.magic != MAGIC || load_meta() < 0) {   // not our file system
        close_disk();
        return -1;
    }

    memset(fds, 0, sizeof(fds));
    strcpy(mounted_name, disk_name);
    mounted = 1;
    return 0;
}

int umount_fs(char *disk_name)
{
    if (!mounted || disk_name == NULL || strcmp(disk_name, mounted_name) != 0)
        return -1;
    if (save_meta() < 0)
        return -1;

    memset(fds, 0, sizeof(fds));      
    mounted = 0;
    return close_disk();
}

int fs_create(char *name)
{
    if (!mounted || !valid_name(name) || find_file(name) >= 0)
        return -1;

    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (!dir[i].in_use) {
            strcpy(dir[i].name, name);
            dir[i].size = 0;
            dir[i].first_block = FAT_EOF;
            dir[i].in_use = 1;
            return 0;
        }
    }
    return -1;                        
}

int fs_delete(char *name)
{

    int f;

    if (!mounted || !valid_name(name) || (f = find_file(name)) < 0)
        return -1;
    for (int i = 0; i < FS_MAX_FD; i++)  
        if (fds[i].in_use && fds[i].file == f)
            return -1;

    free_chain(dir[f].first_block);
    memset(&dir[f], 0, sizeof(dir[f]));
    return 0;
}

int fs_open(char *name)
{
    int f;

    if (!mounted || !valid_name(name) || (f = find_file(name)) < 0)
        return -1;
    for (int i = 0; i < FS_MAX_FD; i++) {
        if (!fds[i].in_use) {
            fds[i].in_use = 1;
            fds[i].file = f;
            fds[i].offset = 0;
            return i;
        }
    }
    return -1;                       
}

int fs_close(int fildes)
{
    if (!mounted || fildes < 0 || fildes >= FS_MAX_FD || !fds[fildes].in_use)
        return -1;
    fds[fildes].in_use = 0;
    return 0;
}


int fs_listfiles(char names[][FS_MAX_NAME + 1], int max_names)
{
    int n = 0;

    if (!mounted || names == NULL || max_names < 0)
        return -1;
    for (int i = 0; i < FS_MAX_FILES && n < max_names; i++)
        if (dir[i].in_use)
            strcpy(names[n++], dir[i].name);
    return n;
}

int fs_free_blocks(void)
{
    int n = 0;

    if (!mounted)
        return -1;
    for (int i = 0; i < DATA_BLOCKS; i++)
        if (fat[i] == FAT_FREE)
            n++;
    return n;
}
    
// -------------------------------------------
// reading and writing (week 2)

int fs_get_filesize(int fildes)
{
    if (!valid_fd(fildes))
        return -1;
    return dir[fds[fildes].file].size;
}

int fs_lseek(int fildes, off_t offset) // makes the offset between 0 and the file size, inclusive.
{
    if (!valid_fd(fildes) || offset < 0 || offset > dir[fds[fildes].file].size)
        return -1;
    fds[fildes].offset = offset;
    return 0;
}

int fs_read(int fildes, void *buf, size_t nbyte)
{
    char   tmp[BLOCK_SIZE];
    size_t done = 0;
    int    f, b;
    off_t  pos;

    if (!valid_fd(fildes))
        return -1;
    f = fds[fildes].file;
    pos = fds[fildes].offset;

    if (nbyte > (size_t)(dir[f].size - pos))   //trim to stop at end of file
        nbyte = dir[f].size - pos;
    if (nbyte == 0)
        return 0;

    b = dir[f].first_block;                    // walk to the block holding pos
    for (int i = 0; i < pos / BLOCK_SIZE; i++)
        b = fat[b];

    while (done < nbyte) {
        int    in = pos % BLOCK_SIZE;       // where in this block we start
        size_t chunk = BLOCK_SIZE - in;
        if (chunk > nbyte - done)
            chunk = nbyte - done;

        if (block_read(DATA_START + b, tmp) < 0)
            break;
        memcpy((char *)buf + done, tmp + in, chunk);
        done += chunk;
        pos += chunk;
        b = fat[b];
    }
    fds[fildes].offset = pos;
    return done;
}

int fs_write(int fildes, void *buf, size_t nbyte)
{
    char   tmp[BLOCK_SIZE];
    size_t done = 0;
    int    f, b, prev = -1;
    off_t  pos;

    if (!valid_fd(fildes))
        return -1;
    f = fds[fildes].file;
    pos = fds[fildes].offset;

    // walk to the block holding pos; if pos is at the very end of a full
    // last block (or the file is empty) we run off the chain: b == FAT_EOF
    // and go to next block
    b = dir[f].first_block;
    for (int i = 0; i < pos / BLOCK_SIZE && b != FAT_EOF; i++) {
        prev = b;       // remember the last block we were on
        b = fat[b];     // step to the next block in the chain
    }

    while (done < nbyte) {
        int    in, nb;
        size_t chunk;

        if (b == FAT_EOF) {                    // need a new block at the end
            if ((nb = alloc_block()) < 0)
                break;                         // disk full: stop here
            fat[nb] = FAT_EOF;
            if (prev < 0)
                dir[f].first_block = nb;        // file was empty: no previous block
            else
                fat[prev] = nb;                 // link old last block -> new block
            b = nb;
        }

        in = pos % BLOCK_SIZE;
        chunk = BLOCK_SIZE - in;
        if (chunk > nbyte - done)
            chunk = nbyte - done;

        // read-modify-write: keep the rest of the block as it was
        if (block_read(DATA_START + b, tmp) < 0)
            break;
        memcpy(tmp + in, (char *)buf + done, chunk);
        if (block_write(DATA_START + b, tmp) < 0)
            break;

        done += chunk;
        pos += chunk;
        if (pos > dir[f].size)
            dir[f].size = pos;                 // file grew
        prev = b;
        b = fat[b];
    }
    fds[fildes].offset = pos;
    return done;
}

// -------------------------------------------
// truncation (week 3)

int fs_truncate(int fildes, off_t length)
{
    int f, keep, tail;

    if (!valid_fd(fildes))
        return -1;
    f = fds[fildes].file;

    // validate first: reject bad input before touching the directory or FAT
    if (length < 0 || length > dir[f].size)
        return -1;
    if (length == dir[f].size)
        return 0;

    // blocks to keep = ceil(length / BLOCK_SIZE): a partial block is kept
    keep = length / BLOCK_SIZE + (length % BLOCK_SIZE != 0);

    if (keep == 0) {                           // truncate to 0: free it all
        tail = dir[f].first_block;
        dir[f].first_block = FAT_EOF;
    } else {
        int last = dir[f].first_block;         // walk to the last kept block
        for (int i = 0; i < keep - 1; i++)
            last = fat[last];
        tail = fat[last];                      // save the tail BEFORE marking EOF
        fat[last] = FAT_EOF;
    }

    free_chain(tail);                          // give the cut-off blocks back
    dir[f].size = length;

    // every open descriptor on this file (not just fildes) must stay in range
    for (int i = 0; i < FS_MAX_FD; i++)
        if (fds[i].in_use && fds[i].file == f && fds[i].offset > length)
            fds[i].offset = length;

    return 0;
}
