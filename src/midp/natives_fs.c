/*
 * natives_fs.c - sandboxed JSR-75 FileConnection native backend.
 *
 * Every file:// URL is normalized into <pal_data_dir()>/fs/<sanitized_rel>,
 * strictly rejecting ".." path traversal and absolute escapes.
 */
#include "midp.h"
#include "../vm/vm.h"
#include "../pal/pal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <sys/stat.h>
#include <windows.h>
#define MKDIR(p)       _mkdir(p)
#define STAT_T         struct _stat
#define STAT_FN        _stat
#define IS_DIR_MODE(m) (((m) & _S_IFDIR) != 0)
#else
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#define MKDIR(p)       mkdir((p), 0755)
#define STAT_T         struct stat
#define STAT_FN        stat
#define IS_DIR_MODE(m) S_ISDIR(m)
#endif

static void mkdirs_p(const char *path)
{
    char buf[512];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char ch = *p;
            *p = '\0';
            MKDIR(buf);
            *p = ch;
        }
    }
    MKDIR(buf);
}

/* Sanitize a JSR-75 relative path into <data_dir>/fs/<clean>.
 * Returns false on path traversal ("..") or invalid characters. */
static bool resolve_sandbox_path(Object *jrel, char *out, size_t out_sz)
{
    char rel[320];
    if (!jrel)
        rel[0] = '\0';
    else
        str_to_utf8(jrel, rel, sizeof rel);

    const char *root = pal_data_dir();
    if (!root || !root[0]) root = ".";

    char fs_root[384];
    snprintf(fs_root, sizeof fs_root, "%s/fs", root);
    mkdirs_p(fs_root);

    /* Strip leading slashes and known virtual root names (SDCard/, e:/, c:/). */
    const char *p = rel;
    while (*p == '/' || *p == '\\') p++;
    if (strncasecmp(p, "SDCard", 6) == 0 && (p[6] == '/' || p[6] == '\0'))
        p += (p[6] == '/') ? 7 : 6;
    else if (isalpha((unsigned char)p[0]) && p[1] == ':' && (p[2] == '/' || p[2] == '\0'))
        p += (p[2] == '/') ? 3 : 2;
    while (*p == '/' || *p == '\\') p++;

    /* Reject ".." segments and backslashes. */
    char clean[320];
    size_t o = 0;
    const char *seg = p;
    while (*p) {
        if (*p == '\\' || *p == ':')
            return false;
        if (*p == '/') {
            size_t slen = (size_t)(p - seg);
            if (slen == 2 && seg[0] == '.' && seg[1] == '.')
                return false;
            if (slen > 0 && !(slen == 1 && seg[0] == '.')) {
                if (o > 0 && o + 1 < sizeof clean) clean[o++] = '/';
                if (o + slen >= sizeof clean) return false;
                memcpy(clean + o, seg, slen);
                o += slen;
            }
            p++;
            seg = p;
            continue;
        }
        p++;
    }
    size_t slen = (size_t)(p - seg);
    if (slen == 2 && seg[0] == '.' && seg[1] == '.')
        return false;
    if (slen > 0 && !(slen == 1 && seg[0] == '.')) {
        if (o > 0 && o + 1 < sizeof clean) clean[o++] = '/';
        if (o + slen >= sizeof clean) return false;
        memcpy(clean + o, seg, slen);
        o += slen;
    }
    clean[o] = '\0';

    if (clean[0])
        snprintf(out, out_sz, "%s/%s", fs_root, clean);
    else
        snprintf(out, out_sz, "%s", fs_root);
    return true;
}

static int F_exists(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    STAT_T st;
    ret[0].i = (resolve_sandbox_path(args[0].ref, path, sizeof path) &&
                STAT_FN(path, &st) == 0) ? 1 : 0;
    return NATIVE_OK;
}

static int F_isDir(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    STAT_T st;
    ret[0].i = (resolve_sandbox_path(args[0].ref, path, sizeof path) &&
                STAT_FN(path, &st) == 0 && IS_DIR_MODE(st.st_mode)) ? 1 : 0;
    return NATIVE_OK;
}

