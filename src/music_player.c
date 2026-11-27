#include "music_player.h"
#include "common.h"
#include "signal_handler.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#define MAX_PLAYER_ARGS 8
#define FILE_PLACEHOLDER "%f"

typedef struct {
    const char *argv[MAX_PLAYER_ARGS]; // argv[0] = program name; "%f" is replaced by the file path
} player_cmd_t;

/*
 * Players are tried in order until one succeeds. WAV files avoid ffplay/mpv
 * unless nothing lighter is installed. Non-WAV files (mp3, ogg, flac, m4a...)
 * deliberately skip 'aplay', because aplay would treat them as raw samples
 * and play loud static instead of music.
 */
static const player_cmd_t PLAYERS_WAV[] = {
    { { "paplay", FILE_PLACEHOLDER, NULL } },
    { { "aplay", "-q", FILE_PLACEHOLDER, NULL } },
    { { "ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", FILE_PLACEHOLDER, NULL } },
    { { "mpv", "--no-video", "--really-quiet", FILE_PLACEHOLDER, NULL } },
};

static const player_cmd_t PLAYERS_OTHER[] = {
    { { "ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", FILE_PLACEHOLDER, NULL } },
    { { "mpg123", "-q", FILE_PLACEHOLDER, NULL } },
    { { "mpv", "--no-video", "--really-quiet", FILE_PLACEHOLDER, NULL } },
    { { "paplay", FILE_PLACEHOLDER, NULL } },
};

typedef enum {
    RUN_OK,      // player ran and exited successfully
    RUN_FAILED,  // player missing or errored out -> try the next one
    RUN_STOPPED  // interrupted on purpose (Ctrl+C or time limit) -> do not try others
} run_result_t;

static bool has_wav_extension(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return false;
    return strcasecmp(dot, ".wav") == 0 || strcasecmp(dot, ".wave") == 0;
}

static double monotonic_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static run_result_t run_player(const player_cmd_t *cmd, const char *path, int max_secs) {
    char *args[MAX_PLAYER_ARGS + 1];
    int n = 0;
    for (int i = 0; i < MAX_PLAYER_ARGS && cmd->argv[i] != NULL; i++) {
        const char *a = cmd->argv[i];
        args[n++] = (char *)(strcmp(a, FILE_PLACEHOLDER) == 0 ? path : a);
    }
    args[n] = NULL;

    pid_t pid = fork();
    if (pid < 0) {
        return RUN_FAILED;
    }

    if (pid == 0) {
        // Child: run in its own process group so we can stop the player (and
        // anything it spawns) cleanly, instead of relying on the terminal.
        setpgid(0, 0);

        // Silence the player so it doesn't clutter the trace output
        // or fight over the terminal's keyboard input.
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO) close(devnull);
        }
        execvp(args[0], args);
        _exit(127); // not installed
    }

    setpgid(pid, pid); // also set from the parent to avoid a startup race (errors are harmless)

    // Parent: poll so Ctrl+C and the optional time limit both stay responsive.
    double start = monotonic_seconds();
    int status = 0;
    bool stopped = false;

    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) break;
        if (r < 0 && errno != EINTR) return RUN_FAILED;

        bool timed_out = (max_secs > 0) && (monotonic_seconds() - start >= (double)max_secs);
        if (is_shutdown_requested() || timed_out) {
            kill(-pid, SIGTERM); // whole group: the player plus any helper it started
            kill(pid, SIGTERM);  // fallback if the group could not be created
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
                // retry until the player is reaped
            }
            stopped = true;
            break;
        }
        usleep(50 * 1000);
    }

    if (stopped) return RUN_STOPPED;
    if (WIFSIGNALED(status)) return RUN_STOPPED; // player killed by a signal (e.g. Ctrl+C hit it first)
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return RUN_OK;
    return RUN_FAILED;
}

bool music_play_file(const char *path, const char *label, int max_secs) {
    if (!path || path[0] == '\0') return false;

    if (is_shutdown_requested()) return true;

    if (access(path, R_OK) != 0) {
        fprintf(stderr, "[WARNING] %s music file '%s' cannot be read: %s\n", label, path, strerror(errno));
        return false;
    }

    if (!g_config.quiet) {
        printf("[MUSIC] Playing %s: %s", label, path);
        if (max_secs > 0) printf(" (max %d s)", max_secs);
        printf("\n");
        fflush(stdout);
    }

    const player_cmd_t *list;
    size_t count;
    if (has_wav_extension(path)) {
        list = PLAYERS_WAV;
        count = sizeof(PLAYERS_WAV) / sizeof(PLAYERS_WAV[0]);
    } else {
        list = PLAYERS_OTHER;
        count = sizeof(PLAYERS_OTHER) / sizeof(PLAYERS_OTHER[0]);
    }

    for (size_t i = 0; i < count; i++) {
        run_result_t r = run_player(&list[i], path, max_secs);
        if (r == RUN_OK || r == RUN_STOPPED) return true;
    }

    fprintf(stderr, "[WARNING] Could not play %s music '%s': no working audio player found.\n", label, path);
    fprintf(stderr, "          Install one, e.g.:  sudo apt install pulseaudio-utils ffmpeg\n");
    return false;
}
