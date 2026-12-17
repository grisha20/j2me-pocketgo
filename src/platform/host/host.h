/*
 * host.h - shared state between main_host.c and pal_host.c.
 */
#ifndef NJ_HOST_H
#define NJ_HOST_H

#include "../../pal/pal.h"
#include "../common/present.h"

#define MAX_SCRIPT 256

typedef struct ScriptEvent {
    int64_t at_ms;
    NjEvent ev;
} ScriptEvent;

typedef struct HostConfig {
    int          screen_w, screen_h;
    PresentMode  scale_mode;
    bool         debug_hud;
    const char  *data_dir;
    ScriptEvent  script[MAX_SCRIPT];
    int          n_script;
    int          frames_presented;
    int64_t      idle_ms;
} HostConfig;

extern HostConfig host;

bool host_write_screenshot(const char *path, bool use_presenter);
bool host_audio_open(const char *path);
void host_audio_update(void);
void host_audio_close(void);

#endif /* NJ_HOST_H */