static int F_fileSize(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    STAT_T st;
    jlong sz = -1;
    if (resolve_sandbox_path(args[0].ref, path, sizeof path) &&
        STAT_FN(path, &st) == 0 && !IS_DIR_MODE(st.st_mode))
        sz = (jlong)st.st_size;
    slot_set_long(ret, sz);
    return NATIVE_OK;
}

static int F_lastMod(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    STAT_T st;
    jlong ms = 0;
    if (resolve_sandbox_path(args[0].ref, path, sizeof path) &&
        STAT_FN(path, &st) == 0)
        ms = (jlong)st.st_mtime * 1000LL;
    slot_set_long(ret, ms);
    return NATIVE_OK;
}

static int F_create(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    if (!resolve_sandbox_path(args[0].ref, path, sizeof path)) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    char *slash = strrchr(path, '/');
    if (slash) {
        *slash = '\0';
        mkdirs_p(path);
        *slash = '/';
    }
    FILE *f = fopen(path, "ab");
    if (f) {
        fclose(f);
        ret[0].i = 1;
    } else {
        ret[0].i = 0;
    }
    return NATIVE_OK;
}

static int F_mkdir(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    if (!resolve_sandbox_path(args[0].ref, path, sizeof path)) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    mkdirs_p(path);
    STAT_T st;
    ret[0].i = (STAT_FN(path, &st) == 0 && IS_DIR_MODE(st.st_mode)) ? 1 : 0;
    return NATIVE_OK;
}

static int F_delete(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    if (!resolve_sandbox_path(args[0].ref, path, sizeof path)) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    STAT_T st;
    if (STAT_FN(path, &st) != 0) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
#ifdef _WIN32
    int ok = IS_DIR_MODE(st.st_mode) ? (_rmdir(path) == 0) : (remove(path) == 0);
#else
    int ok = IS_DIR_MODE(st.st_mode) ? (rmdir(path) == 0) : (unlink(path) == 0);
#endif
    ret[0].i = ok ? 1 : 0;
    return NATIVE_OK;
}

static int F_rename(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char a[512], b[512];
    if (!resolve_sandbox_path(args[0].ref, a, sizeof a) ||
        !resolve_sandbox_path(args[1].ref, b, sizeof b)) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    ret[0].i = (rename(a, b) == 0) ? 1 : 0;
    return NATIVE_OK;
}

static int F_readAll(Thread *t, Slot *args, Slot *ret)
{
    char path[512];
    if (!resolve_sandbox_path(args[0].ref, path, sizeof path)) {
        ret[0].ref = NULL;
        return NATIVE_OK;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        ret[0].ref = NULL;
        return NATIVE_OK;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0 || sz > (8L << 20)) {
        fclose(f);
        ret[0].ref = NULL;
        return NATIVE_OK;
    }
    Array *arr = vm_new_prim_array(t, 'B', (jint)sz);
    if (!arr) {
        fclose(f);
        return NATIVE_OK;
    }
    if (sz > 0)
        (void)fread(ARRAY_DATA(arr, uint8_t), 1, (size_t)sz, f);
    fclose(f);
    ret[0].ref = (Object *)arr;
    return NATIVE_OK;
}

static int F_writeAt(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    char path[512];
    if (!resolve_sandbox_path(args[0].ref, path, sizeof path) || !args[1].ref) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    Object *arr = args[1].ref;
    int32_t off = args[2].i;
    int32_t len = args[3].i;
    jlong   file_off = slot_get_long(&args[4]);
    if (off < 0 || len < 0 || off + len > ARRAY_LEN(arr) || file_off < 0) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    char *slash = strrchr(path, '/');
    if (slash) {
        *slash = '\0';
        mkdirs_p(path);
        *slash = '/';
    }
    FILE *f = fopen(path, file_off == 0 ? "wb" : "r+b");
    if (!f && file_off > 0)
        f = fopen(path, "wb");
    if (!f) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    if (file_off > 0)
        fseek(f, (long)file_off, SEEK_SET);
    size_t wrote = len > 0 ? fwrite(ARRAY_DATA(arr, uint8_t) + off, 1, (size_t)len, f) : 0;
    fclose(f);
    ret[0].i = ((int32_t)wrote == len) ? 1 : 0;
    return NATIVE_OK;
}

