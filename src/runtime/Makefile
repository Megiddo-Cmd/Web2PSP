TARGET = EBOOT
OBJS = main.o html.o layout.o render.o graphics.o graphics3d.o canvas2d.o canvas_text.o input.o audio.o audio_codecs.o storage.o bundle_fs.o page_loader.o js_runtime.o duktape.o project_bundle.o
main.o: input.h input_profile.h project_data.h storage.h project_bundle.h js_runtime.h page_loader.h
bundle_fs.o: project_bundle.h
page_loader.o: page_loader.h project_bundle.h
js_runtime.o: js_runtime.h project_bundle.h duktape.h duk_config.h canvas2d.h canvas_text.h graphics.h graphics3d.h input.h
audio.o: audio.h audio_codecs.h
audio_codecs.o: audio_codecs.h third_party/audio/minimp3.h third_party/audio/stb_vorbis.c
canvas2d.o: canvas2d.h graphics.h
graphics3d.o: graphics3d.h graphics.h
canvas_text.o: canvas_text.h graphics.h font_data.h
duktape.o: duktape.c duktape.h duk_config.h
project_bundle.o: project_bundle.S project.bundle.zip
INCDIR =
CFLAGS = -O2 -G0 -Wall -Wextra -std=c99 -Ithird_party/audio
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)
LIBS = -lpspgu -lpspaudio -lpspuser -lm
BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Web2PSP HTML Text
PSPSDK=$(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
