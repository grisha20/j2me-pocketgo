/*
 * main_miyoo.c - PocketGo v1 standalone J2ME emulator entry point.
 *
 * Usage:
 *   j2me_pocketgo.elf [options]                   # launch built-in JAR browser
 *   j2me_pocketgo.elf [options] <game.jar|.jad>   # run game directly
 */
#define _POSIX_C_SOURCE 200809L

#include "miyoo.h"
#include "../common/jad_util.h"
#include "../../ui/game_config.h"
#include "../../ui/launcher.h"
#include "../../vm/vm.h"
#include "../../util/zip.h"
#include "../../midp/midp.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t g_term_flag;

static void on_term_signal(int sig)
{
    (void)sig;
    g_term_flag = 1;
    vm.exit_requested = true;
}

static void get_base_dir(const char *argv0, char *out, size_t out_sz)
{
    if (argv0) {
        const char *slash = strrchr(argv0, '/');
        if (slash && slash > argv0) {
            size_t len = (size_t)(slash - argv0);
            if (len < out_sz) {
                memcpy(out, argv0, len);
                out[len] = '\0';
                return;
            }
        }
    }
    snprintf(out, out_sz, ".");
}

static bool find_classlib(const char *arg_path, const char *base_dir, char *out, size_t out_sz)
{
    if (arg_path && access(arg_path, R_OK) == 0) {
        snprintf(out, out_sz, "%s", arg_path);
        return true;
    }
    const char *env = getenv("J2ME_CLASSLIB");
    if (env && access(env, R_OK) == 0) {
        snprintf(out, out_sz, "%s", env);
        return true;
    }
    snprintf(out, out_sz, "%s/classlib.jar", base_dir);
    if (access(out, R_OK) == 0)
        return true;
    if (access("classlib.jar", R_OK) == 0) {
        snprintf(out, out_sz, "classlib.jar");
        return true;
    }
    return false;
}

static bool run_launcher_ui(GlobalConfig *gc, const char *roms_arg, const char *base_dir,
                            char *out_game, size_t out_sz)
{
    LauncherState ls;
    launcher_init(&ls, gc, roms_arg, base_dir);
    launcher_draw(&ls, present_hw_buffer(), gc);
    miyoo_push_hw_fb();

    bool chosen = false;
    while (!g_term_flag) {
        bool redraw = false;
        PgButton btn;
        bool pressed = false, quit = false;
        while (miyoo_poll_ui_button(&btn, &pressed, &quit)) {
            if (quit) {
                launcher_free(&ls);
                return false;
            }
            LauncherResult r = launcher_handle_button(&ls, btn, pressed, gc, out_game, out_sz);
            redraw = true;
            if (r == LNCH_LAUNCH) {
                chosen = true;
                break;
            }
            if (r == LNCH_QUIT) {
                launcher_free(&ls);
                return false;
            }
        }
        if (chosen)
            break;
        if (redraw) {
            launcher_draw(&ls, present_hw_buffer(), gc);
            miyoo_push_hw_fb();
        }
        miyoo_delay_ms(16);
    }
    launcher_free(&ls);
    return chosen;
}

typedef struct CliOverrides {
    bool        screen_set;
    int         screen_w, screen_h;
    bool        scale_set;
    PresentMode scale_mode;
    bool        hud_set;
    bool        debug_hud;
    const char *rms_override;
    const char *midlet_class;
} CliOverrides;

static void read_midlet_name(Zip *z, const char *jad_text, char *out, size_t out_sz)
{
    out[0] = '\0';
    uint32_t mf_len = 0;
    uint8_t *mf = z ? zip_read_name(z, "META-INF/MANIFEST.MF", &mf_len) : NULL;
    const char *src = jad_text ? jad_text : (const char *)mf;
    if (src) {
        const char *p = src;
        while (*p) {
            const char *nl = strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == ' ')) len--;
            if (len > 12 && strncmp(p, "MIDlet-Name:", 12) == 0) {
                const char *v = p + 12;
                const char *end = p + len;
                while (v < end && (*v == ' ' || *v == '\t')) v++;
                size_t n = (size_t)(end - v);
                if (n >= out_sz) n = out_sz - 1;
                memcpy(out, v, n);
                out[n] = '\0';
                break;
            }
            if (!nl) break;
            p = nl + 1;
        }
    }
    free(mf);
}

