#include "sound_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <unistd.h>
#include <pthread.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define SAMPLE_RATE 44100
#define MAX_SAMPLES (SAMPLE_RATE * 1) // Up to 1 second maximum

#ifdef HAS_ALSA
#include <alsa/asoundlib.h>
static snd_pcm_t *g_alsa_pcm = NULL;
#endif

static pthread_t g_audio_thread;
static event_queue_t *g_queue_ptr = NULL;
static bool g_engine_running = false;
static FILE *g_pipe_file = NULL;

// Rate-limiting timestamp (in milliseconds)
static unsigned long get_time_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ts.tv_sec * 1000) + (ts.tv_nsec / 1000000);
}

// Generate raw 16-bit PCM waveform in buffer
static int synthesize_waveform(sound_type_t type, int16_t *buffer, int max_len) {
    int duration_ms = 80;
    double freq1 = 440.0;
    double freq2 = 0.0;
    double freq3 = 0.0;
    int mode = 0; // 0=sine, 1=sweep, 2=chord, 3=decay, 4=bass

    switch (type) {
        case SOUND_LOW_SHORT_NOTE:
            freq1 = 130.81; // C3
            duration_ms = 70;
            mode = 0;
            break;
        case SOUND_HIGH_SHORT_NOTE:
            freq1 = 783.99; // G5
            duration_ms = 70;
            mode = 0;
            break;
        case SOUND_SOFT_CHIME:
            freq1 = 659.25; // E5
            freq2 = 987.77; // B5
            duration_ms = 120;
            mode = 2;
            break;
        case SOUND_DESCENDING_BLIP:
            freq1 = 523.25; // C5 down to C4
            freq2 = 261.63;
            duration_ms = 90;
            mode = 1; // pitch sweep
            break;
        case SOUND_CHORD:
            freq1 = 261.63; // C4
            freq2 = 329.63; // E4
            freq3 = 392.00; // G4
            duration_ms = 140;
            mode = 2; // chord
            break;
        case SOUND_RISING_SWEEP:
            freq1 = 150.0;
            freq2 = 900.0;
            duration_ms = 140;
            mode = 1; // sweep
            break;
        case SOUND_SUSTAINED_TONE:
            freq1 = 440.0; // A4
            duration_ms = 120;
            mode = 0;
            break;
        case SOUND_DEEP_BASS:
            freq1 = 65.41; // C2
            duration_ms = 100;
            mode = 4; // deep bass
            break;
        case SOUND_FADE_OUT_TONE:
            freq1 = 220.0; // A3
            duration_ms = 160;
            mode = 3; // decay
            break;
        case SOUND_NEUTRAL_BLIP:
            freq1 = 349.23; // F4
            duration_ms = 50;
            mode = 0;
            break;
        case SOUND_UNKNOWN_BLIP:
        default:
            freq1 = 293.66; // D4
            duration_ms = 40;
            mode = 0;
            break;
    }

    int num_samples = (SAMPLE_RATE * duration_ms) / 1000;
    if (num_samples > max_len) num_samples = max_len;

    for (int i = 0; i < num_samples; i++) {
        double t = (double)i / SAMPLE_RATE;
        double progress = (double)i / num_samples;
        double sample_val = 0.0;

        // Apply smooth envelope (fade in and fade out)
        double env = 1.0;
        if (progress < 0.1) {
            env = progress / 0.1;
        } else if (progress > 0.8) {
            env = (1.0 - progress) / 0.2;
        }

        if (mode == 0) { // Sine
            sample_val = sin(2.0 * M_PI * freq1 * t);
        } else if (mode == 1) { // Sweep
            double current_freq = freq1 + (freq2 - freq1) * progress;
            sample_val = sin(2.0 * M_PI * current_freq * t);
        } else if (mode == 2) { // Chord
            sample_val = (sin(2.0 * M_PI * freq1 * t) + 
                          sin(2.0 * M_PI * freq2 * t) + 
                          (freq3 > 0 ? sin(2.0 * M_PI * freq3 * t) : 0.0)) / 3.0;
        } else if (mode == 3) { // Exponential decay
            double dec_env = exp(-5.0 * progress);
            sample_val = sin(2.0 * M_PI * freq1 * t) * dec_env;
        } else if (mode == 4) { // Deep bass triangle wave
            double phase = fmod(t * freq1, 1.0);
            sample_val = (phase < 0.5) ? (4.0 * phase - 1.0) : (3.0 - 4.0 * phase);
        }

        int16_t pcm_sample = (int16_t)(sample_val * env * 12000.0);
        buffer[i] = pcm_sample;
    }

    return num_samples;
}

