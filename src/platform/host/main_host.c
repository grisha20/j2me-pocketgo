/*
 * main_host.c - desktop headless front end for tests, profiling, and
 * screenshot/WAV verification on Windows and Linux.
 */
#include "host.h"
#include "../common/jad_util.h"
#include "../../ui/game_config.h"
#include "../../ui/launcher.h"
#include "../../ui/overlay.h"
#include "../../vm/vm.h"
#include "../../util/zip.h"
#include "../../midp/midp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int64_t     g_run_ms = -1;
static int         g_runs = 1;
static const char *g_screenshot;
static const char *g_present_shot;
static const char *g_audio_out;
static const char *g_ui_preview_dir;
static const char *g_roms_dir;
static int64_t     g_shot_every = -1;
static int64_t     g_next_shot;
static int         g_shot_index;
static char       *g_jad_text;
static size_t      g_jad_len;

static void usage(void)
{
    fprintf(stderr,
        "usage: j2me_host [options] game.jar|.jad [MIDletClass]\n"
        "       j2me_host [options] -cp <dir|jar> -main <Class> [args...]\n"
        "options:\n"
        "  --classlib PATH      classlib.jar path (default: build/classlib.jar)\n"
        "  --heap MB            Java heap in MB (default 8)\n"
        "  --screen WxH         virtual screen (default: auto or 240x320)\n"
        "  --scale MODE         fit|stretch|center|rot90 (for --present-shot)\n"
        "  --debug-hud          overlay debug HUD on --present-shot\n"
        "  --data DIR           RMS directory (default ./rms)\n"
        "  --run-ms N           stop after N ms\n"
        "  --keys SCRIPT        ms:keycode[:up],...\n"
        "  --screenshot FILE    save native RGB565 frame as PPM\n"
        "  --present-shot FILE  save 320x240 presented frame as PPM\n"
        "  --audio-out FILE     record stereo 32768 Hz WAV\n"
        "  --shot-every MS      periodic PPM snapshots\n"
        "  --runs N             restart VM N times in one process\n"
        "  --trace-classes      log class loading\n"
        "  --trace-exceptions   log exceptions\n"
        "  --trace-audio        log audio calls\n");
    exit(2);
}

static void parse_keys(const char *s)
{
    while (*s && host.n_script < MAX_SCRIPT) {
        char *end;
        long  at = strtol(s, &end, 10);
        if (*end != ':') usage();
        long key = strtol(end + 1, &end, 10);
        int  type = EV_KEY_DOWN;
        if (strncmp(end, ":up", 3) == 0) {
            type = EV_KEY_UP;
            end += 3;
        }
        ScriptEvent *e = &host.script[host.n_script++];
        e->at_ms = at;
        e->ev.type = type;
        e->ev.a = (int)key;
        e->ev.b = 0;
        s = (*end == ',') ? end + 1 : end;
        if (*end && *end != ',') usage();
    }
}

static Zip *open_zip_or_die(const char *path)
{
    Zip *z = zip_open_file(path);
    if (!z) {
        fprintf(stderr, "j2me_host: cannot open %s\n", path);
        exit(2);
    }
    return z;
}

static void poll_hook(void)
{
    midp_poll();
    host_audio_update();
    if (g_shot_every > 0 && g_screenshot && pal_time_ms() >= g_next_shot) {
        char path[512];
        snprintf(path, sizeof path, "%.*s-%d.ppm",
                 (int)strcspn(g_screenshot, "."), g_screenshot, g_shot_index++);
        host_write_screenshot(path, false);
        g_next_shot += g_shot_every;
    }
    if (g_run_ms >= 0 && pal_time_ms() >= g_run_ms)
        vm.exit_requested = true;
}