static int F_list(Thread *t, Slot *args, Slot *ret)
{
    char path[512];
    if (!resolve_sandbox_path(args[0].ref, path, sizeof path)) {
        ret[0].ref = str_new_utf8(t, "");
        return NATIVE_OK;
    }
    size_t cap = 1024, used = 0;
    char  *buf = malloc(cap);
    if (!buf) {
        ret[0].ref = NULL;
        return NATIVE_OK;
    }
    buf[0] = '\0';

#ifdef _WIN32
    char pat[540];
    snprintf(pat, sizeof pat, "%s\\*", path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const char *n = fd.cFileName;
            if (strcmp(n, ".") == 0 || strcmp(n, "..") == 0) continue;
            bool is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            size_t nl = strlen(n) + (is_dir ? 2u : 1u);
            if (used + nl + 1 > cap) {
                cap *= 2;
                char *nb = realloc(buf, cap);
                if (!nb) break;
                buf = nb;
            }
            memcpy(buf + used, n, strlen(n));
            used += strlen(n);
            if (is_dir) buf[used++] = '/';
            buf[used++] = '\n';
            buf[used] = '\0';
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *dp = opendir(path);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            const char *n = de->d_name;
            if (strcmp(n, ".") == 0 || strcmp(n, "..") == 0) continue;
            char full[640];
            snprintf(full, sizeof full, "%s/%s", path, n);
            STAT_T st;
            bool is_dir = (STAT_FN(full, &st) == 0 && IS_DIR_MODE(st.st_mode));
            size_t nl = strlen(n) + (is_dir ? 2u : 1u);
            if (used + nl + 1 > cap) {
                cap *= 2;
                char *nb = realloc(buf, cap);
                if (!nb) break;
                buf = nb;
            }
            memcpy(buf + used, n, strlen(n));
            used += strlen(n);
            if (is_dir) buf[used++] = '/';
            buf[used++] = '\n';
            buf[used] = '\0';
        }
        closedir(dp);
    }
#endif

    ret[0].ref = str_new_utf8_len(t, buf, used);
    free(buf);
    return NATIVE_OK;
}

static const NativeEntry fs_natives[] = {
    {"javax/microedition/io/file/FileConnectionImpl", "fsExists", "(Ljava/lang/String;)Z", F_exists},
    {"javax/microedition/io/file/FileConnectionImpl", "fsIsDir", "(Ljava/lang/String;)Z", F_isDir},
    {"javax/microedition/io/file/FileConnectionImpl", "fsFileSize", "(Ljava/lang/String;)J", F_fileSize},
    {"javax/microedition/io/file/FileConnectionImpl", "fsLastMod", "(Ljava/lang/String;)J", F_lastMod},
    {"javax/microedition/io/file/FileConnectionImpl", "fsCreate", "(Ljava/lang/String;)Z", F_create},
    {"javax/microedition/io/file/FileConnectionImpl", "fsMkdir", "(Ljava/lang/String;)Z", F_mkdir},
    {"javax/microedition/io/file/FileConnectionImpl", "fsDelete", "(Ljava/lang/String;)Z", F_delete},
    {"javax/microedition/io/file/FileConnectionImpl", "fsRename", "(Ljava/lang/String;Ljava/lang/String;)Z", F_rename},
    {"javax/microedition/io/file/FileConnectionImpl", "fsReadAll", "(Ljava/lang/String;)[B", F_readAll},
    {"javax/microedition/io/file/FileConnectionImpl", "fsWriteAt", "(Ljava/lang/String;[BIIJ)Z", F_writeAt},
    {"javax/microedition/io/file/FileConnectionImpl", "fsList", "(Ljava/lang/String;)Ljava/lang/String;", F_list},
    {NULL, NULL, NULL, NULL}
};

void midp_fs_init(void)
{
    native_register(fs_natives);
}
