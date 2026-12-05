#include "audio_codecs.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_DECODE_LIMIT (8u * 1024u * 1024u)
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#define get_bits minimp3_get_bits
#include "minimp3.h"
#undef get_bits
#define STB_VORBIS_NO_STDIO
#include "stb_vorbis.c"

typedef struct PcmBuilder {
    int16_t *data;
    size_t frames;
    size_t capacity_frames;
    unsigned channels;
    unsigned sample_rate;
} PcmBuilder;

static int pcm_append(PcmBuilder *b, const int16_t *samples, size_t frames,
                      unsigned channels, unsigned sample_rate)
{
    size_t needed, bytes;
    if (!frames) return 1;
    if ((channels != 1 && channels != 2) || sample_rate < 8000 || sample_rate > 48000)
        return 0;
    if (b->channels && (b->channels != channels || b->sample_rate != sample_rate))
        return 0;
    if (frames > SIZE_MAX - b->frames) return 0;
    needed = b->frames + frames;
    if (needed > AUDIO_DECODE_LIMIT / (channels * sizeof(int16_t))) return 0;
    if (needed > b->capacity_frames) {
        size_t capacity = b->capacity_frames ? b->capacity_frames : 2048;
        int16_t *grown;
        while (capacity < needed) {
            if (capacity > AUDIO_DECODE_LIMIT / (channels * sizeof(int16_t)) / 2) {
                capacity = AUDIO_DECODE_LIMIT / (channels * sizeof(int16_t));
                break;
            }
            capacity *= 2;
        }
        if (capacity < needed || capacity > SIZE_MAX / channels / sizeof(int16_t)) return 0;
        bytes = capacity * channels * sizeof(int16_t);
        grown = (int16_t *)realloc(b->data, bytes);
        if (!grown) return 0;
        b->data = grown;
        b->capacity_frames = capacity;
    }
    memcpy(b->data + b->frames * channels, samples,
           frames * channels * sizeof(int16_t));
    b->frames = needed;
    b->channels = channels;
    b->sample_rate = sample_rate;
    return 1;
}

static int finish_builder(PcmBuilder *b, AudioDecodedPcm *out)
{
    if (!b->data || !b->frames) {
        free(b->data);
        memset(out, 0, sizeof(*out));
        return -1;
    }
    out->samples = b->data;
    out->frames = b->frames;
    out->channels = b->channels;
    out->sample_rate = b->sample_rate;
    return 0;
}

int audio_decode_mp3(const uint8_t *bytes, size_t length, AudioDecodedPcm *out)
{
    mp3dec_t decoder;
    PcmBuilder builder = {0};
    size_t pos = 0;
    if (!bytes || !out || !length || length > INT_MAX) return -1;
    memset(out, 0, sizeof(*out));
    mp3dec_init(&decoder);
    while (pos < length) {
        mp3dec_frame_info_t info;
        mp3d_sample_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
        int remaining = (int)(length - pos);
        int samples = mp3dec_decode_frame(&decoder, bytes + pos, remaining, frame, &info);
        if (info.frame_bytes <= 0 || (size_t)info.frame_bytes > length - pos) break;
        pos += (size_t)info.frame_bytes;
        if (samples > 0) {
            if (info.channels < 1 || info.channels > 2 || info.hz < 8000 || info.hz > 48000 ||
                !pcm_append(&builder, frame, (size_t)samples, (unsigned)info.channels,
                            (unsigned)info.hz)) {
                free(builder.data);
                return -1;
            }
        }
    }
    if (finish_builder(&builder, out) < 0) return -1;
    return 0;
}

int audio_decode_ogg_vorbis(const uint8_t *bytes, size_t length, AudioDecodedPcm *out)
{
    stb_vorbis *decoder;
    stb_vorbis_info info;
    PcmBuilder builder = {0};
    short frame[4096];
    int error = 0;
    if (!bytes || !out || !length || length > INT_MAX) return -1;
    memset(out, 0, sizeof(*out));
    decoder = stb_vorbis_open_memory(bytes, (int)length, &error, NULL);
    if (!decoder) return -1;
    info = stb_vorbis_get_info(decoder);
    if ((info.channels != 1 && info.channels != 2) || info.sample_rate < 8000 ||
        info.sample_rate > 48000) {
        stb_vorbis_close(decoder);
        return -1;
    }
    for (;;) {
        int frames = stb_vorbis_get_samples_short_interleaved(
            decoder, info.channels, frame, (int)(sizeof(frame) / sizeof(frame[0])));
        if (frames <= 0) break;
        if (!pcm_append(&builder, (const int16_t *)frame, (size_t)frames,
                        (unsigned)info.channels, info.sample_rate)) {
            free(builder.data);
            stb_vorbis_close(decoder);
            return -1;
        }
    }
    stb_vorbis_close(decoder);
    if (finish_builder(&builder, out) < 0) return -1;
    return 0;
}

void audio_decoded_pcm_free(AudioDecodedPcm *pcm)
{
    if (!pcm) return;
    free(pcm->samples);
    memset(pcm, 0, sizeof(*pcm));
}
