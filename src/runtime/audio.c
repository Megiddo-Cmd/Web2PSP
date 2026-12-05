#include "audio.h"
#include "audio_codecs.h"

#include <math.h>
#include <pspaudio.h>
#include <string.h>

#define AUDIO_RATE 44100U
#define AUDIO_CHUNK_FRAMES 1024
#define AUDIO_VOLUME_MAX 0x8000
#define AUDIO_INPUT_MAX 65472U
#define AUDIO_TAU 6.28318530717958647692

static int g_initialized;
static int g_input_initialized;
static int g_channel = -1;
static int g_volume = AUDIO_VOLUME_MAX;
static int g_reserved_format = -1;

typedef struct {
    const unsigned char *data;
    size_t data_size;
    uint16_t channels;
    uint16_t bits_per_sample;
    uint32_t sample_rate;
    uint16_t block_align;
    int have_format;
    int have_data;
} WavInfo;

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int tag_is(const unsigned char *p, const char *tag)
{
    return p[0] == (unsigned char)tag[0] && p[1] == (unsigned char)tag[1] &&
           p[2] == (unsigned char)tag[2] && p[3] == (unsigned char)tag[3];
}

static int parse_wav(const void *input, size_t length, WavInfo *wav)
{
    const unsigned char *bytes = (const unsigned char *)input;
    size_t riff_end, offset;
    if (!bytes || !wav || length < 12 || !tag_is(bytes, "RIFF") || !tag_is(bytes + 8, "WAVE"))
        return -1;
    {
        uint32_t riff_size = read_le32(bytes + 4);
        if (riff_size < 4 || (uint64_t)riff_size + 8U > (uint64_t)length) return -1;
        riff_end = (size_t)riff_size + 8U;
    }
    memset(wav, 0, sizeof(*wav));
    offset = 12;
    while (offset < riff_end) {
        uint32_t size32;
        size_t chunk_size, chunk_data, padded_size;
        if (riff_end - offset < 8) return -1;
        size32 = read_le32(bytes + offset + 4);
        chunk_size = (size_t)size32;
        chunk_data = offset + 8;
        if (chunk_size > riff_end - chunk_data) return -1;
        padded_size = chunk_size + (chunk_size & 1U);
        if (padded_size > riff_end - chunk_data) return -1;
        if (tag_is(bytes + offset, "fmt ")) {
            uint16_t format, channels, align, bits, expected_align;
            uint32_t rate, byte_rate;
            uint64_t expected_byte_rate;
            if (chunk_size < 16) return -1;
            format = read_le16(bytes + chunk_data);
            channels = read_le16(bytes + chunk_data + 2);
            rate = read_le32(bytes + chunk_data + 4);
            byte_rate = read_le32(bytes + chunk_data + 8);
            align = read_le16(bytes + chunk_data + 12);
            bits = read_le16(bytes + chunk_data + 14);
            if (format != 1 || (channels != 1 && channels != 2) ||
                (bits != 8 && bits != 16) || rate < 8000 || rate > 48000) return -1;
            expected_align = (uint16_t)(channels * (bits / 8));
            expected_byte_rate = (uint64_t)rate * expected_align;
            if (align != expected_align || expected_byte_rate > UINT32_MAX ||
                byte_rate != (uint32_t)expected_byte_rate) return -1;
            wav->channels = channels;
            wav->sample_rate = rate;
            wav->bits_per_sample = bits;
            wav->block_align = align;
            wav->have_format = 1;
        } else if (tag_is(bytes + offset, "data")) {
            wav->data = bytes + chunk_data;
            wav->data_size = chunk_size;
            wav->have_data = 1;
        }
        offset = chunk_data + padded_size;
    }
    if (offset != riff_end || !wav->have_format || !wav->have_data || !wav->block_align ||
        wav->data_size % wav->block_align) return -1;
    return 0;
}

int audio_init(void)
{
    if (!g_initialized) {
        g_initialized = 1;
        g_channel = -1;
        g_reserved_format = -1;
    }
    return 0;
}

void audio_shutdown(void)
{
    if (g_channel >= 0) sceAudioChRelease(g_channel);
    g_channel = -1;
    g_reserved_format = -1;
    g_initialized = 0;
    /* PSPSDK exposes no matching audio-input shutdown call. */
}

void audio_set_volume(int volume)
{
    if (volume < 0) volume = 0;
    if (volume > AUDIO_VOLUME_MAX) volume = AUDIO_VOLUME_MAX;
    g_volume = volume;
}

