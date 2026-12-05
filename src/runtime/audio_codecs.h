#ifndef WEB2PSP_AUDIO_CODECS_H
#define WEB2PSP_AUDIO_CODECS_H

#include <stddef.h>
#include <stdint.h>

typedef struct AudioDecodedPcm {
    int16_t *samples; /* interleaved signed 16-bit PCM */
    size_t frames;
    unsigned channels;
    unsigned sample_rate;
} AudioDecodedPcm;

/* Decoders return 0 on success, negative on malformed/unsupported/oversized input. */
int audio_decode_mp3(const uint8_t *bytes, size_t length, AudioDecodedPcm *out);
int audio_decode_ogg_vorbis(const uint8_t *bytes, size_t length, AudioDecodedPcm *out);
void audio_decoded_pcm_free(AudioDecodedPcm *pcm);

#endif