// Output PCM buffer to sound device or raw pipe
static void play_pcm_buffer(const int16_t *buffer, int num_samples) {
    if (g_config.no_audio || num_samples <= 0) return;

#ifdef HAS_ALSA
    if (g_alsa_pcm) {
                const int16_t *p = buffer;
        snd_pcm_sframes_t left = num_samples;
        int retries = 0;
        while (left > 0 && retries < 3) {
            snd_pcm_sframes_t w = snd_pcm_writei(g_alsa_pcm, p, left);
            if (w < 0) {
                int rc = snd_pcm_recover(g_alsa_pcm, (int)w, 1); // fixes underrun (-EPIPE) / suspend
                if (rc < 0) {
                    static bool warned = false;
                    if (!warned) {
                        fprintf(stderr, "[WARNING] Audio write failed: %s\n", snd_strerror(rc));
                        warned = true;
                    }
                    return;
                }
                retries++;
                continue; // retry the SAME note instead of throwing it away
            }
            if (w == 0) break;
            p += w;
            left -= w;
        }
        return;
    }
#endif

    if (g_pipe_file) {
        if (fwrite(buffer, sizeof(int16_t), num_samples, g_pipe_file) != (size_t)num_samples) {
            pclose(g_pipe_file);
            g_pipe_file = NULL;
        } else {
            fflush(g_pipe_file);
        }
    }
}

// Worker thread handling audio playback
static void* audio_worker_thread(void *arg) {
    (void)arg;
    int16_t pcm_buf[4096];
    unsigned long last_play_ms = 0;
    const unsigned long min_interval_ms = 25; // Cap to max 40 notes/sec for audio clarity

    for (;;) { // ends when the queue is shut down AND empty, so nothing queued is thrown away at exit
        syscall_event_t ev;
        if (!event_queue_pop(g_queue_ptr, &ev)) {
            break; // Queue shut down
        }

        if (g_config.no_audio || ev.sound == SOUND_NONE) {
            continue;
        }

        // Stay "live": a note takes 70-160 ms but the traced program makes syscalls far faster.
        // If we are falling behind, skip the stale events and play what is happening NOW.
        pthread_mutex_lock(&g_queue_ptr->lock);
        int backlog = g_queue_ptr->count;
        pthread_mutex_unlock(&g_queue_ptr->lock);
        if (backlog > 12) {
            g_stats.sound_events_dropped++;
            continue;
        }

        // Rate limiting check
        unsigned long now = get_time_ms();
        if (now - last_play_ms < min_interval_ms) {
            // Throttle audio output slightly
            usleep((min_interval_ms - (now - last_play_ms)) * 1000);
        }

        int samples = synthesize_waveform(ev.sound, pcm_buf, 4096);
        play_pcm_buffer(pcm_buf, samples);
        last_play_ms = get_time_ms();
        g_stats.sound_events_played++;
    }

    return NULL;
}

bool sound_engine_init(event_queue_t *queue) {
    g_queue_ptr = queue;

    if (g_config.no_audio) {
        return true; // Silent mode initialized cleanly
    }

#ifdef HAS_ALSA
    if (!getenv("ORCHESTRA_PIPE") &&
        snd_pcm_open(&g_alsa_pcm, "default", SND_PCM_STREAM_PLAYBACK, 0) == 0) {
        int err = snd_pcm_set_params(g_alsa_pcm, SND_PCM_FORMAT_S16_LE,
                                     SND_PCM_ACCESS_RW_INTERLEAVED, 1, 44100, 1, 100000);
        if (err < 0) {
            fprintf(stderr, "[WARNING] ALSA setup failed (%s) - using pipe fallback.\n", snd_strerror(err));
            snd_pcm_close(g_alsa_pcm);
            g_alsa_pcm = NULL;
        } else {
            // Wake the sound server NOW (50 ms of silence) so the first real note isn't delayed
            int16_t silence[2205] = {0};
            snd_pcm_writei(g_alsa_pcm, silence, 2205);
        }
    } else {
        g_alsa_pcm = NULL;
    }
#endif

    // Fallback: pipe to aplay if ALSA wasn't compiled in or opened
#ifdef HAS_ALSA
    if (!g_alsa_pcm)
#endif
    {
        g_pipe_file = popen("paplay --raw --format=s16le --rate=44100 --channels=1 2>/dev/null", "w");
    }

    g_engine_running = true;
    if (pthread_create(&g_audio_thread, NULL, audio_worker_thread, NULL) != 0) {
        g_engine_running = false;
        return false;
    }

    return true;
}

void sound_engine_cleanup(void) {
    if (!g_engine_running && !g_pipe_file) return;

    g_engine_running = false;
    if (g_queue_ptr) {
        event_queue_shutdown(g_queue_ptr);
    }

    pthread_join(g_audio_thread, NULL);

#ifdef HAS_ALSA
    if (g_alsa_pcm) {
        snd_pcm_drain(g_alsa_pcm);
        snd_pcm_close(g_alsa_pcm);
        g_alsa_pcm = NULL;
    }
#endif

    if (g_pipe_file) {
        pclose(g_pipe_file);
        g_pipe_file = NULL;
    }
}

void sound_engine_play_sound(sound_type_t type) {
    if (g_config.no_audio || type == SOUND_NONE) return;
    int16_t pcm_buf[4096];
    int samples = synthesize_waveform(type, pcm_buf, 4096);
    play_pcm_buffer(pcm_buf, samples);
}