static int reserve_output(int channels)
{
    int format = channels == 1 ? PSP_AUDIO_FORMAT_MONO : PSP_AUDIO_FORMAT_STEREO;
    int channel;
    if (g_channel >= 0 && g_reserved_format == format) return 0;
    if (g_channel >= 0) {
        sceAudioChRelease(g_channel);
        g_channel = -1;
        g_reserved_format = -1;
    }
    channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, AUDIO_CHUNK_FRAMES, format);
    if (channel < 0) return -1;
    g_channel = channel;
    g_reserved_format = format;
    return 0;
}

static int16_t wav_sample(const WavInfo *wav, size_t frame, unsigned channel)
{
    const unsigned char *p = wav->data + frame * wav->block_align + channel * (wav->bits_per_sample / 8);
    if (wav->bits_per_sample == 8) return (int16_t)(((int)p[0] - 128) * 256);
    return (int16_t)read_le16(p);
}

static int output_wav_resampled(const WavInfo *wav)
{
    int16_t out[AUDIO_CHUNK_FRAMES * 2] __attribute__((aligned(64)));
    uint64_t source_frames = wav->data_size / wav->block_align;
    uint64_t out_frames, done = 0;
    if (!source_frames) return 0;
    if (reserve_output(wav->channels) < 0) return -1;
    out_frames = (source_frames * AUDIO_RATE + wav->sample_rate - 1) / wav->sample_rate;
    while (done < out_frames) {
        size_t frames = (size_t)(out_frames - done);
        if (frames > AUDIO_CHUNK_FRAMES) frames = AUDIO_CHUNK_FRAMES;
        for (size_t i = 0; i < frames; ++i) {
            uint64_t numerator = (done + i) * wav->sample_rate;
            uint64_t index = numerator / AUDIO_RATE;
            unsigned fraction = (unsigned)(numerator % AUDIO_RATE);
            uint64_t next = index + 1 < source_frames ? index + 1 : index;
            for (unsigned ch = 0; ch < wav->channels; ++ch) {
                int32_t a = wav_sample(wav, (size_t)index, ch);
                int32_t b = wav_sample(wav, (size_t)next, ch);
                out[i * wav->channels + ch] = (int16_t)(a + ((int64_t)(b - a) * fraction) / AUDIO_RATE);
            }
        }
        if (frames < AUDIO_CHUNK_FRAMES)
            memset(out + frames * wav->channels, 0,
                   (AUDIO_CHUNK_FRAMES - frames) * wav->channels * sizeof(out[0]));
        if (sceAudioOutputBlocking(g_channel, g_volume, out) < 0) return -1;
        done += frames;
    }
    return 0;
}

static int output_pcm_resampled(const AudioDecodedPcm *pcm)
{
    int16_t out[AUDIO_CHUNK_FRAMES * 2] __attribute__((aligned(64)));
    uint64_t out_frames, done = 0;
    if (!pcm || !pcm->samples || !pcm->frames ||
        (pcm->channels != 1 && pcm->channels != 2) || pcm->sample_rate < 8000 || pcm->sample_rate > 48000)
        return -1;
    if (reserve_output((int)pcm->channels) < 0) return -1;
    out_frames = ((uint64_t)pcm->frames * AUDIO_RATE + pcm->sample_rate - 1) / pcm->sample_rate;
    while (done < out_frames) {
        size_t frames = (size_t)(out_frames - done);
        if (frames > AUDIO_CHUNK_FRAMES) frames = AUDIO_CHUNK_FRAMES;
        for (size_t i = 0; i < frames; ++i) {
            uint64_t numerator = (done + i) * pcm->sample_rate;
            uint64_t index = numerator / AUDIO_RATE;
            unsigned fraction = (unsigned)(numerator % AUDIO_RATE);
            uint64_t next = index + 1 < pcm->frames ? index + 1 : index;
            for (unsigned ch = 0; ch < pcm->channels; ++ch) {
                int32_t a = pcm->samples[(size_t)index * pcm->channels + ch];
                int32_t b = pcm->samples[(size_t)next * pcm->channels + ch];
                out[i * pcm->channels + ch] = (int16_t)(a + ((int64_t)(b - a) * fraction) / AUDIO_RATE);
            }
        }
        if (frames < AUDIO_CHUNK_FRAMES)
            memset(out + frames * pcm->channels, 0,
                   (AUDIO_CHUNK_FRAMES - frames) * pcm->channels * sizeof(out[0]));
        if (sceAudioOutputBlocking(g_channel, g_volume, out) < 0) return -1;
        done += frames;
    }
    return 0;
}

int audio_play_wav(const void *bytes, size_t length)
{
    WavInfo wav;
    if (!g_initialized && audio_init() < 0) return -1;
    if (parse_wav(bytes, length, &wav) < 0) return -1;
    return output_wav_resampled(&wav);
}

