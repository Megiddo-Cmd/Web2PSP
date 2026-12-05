#ifndef TEST_PSPAUDIO_H
#define TEST_PSPAUDIO_H
#define PSP_AUDIO_FORMAT_MONO 0x10
#define PSP_AUDIO_FORMAT_STEREO 0x20
#define PSP_AUDIO_NEXT_CHANNEL -1
int sceAudioChReserve(int channel,int samplecount,int format);
int sceAudioChRelease(int channel);
int sceAudioOutputBlocking(int channel,int volume,void *buffer);
int sceAudioInputInit(int unknown,int gain,int mode);
int sceAudioInputBlocking(int samplecount,int samplerate,void *buffer);
#endif
