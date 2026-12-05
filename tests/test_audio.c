#include "audio.h"
#include <pspaudio.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int outputs, reserves, releases, last_volume, last_format;
static int input_inits, input_reads, input_init_fails, input_read_fails;
static int16_t captured[2048];
int sceAudioChReserve(int ch, int n, int fmt) {
    (void)ch; assert(n == 1024); reserves++; last_format = fmt; return 3;
}
int sceAudioChRelease(int ch) { (void)ch; releases++; return 0; }
int sceAudioOutputBlocking(int ch, int volume, void *buf) {
    (void)ch; assert(buf); outputs++; last_volume = volume;
    memcpy(captured, buf, sizeof(captured)); return 0;
}
int sceAudioInputInit(int unknown, int gain, int mode) {
    (void)unknown; (void)gain; (void)mode; input_inits++;
    return input_init_fails ? -1 : 0;
}
int sceAudioInputBlocking(int samplecount, int samplerate, void *buf) {
    int16_t *dst = (int16_t *)buf;
    assert(samplecount >= 64 && samplecount <= 65472 && (samplecount & 63) == 0);
    assert(samplerate == 11025 || samplerate == 22050 || samplerate == 44100);
    input_reads++;
    if (input_read_fails) return -1;
    for (int i = 0; i < samplecount; ++i) dst[i] = (int16_t)(i - samplecount / 2);
    return 0;
}
static void le16(uint8_t *p, unsigned x) { p[0]=(uint8_t)x; p[1]=(uint8_t)(x>>8); }
static void le32(uint8_t *p, unsigned x) { p[0]=(uint8_t)x; p[1]=(uint8_t)(x>>8); p[2]=(uint8_t)(x>>16); p[3]=(uint8_t)(x>>24); }
static size_t make_wav(uint8_t *b, unsigned channels, unsigned bits, unsigned rate,
                       const uint8_t *samples, size_t sample_bytes) {
    unsigned align = channels * bits / 8;
    size_t total = 44 + sample_bytes + (sample_bytes & 1U);
    memset(b, 0, total);
    memcpy(b, "RIFF", 4); le32(b+4, (unsigned)(total-8)); memcpy(b+8, "WAVEfmt ", 8);
    le32(b+16, 16); le16(b+20, 1); le16(b+22, channels); le32(b+24, rate);
    le32(b+28, rate*align); le16(b+32, align); le16(b+34, bits);
    memcpy(b+36, "data", 4); le32(b+40, (unsigned)sample_bytes);
    memcpy(b+44, samples, sample_bytes);
    return total;
}
static size_t load_fixture(const char *path, uint8_t **out) {
    FILE *f = fopen(path, "rb"); long n; uint8_t *p;
    assert(f); assert(fseek(f, 0, SEEK_END) == 0); n = ftell(f); assert(n > 0);
    assert(fseek(f, 0, SEEK_SET) == 0); p = (uint8_t *)malloc((size_t)n); assert(p);
    assert(fread(p, 1, (size_t)n, f) == (size_t)n); fclose(f); *out = p; return (size_t)n;
}
int main(void) {
    uint8_t b[128]; size_t n; int prior_outputs; uint8_t *encoded; size_t encoded_size;
    static const uint8_t mono8[] = {0,128,255,64};
    static const uint8_t stereo8[] = {0,255,128,128};
    static const uint8_t mono16[] = {0x00,0x80,0xff,0x7f,0x00,0x00,0x01,0x80};
    static const uint8_t stereo16[] = {0xff,0xff,0xd2,0x04,0x00,0x80,0xff,0x7f};

    assert(audio_init() == 0); audio_set_volume(0x4000);
    n=make_wav(b,1,8,44100,mono8,sizeof(mono8));
    assert(audio_play_wav(b,n)==0 && outputs==1 && reserves==1 && last_volume==0x4000);
    assert(captured[0]==-32768 && captured[1]==0 && captured[2]==32512 && captured[3]==-16384);

    n=make_wav(b,2,8,44100,stereo8,sizeof(stereo8));
    assert(audio_play_wav(b,n)==0 && outputs==2 && reserves==2 && releases==1);
    assert(captured[0]==-32768 && captured[1]==32512 && captured[2]==0 && captured[3]==0);

    n=make_wav(b,1,16,44100,mono16,sizeof(mono16));
    assert(audio_play_wav(b,n)==0 && outputs==3 && reserves==3 && releases==2);
    assert(captured[0]==INT16_MIN && captured[1]==INT16_MAX && captured[2]==0 && captured[3]==(int16_t)0x8001);

    n=make_wav(b,2,16,44100,stereo16,sizeof(stereo16));
    assert(audio_play_wav(b,n)==0 && outputs==4 && reserves==4 && releases==3);
    assert(captured[0]==-1 && captured[1]==1234 && captured[2]==INT16_MIN && captured[3]==INT16_MAX);

    n=make_wav(b,1,8,22050,mono8,sizeof(mono8));
    assert(audio_play_wav(b,n)==0 && outputs==5); /* linear 2x resampling */
    assert(captured[0]==-32768 && captured[2]==0 && captured[4]==32512 && captured[6]==-16384);
    assert(audio_play_wav(b,30)<0 && outputs==5);
    n=make_wav(b,2,16,44100,mono16,3);
    assert(audio_play_wav(b,n)<0 && outputs==5);
    audio_set_volume(99999);
    n=make_wav(b,1,8,44100,mono8,sizeof(mono8));
    assert(audio_play_wav(b,n)==0 && last_volume==0x8000 && outputs==6);
    assert(audio_play_tone(440,5)==0 && outputs==7 && reserves==5 && last_format==PSP_AUDIO_FORMAT_MONO);
    assert(captured[0]>0 && captured[1]>0);
    assert(audio_play_tone(29,5)<0 && audio_play_tone(440,1001)<0 && outputs==7);
    assert(audio_play_oscillator(440.0,20,AUDIO_WAVE_SINE,0.5f,0.1f)==0 && outputs==8);
    assert(audio_play_oscillator(0,20,AUDIO_WAVE_SINE,1,1)<0);
    assert(audio_play_oscillator(440,10,AUDIO_WAVE_SQUARE,1,1)==0);
    assert(audio_play_oscillator(440,10,AUDIO_WAVE_SAWTOOTH,1,1)==0);
    assert(audio_play_oscillator(440,10,AUDIO_WAVE_TRIANGLE,1,1)==0);

    input_init_fails = 1;
    assert(audio_capture_mono(captured,128,22050,0x1000)<0 && input_inits==1 && input_reads==0);
    input_init_fails = 0;
    assert(audio_capture_mono(captured,128,22050,0x1000)==0 && input_inits==2 && input_reads==1);
    assert(captured[0]==-64 && captured[64]==0);
    assert(audio_capture_mono(captured,127,22050,0)<0);
    assert(audio_capture_mono(captured,128,16000,0)<0);
    input_read_fails = 1;
    assert(audio_capture_mono(captured,128,44100,0)<0 && input_reads==2);

    prior_outputs=outputs;
    encoded_size=load_fixture("tests/fixtures/tone.mp3",&encoded);
    assert(audio_play_encoded(encoded,encoded_size)==0 && outputs>prior_outputs); free(encoded);
    prior_outputs=outputs;
    encoded_size=load_fixture("tests/fixtures/tone.ogg",&encoded);
    assert(audio_play_encoded(encoded,encoded_size)==0 && outputs>prior_outputs); free(encoded);
    assert(audio_play_encoded("not-a-codec",11)<0);

    audio_shutdown(); assert(releases==5);
    puts("audio adapter tests passed"); return 0;
}