int audio_play_encoded(const void *input, size_t length)
{
    const uint8_t *bytes = (const uint8_t *)input;
    AudioDecodedPcm pcm = {0};
    int decoded;
    if (!bytes || !length) return -1;
    if (length >= 12 && !memcmp(bytes, "RIFF", 4) && !memcmp(bytes + 8, "WAVE", 4))
        return audio_play_wav(input, length);
    if (length >= 4 && !memcmp(bytes, "OggS", 4))
        decoded = audio_decode_ogg_vorbis(bytes, length, &pcm);
    else if ((length >= 3 && !memcmp(bytes, "ID3", 3)) ||
             (length >= 2 && bytes[0] == 0xff && (bytes[1] & 0xe0) == 0xe0))
        decoded = audio_decode_mp3(bytes, length, &pcm);
    else
        return -1;
    if (decoded < 0) return -1;
    decoded = output_pcm_resampled(&pcm);
    audio_decoded_pcm_free(&pcm);
    return decoded;
}

int audio_play_oscillator(double frequency_hz, unsigned duration_ms, int waveform,
                          float gain_start, float gain_end)
{
    int16_t samples[AUDIO_CHUNK_FRAMES] __attribute__((aligned(64)));
    uint64_t total_frames, done = 0;
    double phase = 0.0;
    if (!(frequency_hz >= 1.0 && frequency_hz <= 20000.0) || duration_ms == 0 || duration_ms > 5000 ||
        waveform < AUDIO_WAVE_SINE || waveform > AUDIO_WAVE_TRIANGLE) return -1;
    if (gain_start < 0.0f || gain_start > 1.0f || gain_end < 0.0f || gain_end > 1.0f) return -1;
    if (!g_initialized && audio_init() < 0) return -1;
    if (reserve_output(1) < 0) return -1;
    total_frames = (uint64_t)AUDIO_RATE * duration_ms / 1000U;
    while (done < total_frames) {
        size_t frames = (size_t)(total_frames - done);
        if (frames > AUDIO_CHUNK_FRAMES) frames = AUDIO_CHUNK_FRAMES;
        for (size_t i = 0; i < frames; ++i) {
            uint64_t absolute = done + i;
            double p = phase / AUDIO_TAU;
            double value, gain = total_frames > 1 ? gain_start + (gain_end - gain_start) * ((double)absolute / (double)(total_frames - 1)) : gain_end;
            if (waveform == AUDIO_WAVE_SINE) value = sin(phase);
            else if (waveform == AUDIO_WAVE_SQUARE) value = p < 0.5 ? 1.0 : -1.0;
            else if (waveform == AUDIO_WAVE_SAWTOOTH) value = 2.0 * p - 1.0;
            else value = 1.0 - 4.0 * fabs(p - 0.5);
            samples[i] = (int16_t)(value * gain * 32767.0);
            phase += AUDIO_TAU * frequency_hz / AUDIO_RATE;
            if (phase >= AUDIO_TAU) phase -= AUDIO_TAU;
        }
        if (frames < AUDIO_CHUNK_FRAMES)
            memset(samples + frames, 0, (AUDIO_CHUNK_FRAMES - frames) * sizeof(samples[0]));
        if (sceAudioOutputBlocking(g_channel, g_volume, samples) < 0) return -1;
        done += frames;
    }
    return 0;
}

int audio_play_tone(unsigned frequency_hz, unsigned duration_ms)
{
    if (frequency_hz < 30 || frequency_hz > 8000 || duration_ms == 0 || duration_ms > 1000)
        return -1;
    return audio_play_oscillator((double)frequency_hz, duration_ms, AUDIO_WAVE_SQUARE, 0.24f, 0.24f);
}

int audio_capture_mono(int16_t *samples, unsigned sample_count,
                       unsigned sample_rate, unsigned gain)
{
    int result;
    if (!samples || sample_count < 64 || sample_count > AUDIO_INPUT_MAX || (sample_count & 63U) != 0 ||
        (sample_rate != 11025 && sample_rate != 22050 && sample_rate != 44100) || gain > AUDIO_VOLUME_MAX)
        return -1;
    if (!g_input_initialized) {
        result = sceAudioInputInit(0, (int)gain, 0);
        if (result < 0) return -1;
        g_input_initialized = 1;
    }
    return sceAudioInputBlocking((int)sample_count, (int)sample_rate, samples) < 0 ? -1 : 0;
}

int audio_play_sfx(const void *bytes, size_t length)
{
    return audio_play_wav(bytes, length);
}
