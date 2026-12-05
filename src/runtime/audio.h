#ifndef WEB2PSP_AUDIO_H
#define WEB2PSP_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize the adapter. Playback uses the PSP's native 44100 Hz output. */
int audio_init(void);
void audio_shutdown(void);

/* Volume is clamped to [0, 0x8000], the PSPSDK full-scale volume. */
void audio_set_volume(int volume);

/*
 * Parse and synchronously play a complete in-memory RIFF/WAVE file.
 * Supported: integer PCM, mono/stereo, 8- or 16-bit, 8000-48000 Hz.
 * Supported rates are linearly resampled to PSP output; malformed/truncated RIFF data is rejected.
 * The input buffer is never retained. Returns 0 on success, negative on error.
 */
int audio_play_wav(const void *bytes, size_t length);

/* Decode and synchronously play PCM WAV, MP3, or Ogg Vorbis from memory. */
int audio_play_encoded(const void *bytes, size_t length);

/* Generate a short mono square-wave tone (30–8000 Hz, 1–1000 ms). */
int audio_play_tone(unsigned frequency_hz, unsigned duration_ms);

enum { AUDIO_WAVE_SINE=0, AUDIO_WAVE_SQUARE=1, AUDIO_WAVE_SAWTOOTH=2, AUDIO_WAVE_TRIANGLE=3 };
int audio_play_oscillator(double frequency_hz, unsigned duration_ms, int waveform,
                          float gain_start, float gain_end);

/* Capture mono signed 16-bit PCM; supported PSP input rates: 11025/22050/44100 Hz. */
int audio_capture_mono(int16_t *samples, unsigned sample_count,
                       unsigned sample_rate, unsigned gain);

/* Convenience sound-effect entry point; currently accepts PCM RIFF/WAVE only. */
int audio_play_sfx(const void *bytes, size_t length);

/* Codec/input capability flags for the PSP runtime audio adapter. */
#define AUDIO_OGG_SUPPORTED 1
#define AUDIO_MP3_SUPPORTED 1
#define AUDIO_MICROPHONE_SUPPORTED 1
#define AUDIO_TONE_SUPPORTED 1

#ifdef __cplusplus
}
#endif

#endif
