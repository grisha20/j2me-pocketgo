/*
 * midp.c - MIDP module initialization.
 */
#include "midp.h"
#include "../vm/vm.h"
#include "../m3g/m3g_bridge.h"

void midp_events_init(void);
void midp_lcdui_init(void);
void midp_storage_init(void);
void midp_fs_init(void);
void midp_audio_init(void);
void midp_audio_shutdown(void);

void midp_init(void)
{
    midp_events_init();
    midp_lcdui_init();
    midp_storage_init();
    midp_fs_init();
    midp_audio_init();
    m3g_bridge_init();
}

void midp_shutdown(void)
{
    m3g_bridge_shutdown();
    midp_audio_shutdown();
}
