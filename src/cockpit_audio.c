#define _POSIX_C_SOURCE 200809L
#include "cockpit_audio.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static void delay(void)
{
    const struct timespec interval = {0, 9000000L};
    nanosleep(&interval, NULL);
}

static pid_t player(int *output)
{
    int pipe_fd[2];
    if (pipe(pipe_fd) != 0) return -1;
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) {
        close(pipe_fd[0]); close(pipe_fd[1]); return -1;
    }
    int err = posix_spawn_file_actions_adddup2(&actions, pipe_fd[0], STDIN_FILENO);
    if (!err) err = posix_spawn_file_actions_addclose(&actions, pipe_fd[1]);
    if (!err) err = posix_spawn_file_actions_addclose(&actions, pipe_fd[0]);
    char *const args[] = {"aplay", "-q", "-t", "raw", "-f", "S16_LE", "-r", "16000", "-c", "1", NULL};
    pid_t pid = -1;
    if (!err) err = posix_spawnp(&pid, args[0], &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipe_fd[0]);
    if (err || fcntl(pipe_fd[1], F_SETFL, O_NONBLOCK) == -1) {
        close(pipe_fd[1]);
        if (!err) { kill(pid, SIGTERM); waitpid(pid, NULL, 0); }
        return -1;
    }
    *output = pipe_fd[1];
    return pid;
}

static void close_player(pid_t *pid, int *output)
{
    if (*output >= 0) close(*output);
    if (*pid > 0) {
        pid_t reaped = 0;
        for (unsigned attempt = 0; attempt < 90; ++attempt) {
            reaped = waitpid(*pid, NULL, WNOHANG);
            if (reaped != 0 && (reaped > 0 || errno != EINTR)) break;
            delay();
        }
        if (reaped == 0 || (reaped < 0 && errno == EINTR)) {
            kill(*pid, SIGKILL);
            while (waitpid(*pid, NULL, 0) < 0 && errno == EINTR) {}
        }
    }
    *output = -1;
    *pid = -1;
}

static void construct(int16_t *pcm, unsigned count, unsigned sample, unsigned track, unsigned volume)
{
    static const float roots[] = {55.0f, 65.41f, 48.99f};
    static const float scale[] = {1.0f, 1.125f, 1.3348f, 1.4983f, 1.6818f, 1.4983f, 1.3348f, 1.125f};
    for (unsigned i = 0; i < count; ++i) {
        unsigned tick = sample + i;
        unsigned beat_samples = track == 1 ? 6400u : track == 2 ? 8800u : 7600u;
        unsigned beat = tick / beat_samples;
        float local = (float)(tick % beat_samples) / beat_samples;
        float time = (float)tick / 16000.0f;
        float root = roots[track];
        float tone = sinf(6.2831853f * time * root) * (0.12f + 0.08f * (1 - local));
        float lead = sinf(6.2831853f * time * root * 4 * scale[beat % 8]);
        float ramp = fminf(1.0f, local * 16) * (1 - local) * (1 - local);
        float pad = sinf(6.2831853f * time * root * 2.004f) * 0.06f;
        pcm[i] = (int16_t)((tone + lead * ramp * 0.12f + pad) * (140.0f * volume));
    }
}

static void *run_audio(void *context)
{
    CockpitAudio *audio = context;
    unsigned active = ~0u, sample = 0;
    pid_t pid = -1;
    int output = -1;
    int16_t pcm[320];
    unsigned queued = 0, offset = 0;
    for (;;) {
        pthread_mutex_lock(&audio->lock);
        unsigned revision = audio->revision, track = audio->track, volume = audio->volume;
        unsigned playing = audio->playing, stopping = audio->stopping;
        float position = audio->position;
        pthread_mutex_unlock(&audio->lock);
        if (stopping) break;

        if (active != revision) {
            close_player(&pid, &output);
            active = revision;
            sample = (unsigned)(position * 16000);
            queued = offset = 0;
            if (playing) {
                pid = player(&output);
                if (pid < 0) fputs("Media: QNX aplay is unavailable\n", stderr);
            }
        }
        if (output < 0 || !playing || sample >= 36u * 16000u) { delay(); continue; }
        if (queued == offset) {
            construct(pcm, sizeof(pcm) / sizeof(*pcm), sample, track, volume);
            offset = 0;
            queued = sizeof(pcm);
            sample += sizeof(pcm) / sizeof(*pcm);
        }
        ssize_t written = write(output, (const char *)pcm + offset, queued - offset);
        if (written > 0) offset += (unsigned)written;
        else if (written < 0 && errno != EAGAIN && errno != EINTR) {
            perror("Media audio stream");
            close_player(&pid, &output);
        }
        else delay();
    }
    close_player(&pid, &output);
    return NULL;
}

void cx_audio_start(CockpitAudio *audio)
{
    *audio = (CockpitAudio){0};
    signal(SIGPIPE, SIG_IGN);
    if (pthread_mutex_init(&audio->lock, NULL) != 0) return;
    if (pthread_create(&audio->thread, NULL, run_audio, audio) == 0) audio->started = 1;
    else pthread_mutex_destroy(&audio->lock);
}

void cx_audio_update(CockpitAudio *audio, const CockpitSuite *ui)
{
    if (!audio->started) return;
    pthread_mutex_lock(&audio->lock);
    audio->revision = ui->media_revision;
    audio->track = ui->track;
    audio->volume = ui->profiles[ui->profile].volume;
    audio->playing = ui->playing;
    audio->position = ui->media_pos;
    pthread_mutex_unlock(&audio->lock);
}

void cx_audio_stop(CockpitAudio *audio)
{
    if (!audio->started) return;
    pthread_mutex_lock(&audio->lock);
    audio->stopping = 1;
    pthread_mutex_unlock(&audio->lock);
    pthread_join(audio->thread, NULL);
    pthread_mutex_destroy(&audio->lock);
}