static int run_game_session(const VMOptions *opt, const char *classlib_path,
                            const char *base_dir, const GlobalConfig *gc,
                            const char *game_path, const CliOverrides *cli)
{
    char  *jad_text = NULL;
    size_t jad_len = 0;
    char   jar_buf[1024];
    const char *jar_file = game_path;
    if (jad_ends_with_ci(game_path, ".jad")) {
        if (!jad_load_and_resolve_jar(game_path, &jad_text, &jad_len, jar_buf, sizeof jar_buf)) {
            fprintf(stderr, "[j2me:ERR] cannot open %s\n", game_path);
            return 2;
        }
        jar_file = jar_buf;
    }

    Zip *sys_zip = zip_open_file(classlib_path);
    Zip *app_zip = zip_open_file(jar_file);
    if (!sys_zip || !app_zip) {
        fprintf(stderr, "[j2me:ERR] failed to open %s or %s\n", classlib_path, jar_file);
        if (sys_zip) zip_close(sys_zip);
        if (app_zip) zip_close(app_zip);
        free(jad_text);
        return 2;
    }

    char midlet_name[80];
    read_midlet_name(app_zip, jad_text, midlet_name, sizeof midlet_name);

    GameConfig cfg;
    game_config_init(&cfg, gc, game_path, midlet_name[0] ? midlet_name : NULL, jad_text);
    game_config_load(&cfg, base_dir);
    if (cli->screen_set) {
        cfg.screen_w = cli->screen_w;
        cfg.screen_h = cli->screen_h;
    }
    if (cli->scale_set) {
        cfg.scale_mode = cli->scale_mode;
        cfg.scale_explicit = true;
    }
    if (cli->hud_set)
        cfg.debug_hud = cli->debug_hud;

    int eff_w = 240, eff_h = 320;
    game_config_effective_screen(&cfg, game_path, jad_text, &eff_w, &eff_h);

    char rms_buf[512];
    if (cli->rms_override && cli->rms_override[0]) {
        snprintf(rms_buf, sizeof rms_buf, "%s", cli->rms_override);
    } else {
        game_config_rms_path(base_dir, cfg.slug, rms_buf, sizeof rms_buf);
    }
    game_config_mkdirs(rms_buf);
    g_miyoo.data_dir = rms_buf;

    fprintf(stderr, "[j2me] jar=%s screen=%dx%d scale=%d heap=%uMB classlib=%s\n",
            jar_file, eff_w, eff_h, (int)cfg.scale_mode,
            (unsigned)(opt->heap_size >> 20), classlib_path);

    game_config_apply_input(&cfg);
    overlay_init(&g_miyoo.overlay, &cfg, base_dir,
                 midlet_name[0] ? midlet_name : cfg.slug,
                 eff_w, eff_h, g_miyoo.has_launcher);
    miyoo_begin_game(eff_w, eff_h, cfg.scale_mode, cfg.debug_hud, cfg.volume);

    vm_init(opt);
    midp_init();
    res_set_system(sys_zip);
    res_add_app_zip(app_zip);
    if (jad_text)
        res_set_jad((const uint8_t *)jad_text, (uint32_t)jad_len);
    vm_poll_hook = miyoo_poll_hook;

    const char *boot_args[2];
    boot_args[0] = "-midlet";
    boot_args[1] = cli->midlet_class ? cli->midlet_class : "";

    int rc = 1;
    if (vm_boot(boot_args, 2))
        rc = vm_run();
    if (g_miyoo.shot_path)
        miyoo_save_screenshot(g_miyoo.shot_path);

    miyoo_end_game();
    midp_shutdown();
    vm_shutdown(); /* res_reset() closes app_zip and sys_zip */
    free(jad_text);
    return rc;
}