static int run_once(const VMOptions *opt, const char *classlib, const char *cp,
                    const char *main_class, const char *jar, const char *midlet,
                    int argc, char **argv, int first_arg)
{
    vm_init(opt);
    midp_init();
    res_set_system(open_zip_or_die(classlib));
    if (cp) {
        if (jad_ends_with_ci(cp, ".jar") || jad_ends_with_ci(cp, ".zip"))
            res_add_app_zip(open_zip_or_die(cp));
        else
            res_add_app_dir(cp);
    }

    const char *boot_args[64];
    int         n = 0;
    if (main_class) {
        boot_args[n++] = "-main";
        boot_args[n++] = main_class;
        for (int i = first_arg; i < argc && n < 64; i++)
            boot_args[n++] = argv[i];
    } else {
        if (g_jad_text)
            res_set_jad((const uint8_t *)g_jad_text, (uint32_t)g_jad_len);
        res_add_app_zip(open_zip_or_die(jar));
        boot_args[n++] = "-midlet";
        boot_args[n++] = midlet ? midlet : "";
    }

    if (!vm_boot(boot_args, n)) {
        fprintf(stderr, "j2me_host: VM boot failed\n");
        return 1;
    }
    vm_poll_hook = poll_hook;
    return vm_run();
}

int main(int argc, char **argv)
{
    int stack_base;
    heap_set_stack_base(&stack_base);

    VMOptions opt = {8u << 20, 16384, 512, false, false, false};
    const char *classlib = getenv("J2ME_CLASSLIB");
    if (!classlib) classlib = getenv("NANOJAVA_CLASSLIB");
    if (!classlib) classlib = "build/classlib.jar";

    const char *cp = NULL, *main_class = NULL, *jar = NULL, *midlet = NULL;
    char        jar_buf[1024];
    int         first_arg = argc;
    bool        screen_explicit = false;

    host.screen_w = 240;
    host.screen_h = 320;
    host.scale_mode = PRESENT_FIT;
    host.data_dir = "rms";

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        bool        has = i + 1 < argc;
        if (strcmp(a, "--classlib") == 0 && has) {
            classlib = argv[++i];
        } else if (strcmp(a, "--heap") == 0 && has) {
            opt.heap_size = (size_t)atoi(argv[++i]) << 20;
        } else if (strcmp(a, "--screen") == 0 && has) {
            if (sscanf(argv[++i], "%dx%d", &host.screen_w, &host.screen_h) != 2)
                usage();
            screen_explicit = true;
        } else if (strcmp(a, "--scale") == 0 && has) {
            host.scale_mode = present_parse_mode(argv[++i], PRESENT_FIT);
        } else if (strcmp(a, "--debug-hud") == 0) {
            host.debug_hud = true;
        } else if (strcmp(a, "--data") == 0 && has) {
            host.data_dir = argv[++i];
        } else if (strcmp(a, "--run-ms") == 0 && has) {
            g_run_ms = atol(argv[++i]);
        } else if (strcmp(a, "--keys") == 0 && has) {
            parse_keys(argv[++i]);
        } else if (strcmp(a, "--screenshot") == 0 && has) {
            g_screenshot = argv[++i];
        } else if (strcmp(a, "--present-shot") == 0 && has) {
            g_present_shot = argv[++i];
        } else if (strcmp(a, "--ui-preview-dir") == 0 && has) {
            g_ui_preview_dir = argv[++i];
        } else if (strcmp(a, "--roms") == 0 && has) {
            g_roms_dir = argv[++i];
        } else if (strcmp(a, "--runs") == 0 && has) {
            g_runs = atoi(argv[++i]);
        } else if (strcmp(a, "--audio-out") == 0 && has) {
            g_audio_out = argv[++i];
        } else if (strcmp(a, "--shot-every") == 0 && has) {
            g_shot_every = atol(argv[++i]);
            g_next_shot = g_shot_every;
        } else if (strcmp(a, "--trace-classes") == 0) {
            opt.trace_classes = true;
        } else if (strcmp(a, "--trace-exceptions") == 0) {
            opt.trace_exceptions = true;
        } else if (strcmp(a, "--trace-audio") == 0) {
            opt.trace_audio = true;
        } else if (strcmp(a, "-cp") == 0 && has) {
            cp = argv[++i];
        } else if (strcmp(a, "-main") == 0 && has) {
            main_class = argv[++i];
            first_arg = i + 1;
            break;
        } else if (a[0] == '-') {
            usage();
        } else if (!jar) {
            jar = a;
        } else if (!midlet) {
            midlet = a;
        } else {
            usage();
        }
    }
    if (!main_class && !jar)
        usage();

    if (jar && jad_ends_with_ci(jar, ".jad")) {
        if (!jad_load_and_resolve_jar(jar, &g_jad_text, &g_jad_len, jar_buf, sizeof jar_buf)) {
            fprintf(stderr, "j2me_host: cannot open %s\n", jar);
            return 2;
        }
        jar = jar_buf;
    }
    if (jar && !screen_explicit)
        jad_guess_screen_size(jar, g_jad_text, &host.screen_w, &host.screen_h);

    if (g_audio_out && !host_audio_open(g_audio_out)) {
        fprintf(stderr, "j2me_host: cannot open %s\n", g_audio_out);
        return 2;
    }

    int rc = 0;
    for (int r = 0; r < g_runs; r++) {
        rc = run_once(&opt, classlib, cp, main_class, jar, midlet, argc, argv, first_arg);
        if (r + 1 < g_runs) {
            midp_shutdown();
            vm_shutdown();
        }
        if (rc != 0)
            break;
    }

    if (g_screenshot && !host_write_screenshot(g_screenshot, false))
        fprintf(stderr, "j2me_host: no frame to save to %s\n", g_screenshot);
    if (g_present_shot && !host_write_screenshot(g_present_shot, true))
        fprintf(stderr, "j2me_host: no presented frame to save to %s\n", g_present_shot);

    if (g_ui_preview_dir) {
        char pbuf[512];
        GlobalConfig gc;
        global_config_defaults(&gc);
        global_config_toggle_fav(&gc, "aladdin_2_the_new_adventure_320x240");
        global_config_toggle_fav(&gc, "gothic3rus");

        /* 1. Launcher preview with real JAR icons */
        LauncherState ls;
        launcher_init(&ls, &gc, g_roms_dir ? g_roms_dir : ".", g_ui_preview_dir);
        launcher_draw(&ls, present_hw_buffer(), &gc);
        snprintf(pbuf, sizeof pbuf, "%s/ui_launcher.ppm", g_ui_preview_dir);
        present_write_ppm(pbuf, present_hw_buffer(), PRESENT_HW_W, PRESENT_HW_H);
        launcher_free(&ls);

        /* 2. Pause Menu / Remap / Virtual Numpad composited over real game frame */
        uint16_t game_bg[PRESENT_HW_W * PRESENT_HW_H];
        bool prev_hud = host.debug_hud;
        host.debug_hud = false;
        if (host_write_screenshot(NULL, true)) {
            memcpy(game_bg, present_hw_buffer(), sizeof game_bg);
        } else {
            memset(game_bg, 0, sizeof game_bg);
        }
        host.debug_hud = prev_hud;
        GameConfig cfg;
        game_config_init(&cfg, &gc, jar ? jar : "aladdin.jar", "Aladdin 2", NULL);
        cfg.dirty = true;
        OverlayState ovl;
        overlay_init(&ovl, &cfg, g_ui_preview_dir, "Aladdin: The New Adventures",
                     host.screen_w, host.screen_h, true);

        ovl.mode = OVL_PAUSE;
        ovl.cursor = 2;
        overlay_toast(&ovl, 0, 1500, "Display: FIT");
        memcpy(present_hw_buffer(), game_bg, sizeof game_bg);
        overlay_draw(present_hw_buffer(), &ovl);
        snprintf(pbuf, sizeof pbuf, "%s/ui_pause.ppm", g_ui_preview_dir);
        present_write_ppm(pbuf, present_hw_buffer(), PRESENT_HW_W, PRESENT_HW_H);

        ovl.toast[0] = '\0';
        ovl.mode = OVL_REMAP;
        ovl.remap_cursor = 1;
        memcpy(present_hw_buffer(), game_bg, sizeof game_bg);
        overlay_draw(present_hw_buffer(), &ovl);
        snprintf(pbuf, sizeof pbuf, "%s/ui_remap.ppm", g_ui_preview_dir);
        present_write_ppm(pbuf, present_hw_buffer(), PRESENT_HW_W, PRESENT_HW_H);

        ovl.mode = OVL_NUMPAD;
        ovl.numpad_row = 1;
        ovl.numpad_col = 1;
        ovl.numpad_held_kc = '5';
        memcpy(present_hw_buffer(), game_bg, sizeof game_bg);
        overlay_draw(present_hw_buffer(), &ovl);
        snprintf(pbuf, sizeof pbuf, "%s/ui_numpad.ppm", g_ui_preview_dir);
        present_write_ppm(pbuf, present_hw_buffer(), PRESENT_HW_W, PRESENT_HW_H);
    }

    host_audio_close();
    free(g_jad_text);
    return rc;
}
