#define _POSIX_C_SOURCE 200809L
#include <alsa/asoundlib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s hw:CARD,DEVICE\n", argv[0]);
        return 2;
    }

    const unsigned rate = 48000;
    const unsigned window = rate / 4;
    const unsigned duration = 4;
    snd_pcm_t *capture = NULL;
    int rc = snd_pcm_open(&capture, argv[1], SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
    if (rc >= 0) {
        rc = snd_pcm_set_params(capture, SND_PCM_FORMAT_S16_LE,
                                SND_PCM_ACCESS_RW_INTERLEAVED, 2, rate, 0, 40000);
    }
    if (rc >= 0)
        rc = snd_pcm_start(capture);
    if (rc < 0) {
        fprintf(stderr, "Opening stereo capture on %s: %s\n", argv[1], snd_strerror(rc));
        if (capture)
            snd_pcm_close(capture);
        return 1;
    }

    unsigned received = 0, peak[2] = {0, 0};
    while (received < duration * rate) {
        int16_t samples[512][2];
        unsigned remaining = window - received % window;
        rc = snd_pcm_wait(capture, 1000);
        if (rc <= 0) {
            if (!rc)
                rc = -ETIMEDOUT;
            break;
        }
        rc = snd_pcm_readi(capture, samples, remaining < 512 ? remaining : 512);
        if (rc == -EAGAIN)
            continue;
        if (rc < 0)
            break;
        for (int frame = 0; frame < rc; ++frame) {
            for (unsigned channel = 0; channel < 2; ++channel) {
                unsigned level = abs((int)samples[frame][channel]);
                if (level > peak[channel])
                    peak[channel] = level;
            }
        }
        received += rc;
        if (received % window == 0) {
            printf("%5u ms  left %5u  right %5u\n", received * 1000 / rate, peak[0], peak[1]);
            fflush(stdout);
            peak[0] = peak[1] = 0;
        }
    }
    snd_pcm_close(capture);
    if (rc < 0) {
        fprintf(stderr, "Reading stereo capture: %s\n", snd_strerror(rc));
        return 1;
    }
    return 0;
}
