# Audio and display implementation references

## PSP microphone API

The current PSPSDK `pspaudio.h` declares `sceAudioInputInit`, `sceAudioInputBlocking`, asynchronous input, completion polling, and input-length APIs. Its header documents input rates of 44,100, 22,050, or 11,025 Hz. The runtime implementation uses the blocking mono PCM path and treats initialization/capture errors as unavailable input rather than assuming a microphone is present. [1]

PSP device/accessory support is not uniform. A PSP development forum thread discusses distinct microphone paths for Talkman, Go!Cam, and SOCOM microphones; the thread contains an unverified PSP-3000 built-in-microphone experiment and does not establish universal model support. Accordingly, this implementation reports capture failure to JavaScript and still requires testing on actual hardware and the intended microphone. [2]

## Compressed audio decoders

`minimp3` is a single-header MPEG Layer III decoder published under CC0. It supports frame-at-a-time decoding, which this project uses to bound the decoded PCM buffer. [3]

`stb_vorbis.c` is a public-domain Ogg Vorbis decoder with memory-backed pull decoding. The project repeatedly requests short interleaved PCM blocks and caps accumulated decoded PCM at 8 MiB. [4]

The PSPDEV package catalog also lists PSP-targeted `libmad`, `libogg`, and `libvorbis` packages. This project vendors portable decoders instead, so building the current runtime does not require installing those external packages. [5]

## References

[1]: https://raw.githubusercontent.com/pspdev/pspsdk/master/src/audio/pspaudio.h "PSPSDK audio API header"
[2]: https://forums.ps2dev.org/viewtopic.php?t=12291 "PSP 3000 In-Microphone as 3rd way of Audio Input"
[3]: https://github.com/lieff/minimp3 "minimp3 upstream repository"
[4]: https://github.com/nothings/stb/blob/master/stb_vorbis.c "stb_vorbis upstream source"
[5]: https://pspdev.github.io/psp-packages/ "PSPDEV third-party package index"
