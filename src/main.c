#include "common.h"
#include "process_manager.h"
#include "tracer.h"
#include "decoder.h"
#include "event_queue.h"
#include "sound_engine.h"
#include "signal_handler.h"
#include "display.h"
#include "music_player.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

orchestra_config_t g_config;
orchestra_stats_t g_stats;
// Default intro/outro: music/intro.wav and music/outro.wav, looked up next to
// the executable (so it works no matter which folder you run it from).
static char g_default_intro[PATH_MAX];
static char g_default_outro[PATH_MAX];

static void resolve_default_music(void) {
    char exe[PATH_MAX - 32]; // leave room for "/music/outro.wav"
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return;
    exe[n] = '\0';
    char *slash = strrchr(exe, '/');
    if (!slash) return;
    *slash = '\0';

    snprintf(g_default_intro, sizeof(g_default_intro), "%s/music/intro.wav", exe);
    snprintf(g_default_outro, sizeof(g_default_outro), "%s/music/outro.wav", exe);

    if (!g_config.intro_path && access(g_default_intro, R_OK) == 0) {
        g_config.intro_path = g_default_intro;
    }
    if (!g_config.outro_path && access(g_default_outro, R_OK) == 0) {
        g_config.outro_path = g_default_outro;
    }
}
static void print_usage(const char *prog_name) {
    printf("Syscall Orchestra — Real-Time Linux Syscall Audio Synthesizer\n");
    printf("Usage:\n");
    printf("  %s [options] <target_executable> [target_args...]\n\n", prog_name);
    printf("Options:\n");
    printf("  --no-audio   Disable sound engine (tracing and decoding only)\n");
    printf("  --verbose    Display detailed entry/exit events and register details\n");
    printf("  --debug      Enable PTRACE_PEEKTEXT memory/instruction inspection\n");
    printf("  --quiet      Suppress live event lines, output final stats only\n");
    printf("  --stats      Show summary statistics upon exit\n");
    printf("  --intro FILE Play your own music file before tracing starts\n");
    printf("  --outro FILE Play your own music file after tracing ends\n");
    printf("  --music-secs N  Cut intro/outro music off after N seconds (default: whole file)\n");
    printf("  --help       Show this help message\n\n");
    printf("Examples:\n");
    printf("  %s ./targets/file_activity\n", prog_name);
    printf("  %s --no-audio ./targets/file_activity\n", prog_name);
    printf("  %s --debug --verbose ./targets/mixed_activity\n", prog_name);
    printf("  %s --intro music/intro.wav --outro music/outro.wav ./targets/mixed_activity\n", prog_name);
}

int main(int argc, char *argv[]) {
    memset(&g_config, 0, sizeof(g_config));
    memset(&g_stats, 0, sizeof(g_stats));

    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    int target_idx = -1;
    bool no_music = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-audio") == 0) {
            g_config.no_audio = true;
        } else if (strcmp(argv[i], "--verbose") == 0) {
            g_config.verbose = true;
        } else if (strcmp(argv[i], "--debug") == 0) {
            g_config.debug = true;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            g_config.quiet = true;
        } else if (strcmp(argv[i], "--no-music") == 0) {
            no_music = true;
        } else if (strcmp(argv[i], "--stats") == 0) {
            g_config.stats_only = true;
        } else if (strcmp(argv[i], "--intro") == 0 || strcmp(argv[i], "--outro") == 0 ||
                   strcmp(argv[i], "--music-secs") == 0) {
            const char *opt = argv[i];
            if (i + 1 >= argc) {
                fprintf(stderr, "[ERROR] Option %s needs a value.\n", opt);
                print_usage(argv[0]);
                return 1;
            }
            i++;
            if (strcmp(opt, "--intro") == 0) {
                g_config.intro_path = argv[i];
            } else if (strcmp(opt, "--outro") == 0) {
                g_config.outro_path = argv[i];
            } else {
                char *end = NULL;
                long secs = strtol(argv[i], &end, 10);
                if (end == argv[i] || *end != '\0' || secs < 0 || secs > 3600) {
                    fprintf(stderr, "[ERROR] --music-secs expects a whole number of seconds (0-3600), got '%s'.\n", argv[i]);
                    return 1;
                }
                g_config.music_max_secs = (int)secs;
            }
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "[ERROR] Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        } else {
            target_idx = i;
            break;
        }
    }

    if (target_idx == -1) {
        fprintf(stderr, "[ERROR] No target executable specified.\n");
        print_usage(argv[0]);
        return 1;
    }

    g_config.target_path = argv[target_idx];
    g_config.target_argv = &argv[target_idx];
    g_config.target_argc = argc - target_idx;

    // Set up signal handlers for graceful SIGINT/SIGTERM shutdown
    if (!no_music) {
        resolve_default_music();
    }
    setup_signal_handlers();

    // Optional intro music: plays fully BEFORE the audio engine opens the sound
    // device and before the target starts, so the two never compete for audio.
    if (g_config.intro_path) {
        if (g_config.no_audio) {
            fprintf(stderr, "[INFO] --no-audio is set: skipping intro/outro music.\n");
        } else {
            music_play_file(g_config.intro_path, "intro", g_config.music_max_secs);
            if (is_shutdown_requested()) {
                return 130; // Ctrl+C during the intro: quit before tracing anything
            }
        }
    } else if (g_config.outro_path && g_config.no_audio) {
        fprintf(stderr, "[INFO] --no-audio is set: skipping intro/outro music.\n");
    }

    // Initialize decoder and queue
    decoder_init();

    event_queue_t event_q;
    event_queue_init(&event_q);

    // Initialize sound engine
    if (!sound_engine_init(&event_q)) {
        fprintf(stderr, "[WARNING] Sound engine initialization failed; falling back to --no-audio mode.\n");
        g_config.no_audio = true;
    }

    // Launch child process with ptrace TRACEME
    pid_t child_pid = launch_target_process(&g_config);
    if (child_pid <= 0) {
        fprintf(stderr, "[ERROR] Failed to launch target process '%s'.\n", g_config.target_path);
        sound_engine_cleanup();
        event_queue_destroy(&event_q);
        return 1;
    }

    // Run tracing loop
    int res = tracer_run(child_pid, &event_q);

    // Clean up resources
    terminate_child_process(child_pid);
    sound_engine_cleanup();
    event_queue_destroy(&event_q);

    // Optional outro music: plays AFTER the summary is printed and the audio
    // engine has released the sound device. Skipped if the user hit Ctrl+C.
    if (g_config.outro_path && !g_config.no_audio && !is_shutdown_requested()) {
        music_play_file(g_config.outro_path, "outro", g_config.music_max_secs);
    }

    return res;
}