int main(int argc, char **argv)
{
    int stack_base;
    heap_set_stack_base(&stack_base);

    const char *log_file = getenv("J2ME_LOG_FILE");
    if (log_file && log_file[0])
        (void)freopen(log_file, "w", stderr);

    signal(SIGTERM, on_term_signal);
    signal(SIGINT, on_term_signal);

    char base_dir[256];
    get_base_dir(argv[0], base_dir, sizeof base_dir);

    VMOptions opt = {8u << 20, 16384, 512, false, false, false};
    const char *env_heap = getenv("J2ME_HEAP_MB");
    if (env_heap && atoi(env_heap) >= 2 && atoi(env_heap) <= 16)
        opt.heap_size = (size_t)atoi(env_heap) << 20;

    memset(&g_miyoo, 0, sizeof g_miyoo);
    g_miyoo.run_ms = -1;

    CliOverrides cli;
    memset(&cli, 0, sizeof cli);

    const char *env_hud = getenv("J2ME_DEBUG_HUD");
    if (env_hud && env_hud[0] == '1') { cli.hud_set = true; cli.debug_hud = true; }
    const char *env_verb = getenv("J2ME_VERBOSE");
    if (env_verb && env_verb[0] == '1') g_miyoo.verbose = true;
    const char *env_noaud = getenv("J2ME_NO_AUDIO");
    if (env_noaud && env_noaud[0] == '1') g_miyoo.no_audio = true;
    const char *env_run = getenv("J2ME_RUN_MS");
    if (env_run && env_run[0]) g_miyoo.run_ms = atol(env_run);
    const char *env_shot = getenv("J2ME_SHOT_PATH");
    if (env_shot && env_shot[0]) g_miyoo.shot_path = env_shot;
    const char *env_data = getenv("J2ME_RMS_DIR");
    if (env_data && env_data[0]) cli.rms_override = env_data;
    const char *env_scr = getenv("J2ME_SCREEN");
    if (env_scr && sscanf(env_scr, "%dx%d", &cli.screen_w, &cli.screen_h) == 2)
        cli.screen_set = true;
    const char *env_scale = getenv("J2ME_SCALE");
    if (env_scale && env_scale[0]) {
        cli.scale_mode = present_parse_mode(env_scale, PRESENT_FIT);
        cli.scale_set = true;
    }

    const char *classlib_arg = NULL;
    const char *roms_arg = getenv("J2ME_ROMS_DIR");
    const char *jar_arg = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        bool has = i + 1 < argc;
        if (strcmp(a, "--classlib") == 0 && has) {
            classlib_arg = argv[++i];
        } else if (strcmp(a, "--roms") == 0 && has) {
            roms_arg = argv[++i];
        } else if (strcmp(a, "--heap") == 0 && has) {
            int mb = atoi(argv[++i]);
            if (mb >= 2 && mb <= 16) opt.heap_size = (size_t)mb << 20;
        } else if (strcmp(a, "--screen") == 0 && has) {
            if (sscanf(argv[++i], "%dx%d", &cli.screen_w, &cli.screen_h) == 2)
                cli.screen_set = true;
        } else if (strcmp(a, "--scale") == 0 && has) {
            cli.scale_mode = present_parse_mode(argv[++i], PRESENT_FIT);
            cli.scale_set = true;
        } else if (strcmp(a, "--debug-hud") == 0) {
            cli.hud_set = true;
            cli.debug_hud = true;
        } else if (strcmp(a, "--verbose") == 0) {
            g_miyoo.verbose = true;
        } else if (strcmp(a, "--no-audio") == 0) {
            g_miyoo.no_audio = true;
        } else if (strcmp(a, "--data") == 0 && has) {
            cli.rms_override = argv[++i];
        } else if (strcmp(a, "--run-ms") == 0 && has) {
            g_miyoo.run_ms = atol(argv[++i]);
        } else if (strcmp(a, "--screenshot") == 0 && has) {
            g_miyoo.shot_path = argv[++i];
        } else if (strcmp(a, "--trace-exceptions") == 0) {
            opt.trace_exceptions = true;
        } else if (!jar_arg) {
            jar_arg = a;
        } else if (!cli.midlet_class) {
            cli.midlet_class = a;
        }
    }

    char classlib_path[512];
    if (!find_classlib(classlib_arg, base_dir, classlib_path, sizeof classlib_path)) {
        fprintf(stderr, "[j2me:ERR] classlib.jar not found\n");
        return 2;
    }

    if (!miyoo_platform_init())
        return 1;
    /* Re-install handlers after SDL_Init so SIGINT/SIGTERM always exit cleanly. */
    signal(SIGTERM, on_term_signal);
    signal(SIGINT, on_term_signal);

    GlobalConfig gc;
    global_config_load(&gc, base_dir);

    int  rc = 0;
    char current_game[512] = {0};
    bool direct_mode = (jar_arg != NULL);
    g_miyoo.has_launcher = !direct_mode;
    if (direct_mode)
        snprintf(current_game, sizeof current_game, "%s", jar_arg);

    while (!g_term_flag) {
        if (!current_game[0]) {
            g_miyoo.has_launcher = true;
            if (!run_launcher_ui(&gc, roms_arg, base_dir, current_game, sizeof current_game))
                break;
        }

        rc = run_game_session(&opt, classlib_path, base_dir, &gc, current_game, &cli);

        if (g_term_flag || g_miyoo.exit_reason == MIYOO_EXIT_QUIT)
            break;
        if (g_miyoo.exit_reason == MIYOO_EXIT_RESTART) {
            /* Clear CLI screen/scale overrides so user's newly saved .ini applies on restart. */
            cli.screen_set = false;
            cli.scale_set = false;
            continue;
        }
        if (g_miyoo.exit_reason == MIYOO_EXIT_LAUNCHER || !direct_mode) {
            current_game[0] = '\0';
            cli.screen_set = false;
            cli.scale_set = false;
            cli.midlet_class = NULL;
            continue;
        }
        break;
    }

    miyoo_platform_shutdown();
    return rc;
}
