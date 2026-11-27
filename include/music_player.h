#ifndef MUSIC_PLAYER_H
#define MUSIC_PLAYER_H

#include <stdbool.h>

/*
 * Play a user-supplied audio file (e.g. a title tune or a closing theme).
 *
 * This is intentionally separate from the real-time syscall sound engine:
 * a whole song cannot be mapped 1:1 onto syscalls (a program makes hundreds
 * of them per second), so music is played BEFORE tracing starts (intro) or
 * AFTER it ends (outro), while the syscall tones play in between.
 *
 * - Blocks until the file finishes, max_secs elapses, or Ctrl+C is pressed.
 * - Tries several common command-line players until one works
 *   (paplay, aplay, ffplay, mpg123, mpv), chosen by file extension.
 * - max_secs <= 0 means "play the whole file".
 *
 * Returns true if the file played (or was cut short on purpose),
 * false if it could not be played (missing file / no working player).
 */
bool music_play_file(const char *path, const char *label, int max_secs);

#endif // MUSIC_PLAYER_H
