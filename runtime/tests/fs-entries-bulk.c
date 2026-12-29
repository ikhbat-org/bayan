/* `Fs.entries` on macOS (Q1425): the bulk read (getattrlistbulk) gives what one fstatat per name gives, over a folder made here
 * with each kind of entry and more names than one buffer holds, and over the system folders whose entries the bulk call answers
 * differently for (a mount point, a firmlink, a device); a file system that answers ENOTSUP is read one by one, and any other
 * error is the result, as is a record that does not hold what it says it does. Both readers are private to the runtime, so this driver includes
 * bayan-rt.c and is built alone. Extra arguments are folders to compare as well. Prints "ok" (elsewhere than on macOS there is
 * one reader and nothing to compare), else one line per difference. */
#ifdef __APPLE__
#define getattrlistbulk entries_bulk /* the runtime calls the one below */
#endif
#include "bayan-rt.c"
#include <stdio.h>

#ifdef __APPLE__
#undef getattrlistbulk
int getattrlistbulk(int dirfd, void* attrs, void* buf, size_t size, uint64_t options);
static int refuse; /* the errno every bulk call fails with; 0 for the system's own answer */
/* What is wrong with the first record of an answer: its length, the name's offset or length, or nothing. */
static enum { WHOLE, LENGTH_ZERO, LENGTH_SHORT, LENGTH_LONG, OFFSET_BEFORE, OFFSET_PAST, NAME_LONG, NAME_OPEN, KINDS } wrong;
static void spoil(char* record) {
    uint32_t length;
    byn_attr_set got;
    int32_t offset;
    uint32_t bytes;
    memcpy(&length, record, sizeof length);
    memcpy(&got, record + sizeof length, sizeof got);
    char* at = record + sizeof length + sizeof got + (got.common & BYN_ATTR_ERROR ? sizeof(uint32_t) : 0);
    memcpy(&offset, at, sizeof offset);
    memcpy(&bytes, at + sizeof offset, sizeof bytes);
    if (wrong == NAME_OPEN) at[offset + (int32_t)bytes - 1] = 'x';
    if (wrong == LENGTH_ZERO) length = 0;
    if (wrong == LENGTH_SHORT) length = 48;
    if (wrong == LENGTH_LONG) length = UINT32_MAX;
    if (wrong == OFFSET_BEFORE) offset = -100000;
    if (wrong == OFFSET_PAST) offset = 1 << 20;
    if (wrong == NAME_LONG) bytes = 1 << 20;
    memcpy(record, &length, sizeof length);
    memcpy(at, &offset, sizeof offset);
    memcpy(at + sizeof offset, &bytes, sizeof bytes);
}

int entries_bulk(int dirfd, void* attrs, void* buf, size_t size, uint64_t options) {
    if (refuse == 0) {
        int count = getattrlistbulk(dirfd, attrs, buf, size, options);
        if (count > 0 && wrong != WHOLE) spoil(buf);
        return count;
    }
    errno = refuse;
    return -1;
}

char* mkdtemp(char* template); /* in <stdlib.h>, hidden by _POSIX_C_SOURCE */
static int failed;

static void differ(const char* folder, const char* name, const char* what) {
    printf("%s: %s: %s\n", folder, name, what);
    failed = 1;
}

/* `live`: a folder others write to, where a time or size may move between the two reads. */
static void compare(const char* folder, bool live) {
    DIR* d = opendir(folder);
    if (!d) return;
    byn_fs_listing bulk = {NULL, 0, 0, byn_context, false}, each = {NULL, 0, 0, byn_context, false};
    int e1 = byn_fs_entries_bulk(dirfd(d), &bulk);
    rewinddir(d);
    int e2 = byn_fs_entries_each(d, dirfd(d), &each);
    closedir(d);
    if (e1 != e2) {
        char text[64];
        snprintf(text, sizeof text, "errno %d in bulk, %d one by one", e1, e2);
        differ(folder, "", text);
    } else if (e1 == 0) {
        if (bulk.n > 1) qsort(bulk.items, (size_t)bulk.n, sizeof(byn_fs_entry), byn_fs_entry_order);
        if (each.n > 1) qsort(each.items, (size_t)each.n, sizeof(byn_fs_entry), byn_fs_entry_order);
        if (bulk.n != each.n) differ(folder, "", "a different count");
        for (int64_t i = 0; i < bulk.n && i < each.n; i++) {
            const byn_fs_entry *a = &bulk.items[i], *b = &each.items[i];
            char name[1100];
            snprintf(name, sizeof name, "%.*s", (int)a->name.len, (const char*)a->name.ptr);
            if (byn_str_order(&a->name, &b->name) != 0) {
                differ(folder, name, "another name");
                break;
            }
            if (a->kind != b->kind) differ(folder, name, "another kind");
            if (a->size != b->size && !live) differ(folder, name, "another size");
            if (a->modified != b->modified && !live) differ(folder, name, "another time");
            if (a->hidden != b->hidden) differ(folder, name, "another hidden flag");
        }
    }
    byn_fs_entries_free(bulk.items, bulk.n, byn_context);
    byn_fs_entries_free(each.items, each.n, byn_context);
}

