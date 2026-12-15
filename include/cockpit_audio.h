#ifndef COCKPIT_AUDIO_H
#define COCKPIT_AUDIO_H

#include "cockpit_suite.h"
#include <pthread.h>

typedef struct {
    pthread_t thread;
    pthread_mutex_t lock;
    unsigned revision, track, volume, playing, stopping;
    float position;
    int started;
} CockpitAudio;

void cx_audio_start(CockpitAudio *audio);
void cx_audio_update(CockpitAudio *audio, const CockpitSuite *ui);
void cx_audio_stop(CockpitAudio *audio);

#endif
