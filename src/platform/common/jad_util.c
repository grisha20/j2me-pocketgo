/*
 * jad_util.c - .jad loader and screen resolution detection.
 */
#include "jad_util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool jad_ends_with_ci(const char *s, const char *suffix)
{
    if (!s || !suffix) return false;
    size_t a = strlen(s), b = strlen(suffix);
    if (a < b) return false;
    const char *p = s + a - b;
    for (size_t i = 0; i < b; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i]))
            return false;
    }
    return true;
}

bool jad_load_and_resolve_jar(const char *jad_path, char **out_text, size_t *out_len,
                              char *jar_out, size_t jar_out_size)
{
    FILE *f = fopen(jad_path, "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0 || sz > 256 * 1024) {
        fclose(f);
        return false;
    }
    char *buf = malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return false;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[n] = '\0';

    if (out_text) *out_text = buf;
    if (out_len) *out_len = n;

    snprintf(jar_out, jar_out_size, "%s", jad_path);
    char *slash = strrchr(jar_out, '/');
    char *bslash = strrchr(jar_out, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    char *base = slash ? slash + 1 : jar_out;

    const char *url = strstr(buf, "MIDlet-Jar-URL:");
    if (url) {
        url += strlen("MIDlet-Jar-URL:");
        while (*url == ' ' || *url == '\t') url++;
        size_t len = strcspn(url, "\r\n");
        const char *name = url;
        for (const char *p = url; p < url + len; p++) {
            if (*p == '/' || *p == '\\')
                name = p + 1;
        }
        len -= (size_t)(name - url);
        if (len > 0 && (size_t)(base - jar_out) + len < jar_out_size) {
            memcpy(base, name, len);
            base[len] = '\0';
            FILE *j = fopen(jar_out, "rb");
            if (j) {
                fclose(j);
                return true;
            }
        }
    }

    size_t plen = strlen(jad_path);
    if (plen >= 4 && plen < jar_out_size)
        snprintf(jar_out, jar_out_size, "%.*s.jar", (int)(plen - 4), jad_path);
    return true;
}

static bool match_wh_in_text(const char *s, int *out_w, int *out_h)
{
    if (!s) return false;
    static const struct { const char *pat; int w, h; } presets[] = {
        {"320x240", 320, 240}, {"320X240", 320, 240}, {"320,240", 320, 240},
        {"240x320", 240, 320}, {"240X320", 240, 320}, {"240,320", 240, 320},
        {"176x220", 176, 220}, {"176X220", 176, 220}, {"176,220", 176, 220},
        {"176x208", 176, 208}, {"176X208", 176, 208}, {"176,208", 176, 208},
        {"128x160", 128, 160}, {"128X160", 128, 160}, {"128,160", 128, 160},
        {"128x128", 128, 128}, {"128X128", 128, 128}, {"128,128", 128, 128},
        {"240x240", 240, 240}, {"208x208", 208, 208}
    };
    for (size_t i = 0; i < sizeof(presets) / sizeof(presets[0]); i++) {
        if (strstr(s, presets[i].pat)) {
            *out_w = presets[i].w;
            *out_h = presets[i].h;
            return true;
        }
    }
    return false;
}

void jad_guess_screen_size(const char *jar_path, const char *jad_text,
                           int *out_w, int *out_h)
{
    if (jad_text) {
        const char *tag = strstr(jad_text, "Nokia-MIDlet-Original-Display-Size:");
        if (tag && match_wh_in_text(tag, out_w, out_h))
            return;
        if (match_wh_in_text(jad_text, out_w, out_h))
            return;
    }
    if (jar_path && match_wh_in_text(jar_path, out_w, out_h))
        return;
    *out_w = 240;
    *out_h = 320;
}