int main(int argc, char** argv) {
    enum { FILES = 900 }; /* more than one 64 KiB buffer of records */
    char dir[] = "/tmp/bayan-entries-bulk-XXXXXX";
    char path[256];
    if (!mkdtemp(dir)) return 2;
    for (int i = 0; i < FILES; i++) {
        snprintf(path, sizeof path, "%s/file-with-a-longer-name-%04d", dir, i);
        FILE* f = fopen(path, "wb");
        if (!f) return 2;
        for (int k = 0; k < i % 7; k++) fputc('x', f);
        fclose(f);
    }
    snprintf(path, sizeof path, "%s/.folder", dir);
    if (mkdir(path, 0700) != 0) return 2;
    snprintf(path, sizeof path, "%s/link", dir);
    if (symlink("nowhere", path) != 0) return 2;
    snprintf(path, sizeof path, "%s/fifo", dir);
    if (mkfifo(path, 0600) != 0) return 2;
    snprintf(path, sizeof path, "%s/\xd8\xa8\xd9\x8a\xd8\xa7\xd9\x86", dir);
    if (mkdir(path, 0700) != 0) return 2;
    compare(dir, false);
    for (int k = 0; k < 2; k++) {
        refuse = k == 0 ? 0 : ENOTSUP;
        byn_fs_entry* items = NULL;
        int64_t n = 0;
        uint32_t err = byn_fs_entries((byn_str){(const uint8_t*)dir, (int64_t)strlen(dir)}, &items, &n, byn_context);
        if (err != 0 || n != FILES + 4) differ(dir, "", k == 0 ? "another count" : "another count without the bulk call");
        byn_fs_entries_free(items, n, byn_context);
    }
    refuse = EIO;
    byn_fs_entry* none = NULL;
    int64_t zero = 0;
    if (byn_fs_entries((byn_str){(const uint8_t*)dir, (int64_t)strlen(dir)}, &none, &zero, byn_context) != BYN_IO_OTHER)
        differ(dir, "", "an error of the bulk call is not the result");
    refuse = 0;
    for (int k = WHOLE + 1; k < KINDS; k++) {
        wrong = k;
        snprintf(path, sizeof path, "a spoiled record (%d) is not an error", k);
        if (byn_fs_entries((byn_str){(const uint8_t*)dir, (int64_t)strlen(dir)}, &none, &zero, byn_context) != BYN_IO_OTHER)
            differ(dir, "", path);
    }
    wrong = WHOLE;
    compare("/", false);
    compare("/dev", true);
    compare("/System/Volumes", false);
    compare("/usr/bin", false);
    for (int i = 1; i < argc; i++) compare(argv[i], false);
    for (int i = 0; i < FILES; i++) {
        snprintf(path, sizeof path, "%s/file-with-a-longer-name-%04d", dir, i);
        unlink(path);
    }
    snprintf(path, sizeof path, "%s/.folder", dir);
    rmdir(path);
    snprintf(path, sizeof path, "%s/link", dir);
    unlink(path);
    snprintf(path, sizeof path, "%s/fifo", dir);
    unlink(path);
    snprintf(path, sizeof path, "%s/\xd8\xa8\xd9\x8a\xd8\xa7\xd9\x86", dir);
    rmdir(path);
    rmdir(dir);
    if (!failed) printf("ok\n");
    return failed;
}
#else
int main(void) {
    printf("ok\n");
    return 0;
}
#endif
