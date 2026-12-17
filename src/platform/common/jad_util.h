/*
 * jad_util.h - shared .jad loader and screen-size heuristic helper.
 */
#ifndef NJ_JAD_UTIL_H
#define NJ_JAD_UTIL_H

#include <stddef.h>
#include <stdbool.h>

/* Returns true if `s` ends with `suffix` (case-insensitive). */
bool jad_ends_with_ci(const char *s, const char *suffix);

/* Read a .jad file into a malloc'd buffer (*out_text, *out_len) and resolve
 * the accompanying .jar path into `jar_out`. Returns false on I/O failure. */
bool jad_load_and_resolve_jar(const char *jad_path, char **out_text, size_t *out_len,
                              char *jar_out, size_t jar_out_size);

/* Detect typical J2ME screen size (e.g. 320x240, 240x320, 176x220, 128x160)
 * from JAD/manifest text and/or filename. Writes defaults if undetected. */
void jad_guess_screen_size(const char *jar_path, const char *jad_text,
                           int *out_w, int *out_h);

#endif /* NJ_JAD_UTIL_H */
