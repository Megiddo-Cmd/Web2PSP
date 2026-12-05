#include "js_runtime.h"
#include "duktape.h"
#include "canvas2d.h"
#include "canvas_text.h"
#include "graphics.h"
#include "graphics3d.h"
#include "audio.h"
#include "storage.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RUNTIME_KEY "\xff" "web2psp.runtime"
#define JS_ERROR_CAP 256
#define SCRIPT_PATH_CAP 256
#define TIMER_CAP 24
#define LISTENER_CAP 32

typedef struct { int id,active; uint64_t due,interval; } JsTimer;
typedef struct { int active,id; char type[20]; } JsListener;

struct JsRuntime {
    duk_context *ctx;
    const ProjectBundle *bundle;
    char error[JS_ERROR_CAP];
    char canvas_id[64];
    int path_x[128], path_y[128], path_count;
    JsTimer timers[TIMER_CAP];
    JsListener listeners[LISTENER_CAP];
    int next_id,next_listener;
    char body_text[2048];
    int body_text_dirty;
    uint64_t now_ms;
    float *depth_buffer;
    float camera_x,camera_y,camera_z,camera_fov,camera_near,camera_far;
    int graphics3d_active;
};

static JsRuntime *runtime_from_ctx(duk_context *ctx) {
    JsRuntime *r;
    duk_push_heap_stash(ctx);
    duk_get_prop_string(ctx, -1, RUNTIME_KEY);
    r = (JsRuntime *)duk_get_pointer(ctx, -1);
    duk_pop_2(ctx);
    return r;
}

static duk_ret_t js_read_text(duk_context *ctx) {
    JsRuntime *r = runtime_from_ctx(ctx);
    const char *path = duk_require_string(ctx, 0);
    const uint8_t *data; size_t size;
    if (!project_bundle_find(r->bundle, path, &data, &size)) return duk_error(ctx, DUK_ERR_ERROR, "asset not found or unsupported ZIP member: %s", path);
    if (memchr(data, 0, size)) return duk_error(ctx, DUK_ERR_TYPE_ERROR, "asset is binary; use Web2PSP.readBytes");
    duk_push_lstring(ctx, (const char *)data, size);
    return 1;
}

static duk_ret_t js_read_bytes(duk_context *ctx) {
    JsRuntime *r = runtime_from_ctx(ctx);
    const char *path = duk_require_string(ctx, 0);
    const uint8_t *data; size_t size; void *out;
    if (!project_bundle_find(r->bundle, path, &data, &size)) return duk_error(ctx, DUK_ERR_ERROR, "asset not found or unsupported ZIP member: %s", path);
    out = duk_push_fixed_buffer(ctx, size);
    if (size) memcpy(out, data, size);
    duk_push_buffer_object(ctx, -1, 0, (duk_size_t)size, DUK_BUFOBJ_UINT8ARRAY);
    duk_remove(ctx, -2);
    return 1;
}

static const char *js_local_storage_string(duk_context *ctx, duk_idx_t index,
                                           duk_size_t *length) {
    const char *value = duk_to_lstring(ctx, index, length);
    return memchr(value, 0, *length) ? NULL : value;
}

static duk_ret_t js_local_storage_get(duk_context *ctx) {
    char value[STORAGE_VALUE_MAX + 1];
    duk_size_t length;
    const char *key = js_local_storage_string(ctx, 0, &length);
    StorageResult result;
    if (!key) return duk_error(ctx, DUK_ERR_TYPE_ERROR, "localStorage keys cannot contain U+0000");
    result = local_storage_get_item(key, value, sizeof(value));
    if (result == STORAGE_NOT_FOUND) { duk_push_null(ctx); return 1; }
    if (result != STORAGE_OK) return duk_error(ctx, DUK_ERR_ERROR, "localStorage.getItem failed (%d)", (int)result);
    duk_push_string(ctx, value);
    return 1;
}

static duk_ret_t js_local_storage_set(duk_context *ctx) {
    duk_size_t key_length, value_length;
    const char *key = js_local_storage_string(ctx, 0, &key_length);
    const char *value = js_local_storage_string(ctx, 1, &value_length);
    if (!key || !value) return duk_error(ctx, DUK_ERR_TYPE_ERROR, "localStorage strings cannot contain U+0000");
    StorageResult result = local_storage_set_item(key, value);
    if (result != STORAGE_OK) return duk_error(ctx, DUK_ERR_ERROR, "localStorage.setItem failed (%d)", (int)result);
    return 0;
}

static duk_ret_t js_local_storage_remove(duk_context *ctx) {
    duk_size_t length;
    const char *key = js_local_storage_string(ctx, 0, &length);
    if (!key) return duk_error(ctx, DUK_ERR_TYPE_ERROR, "localStorage keys cannot contain U+0000");
    StorageResult result = local_storage_remove_item(key);
    if (result != STORAGE_OK) return duk_error(ctx, DUK_ERR_ERROR, "localStorage.removeItem failed (%d)", (int)result);
    return 0;
}

static duk_ret_t js_local_storage_clear(duk_context *ctx) {
    StorageResult result = local_storage_clear();
    if (result != STORAGE_OK) return duk_error(ctx, DUK_ERR_ERROR, "localStorage.clear failed (%d)", (int)result);
    return 0;
}

static duk_ret_t js_local_storage_length(duk_context *ctx) {
    duk_push_number(ctx, (duk_double_t)local_storage_length());
    return 1;
}

static duk_ret_t js_local_storage_key(duk_context *ctx) {
    const char *key = local_storage_key(duk_to_uint(ctx, 0));
    if (key) duk_push_string(ctx, key); else duk_push_null(ctx);
    return 1;
}

static duk_ret_t js_asset_size(duk_context *ctx) {
    JsRuntime *r = runtime_from_ctx(ctx);
    const char *path = duk_require_string(ctx, 0);
    const uint8_t *data; size_t size;
    if (!project_bundle_find(r->bundle, path, &data, &size)) return duk_error(ctx, DUK_ERR_ERROR, "asset not found or unsupported ZIP member: %s", path);
    (void)data;
    duk_push_number(ctx, (duk_double_t)size);
    return 1;
}

static duk_ret_t js_play_wav(duk_context *ctx) {
    JsRuntime *r = runtime_from_ctx(ctx);
    const char *path = duk_require_string(ctx, 0);
    const uint8_t *data; size_t size;
    if (!project_bundle_find(r->bundle, path, &data, &size))
        return duk_error(ctx, DUK_ERR_ERROR, "WAV asset not found: %s", path);
    if (audio_play_wav(data, size) < 0)
        return duk_error(ctx, DUK_ERR_ERROR, "unsupported or invalid WAV asset: %s", path);
    return 0;
}

static duk_ret_t js_play_tone(duk_context *ctx) {
    double frequency = duk_require_number(ctx, 0);
    double duration_seconds = duk_require_number(ctx, 1);
    unsigned duration_ms;
    if (frequency < 30 || frequency > 8000 || duration_seconds <= 0 || duration_seconds > 1.0)
        return duk_error(ctx, DUK_ERR_RANGE_ERROR, "playTone expects 30-8000 Hz and 0-1 seconds");
    duration_ms = (unsigned)(duration_seconds * 1000.0 + 0.5);
    if (duration_ms == 0) duration_ms = 1;
    if (audio_play_tone((unsigned)(frequency + 0.5), duration_ms) < 0)
        return duk_error(ctx, DUK_ERR_ERROR, "native tone playback failed");
    return 0;
}

static duk_ret_t js_play_audio(duk_context *ctx) {
    JsRuntime *r=runtime_from_ctx(ctx);const char *path=duk_require_string(ctx,0);const uint8_t *data;size_t size;
    if(!project_bundle_find(r->bundle,path,&data,&size))return duk_error(ctx,DUK_ERR_ERROR,"audio asset not found: %s",path);
    if(audio_play_encoded(data,size)<0)return duk_error(ctx,DUK_ERR_ERROR,"unsupported, invalid, or oversized audio asset: %s",path);
    return 0;
}

static duk_ret_t js_capture_microphone(duk_context *ctx) {
    double seconds=duk_require_number(ctx,0);unsigned rate=duk_is_undefined(ctx,1)?11025U:(unsigned)duk_to_uint32(ctx,1);
    unsigned gain=duk_is_undefined(ctx,2)?0x1000U:(unsigned)duk_to_uint32(ctx,2),count,offset=0;void *buffer;
    if(!(seconds>0.0&&seconds<=2.0)||(rate!=11025&&rate!=22050&&rate!=44100)||gain>0x8000)
        return duk_error(ctx,DUK_ERR_RANGE_ERROR,"captureMicrophone expects 0-2 seconds, 11025/22050/44100 Hz, and gain <= 0x8000");
    count=(unsigned)(seconds*rate+0.5);count=(count+63U)&~63U;if(count<64)count=64;
    buffer=duk_push_fixed_buffer(ctx,(duk_size_t)count*sizeof(int16_t));
    while(offset<count){unsigned block=count-offset;if(block>65472U)block=65472U;if(audio_capture_mono((int16_t*)buffer+offset,block,rate,gain)<0){duk_pop(ctx);return duk_error(ctx,DUK_ERR_ERROR,"PSP microphone input is unavailable or capture failed");}offset+=block;}
    duk_push_buffer_object(ctx,-1,0,(duk_size_t)count*sizeof(int16_t),DUK_BUFOBJ_INT16ARRAY);duk_remove(ctx,-2);
    duk_push_uint(ctx,rate);duk_put_prop_string(ctx,-2,"sampleRate");duk_push_uint(ctx,count);duk_put_prop_string(ctx,-2,"sampleCount");
    return 1;
}

static duk_ret_t js_canvas_width_get(duk_context *ctx){duk_push_int(ctx,canvas2d_width());return 1;}
static duk_ret_t js_canvas_height_get(duk_context *ctx){duk_push_int(ctx,canvas2d_height());return 1;}
static duk_ret_t js_canvas_width_set(duk_context *ctx){int v=duk_to_int(ctx,0);if(v!=CANVAS2D_WIDTH)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"canvas width is fixed at 480");canvas2d_set_size(CANVAS2D_WIDTH,CANVAS2D_HEIGHT);return 0;}
static duk_ret_t js_canvas_height_set(duk_context *ctx){int v=duk_to_int(ctx,0);if(v!=CANVAS2D_HEIGHT)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"canvas height is fixed at 272");canvas2d_set_size(CANVAS2D_WIDTH,CANVAS2D_HEIGHT);return 0;}
static duk_ret_t js_set_screen_size(duk_context *ctx){int w=duk_to_int(ctx,0),h=duk_to_int(ctx,1);if(w!=CANVAS2D_WIDTH||h!=CANVAS2D_HEIGHT)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"screen size is fixed at 480x272");canvas2d_set_size(CANVAS2D_WIDTH,CANVAS2D_HEIGHT);return 0;}
static duk_ret_t js_get_screen_size(duk_context *ctx){duk_push_object(ctx);duk_push_int(ctx,canvas2d_width());duk_put_prop_string(ctx,-2,"width");duk_push_int(ctx,canvas2d_height());duk_put_prop_string(ctx,-2,"height");duk_push_int(ctx,CANVAS2D_WIDTH);duk_put_prop_string(ctx,-2,"physicalWidth");duk_push_int(ctx,CANVAS2D_HEIGHT);duk_put_prop_string(ctx,-2,"physicalHeight");return 1;}

static duk_ret_t js_audio_param_set(duk_context *ctx){double value=duk_require_number(ctx,0);duk_push_this(ctx);duk_push_number(ctx,value);duk_put_prop_string(ctx,-2,"value");duk_push_number(ctx,value);duk_put_prop_string(ctx,-2,"_startValue");duk_push_number(ctx,value);duk_put_prop_string(ctx,-2,"_endValue");duk_pop(ctx);return 0;}
static duk_ret_t js_audio_param_ramp(duk_context *ctx){double value=duk_require_number(ctx,0);if(value<=0)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"exponential gain target must be positive");duk_push_this(ctx);duk_push_number(ctx,value);duk_put_prop_string(ctx,-2,"_endValue");duk_pop(ctx);return 0;}
static duk_ret_t js_audio_connect(duk_context *ctx){duk_push_this(ctx);duk_dup(ctx,0);duk_put_prop_string(ctx,-2,"_connectedNode");duk_pop(ctx);duk_dup(ctx,0);return 1;}
static duk_ret_t js_audio_osc_start(duk_context *ctx);
static duk_ret_t js_audio_osc_stop(duk_context *ctx);
static duk_ret_t js_audio_create_gain(duk_context *ctx){duk_push_object(ctx);duk_push_object(ctx);duk_push_number(ctx,1.0);duk_put_prop_string(ctx,-2,"value");duk_push_number(ctx,1.0);duk_put_prop_string(ctx,-2,"_startValue");duk_push_number(ctx,1.0);duk_put_prop_string(ctx,-2,"_endValue");duk_push_c_function(ctx,js_audio_param_set,2);duk_put_prop_string(ctx,-2,"setValueAtTime");duk_push_c_function(ctx,js_audio_param_ramp,2);duk_put_prop_string(ctx,-2,"exponentialRampToValueAtTime");duk_put_prop_string(ctx,-2,"gain");duk_push_c_function(ctx,js_audio_connect,1);duk_put_prop_string(ctx,-2,"connect");return 1;}
static duk_ret_t js_audio_create_oscillator(duk_context *ctx){duk_push_object(ctx);duk_push_object(ctx);duk_push_number(ctx,440);duk_put_prop_string(ctx,-2,"value");duk_push_number(ctx,440);duk_put_prop_string(ctx,-2,"_startValue");duk_push_number(ctx,440);duk_put_prop_string(ctx,-2,"_endValue");duk_push_c_function(ctx,js_audio_param_set,2);duk_put_prop_string(ctx,-2,"setValueAtTime");duk_push_c_function(ctx,js_audio_param_ramp,2);duk_put_prop_string(ctx,-2,"exponentialRampToValueAtTime");duk_put_prop_string(ctx,-2,"frequency");duk_push_string(ctx,"sine");duk_put_prop_string(ctx,-2,"type");duk_push_c_function(ctx,js_audio_connect,1);duk_put_prop_string(ctx,-2,"connect");duk_push_c_function(ctx,js_audio_osc_start,1);duk_put_prop_string(ctx,-2,"start");duk_push_c_function(ctx,js_audio_osc_stop,1);duk_put_prop_string(ctx,-2,"stop");return 1;}
static duk_ret_t js_audio_resume(duk_context *ctx){duk_push_this(ctx);duk_push_string(ctx,"running");duk_put_prop_string(ctx,-2,"state");duk_pop(ctx);return 0;}
static duk_ret_t js_audio_osc_start(duk_context *ctx){double start=duk_is_number(ctx,0)?duk_get_number(ctx,0):0.0;if(start<0)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"negative oscillator start time");duk_push_this(ctx);duk_push_number(ctx,start);duk_put_prop_string(ctx,-2,"_startTime");duk_push_true(ctx);duk_put_prop_string(ctx,-2,"_started");duk_pop(ctx);return 0;}
static duk_ret_t js_audio_osc_stop(duk_context *ctx){double start=0.0,end;unsigned duration;int waveform=AUDIO_WAVE_SINE;float gain_start=1.0f,gain_end=1.0f;duk_idx_t osc;const char*type;duk_push_this(ctx);osc=duk_normalize_index(ctx,-1);duk_get_prop_string(ctx,osc,"_started");if(!duk_get_boolean(ctx,-1)){duk_pop_2(ctx);return duk_error(ctx,DUK_ERR_ERROR,"oscillator must be started before stop");}duk_pop(ctx);duk_get_prop_string(ctx,osc,"_startTime");start=duk_to_number(ctx,-1);duk_pop(ctx);end=duk_is_number(ctx,0)?duk_get_number(ctx,0):start+0.1;if(end<start||end-start>5.0){duk_pop(ctx);return duk_error(ctx,DUK_ERR_RANGE_ERROR,"oscillator duration must be 0-5 seconds");}duk_get_prop_string(ctx,osc,"frequency");duk_get_prop_string(ctx,-1,"value");double frequency=duk_to_number(ctx,-1);duk_pop_2(ctx);duk_get_prop_string(ctx,osc,"type");type=duk_safe_to_string(ctx,-1);if(!strcmp(type,"square"))waveform=AUDIO_WAVE_SQUARE;else if(!strcmp(type,"sawtooth"))waveform=AUDIO_WAVE_SAWTOOTH;else if(!strcmp(type,"triangle"))waveform=AUDIO_WAVE_TRIANGLE;else if(strcmp(type,"sine")){duk_pop_2(ctx);return duk_error(ctx,DUK_ERR_ERROR,"unsupported oscillator waveform");}duk_pop(ctx);duk_get_prop_string(ctx,osc,"_connectedNode");if(duk_is_object(ctx,-1)){duk_get_prop_string(ctx,-1,"gain");if(duk_is_object(ctx,-1)){duk_get_prop_string(ctx,-1,"_startValue");if(duk_is_number(ctx,-1))gain_start=(float)duk_get_number(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,-1,"_endValue");if(duk_is_number(ctx,-1))gain_end=(float)duk_get_number(ctx,-1);duk_pop(ctx);}}duk_pop_2(ctx);duk_pop(ctx);if(end==start)return 0;duration=(unsigned)((end-start)*1000.0+0.5);if(duration==0)duration=1;if(audio_play_oscillator(frequency,duration,waveform,gain_start,gain_end)<0)return duk_error(ctx,DUK_ERR_ERROR,"Web Audio oscillator playback failed");return 0;}
static duk_ret_t js_audio_context_ctor(duk_context *ctx){duk_push_this(ctx);duk_push_string(ctx,"running");duk_put_prop_string(ctx,-2,"state");duk_push_number(ctx,0);duk_put_prop_string(ctx,-2,"currentTime");duk_push_object(ctx);duk_put_prop_string(ctx,-2,"destination");duk_push_c_function(ctx,js_audio_create_oscillator,0);duk_put_prop_string(ctx,-2,"createOscillator");duk_push_c_function(ctx,js_audio_create_gain,0);duk_put_prop_string(ctx,-2,"createGain");duk_push_c_function(ctx,js_audio_resume,0);duk_put_prop_string(ctx,-2,"resume");duk_pop(ctx);return 0;}

static uint32_t css_color(const char *s) {
    unsigned r=0,g=0,b=0,a=255; size_t n;
    if (!s) return 0xff000000u;
    if (!strcmp(s,"red")) return 0xffff0000u;
    if (!strcmp(s,"green")) return 0xff008000u;
    if (!strcmp(s,"blue")) return 0xff0000ffu;
    if (!strcmp(s,"white")) return 0xffffffffu;
    if (!strcmp(s,"black")) return 0xff000000u;
    if (!strcmp(s,"transparent")) return 0;
    if (!strncmp(s,"rgba(",5) || !strncmp(s,"rgb(",4)) {
        const char *p=s+(s[3]=='a'?5:4); double values[4]={0,0,0,1}; int count=0;
        while (*p && *p!=')' && count<4) { char *q; while(*p==' '||*p=='\t')p++; values[count]=strtod(p,&q); if(q==p)break;p=q;while(*p==' '||*p=='\t')p++;if(*p=='%'){values[count]=values[count]*2.55;p++;}count++;if(*p==',')p++; }
        if(count>=3){r=(unsigned)(values[0]<0?0:values[0]>255?255:values[0]+0.5);g=(unsigned)(values[1]<0?0:values[1]>255?255:values[1]+0.5);b=(unsigned)(values[2]<0?0:values[2]>255?255:values[2]+0.5);if(count>3){double v=values[3];a=(unsigned)(v<0?0:v>1?255:v*255+0.5);}return(a<<24)|(r<<16)|(g<<8)|b;}
        return 0xff000000u;
    }
    if (*s!='#') return 0xff000000u;
    s++; n=strlen(s);
    if (n==3) { unsigned x,y,z; if(sscanf(s,"%1x%1x%1x",&x,&y,&z)!=3)return 0xff000000u;r=x*17;g=y*17;b=z*17; }
    else if(n==6 || n==8) { if(n==8){if(sscanf(s,"%2x%2x%2x%2x",&r,&g,&b,&a)!=4)return 0xff000000u;}else if(sscanf(s,"%2x%2x%2x",&r,&g,&b)!=3)return 0xff000000u; }
    else return 0xff000000u;
    return (a<<24)|(r<<16)|(g<<8)|b;
}
static int arg_int(duk_context *ctx, duk_idx_t i) { double v=duk_to_number(ctx,i); if(!(v==v))return 0;if(v>32767)v=32767;if(v< -32768)v=-32768;return (int)v; }
static float arg_float(duk_context *ctx, duk_idx_t i) { double v=duk_to_number(ctx,i);if(!(v==v))return 0;if(v>32767)v=32767;if(v< -32768)v=-32768;return(float)v; }
static unsigned context_line_width(duk_context*ctx){double v;duk_push_this(ctx);duk_get_prop_string(ctx,-1,"lineWidth");v=duk_to_number(ctx,-1);duk_pop_2(ctx);if(!(v>=1.0))return 1;if(v>256.0)return 256;return(unsigned)v;}
static uint32_t context_color(duk_context *ctx,const char *prop) { const char *s;uint32_t c;duk_push_this(ctx);duk_get_prop_string(ctx,-1,prop);s=duk_safe_to_string(ctx,-1);c=css_color(s);duk_pop_2(ctx);return c; }
static void context_fill_rect(duk_context *ctx, int x,int y,int w,int h) {
    GraphicsContext *g=canvas2d_context(); duk_idx_t style;
    duk_push_this(ctx);duk_get_prop_string(ctx,-1,"fillStyle");style=duk_normalize_index(ctx,-1);
    if(duk_is_object(ctx,style)) {
        double x0,y0,x1,y1;GraphicsGradientStop stops[16];size_t count=0;duk_uarridx_t n;
        duk_get_prop_string(ctx,style,"\xff" "web2psp.gradient");
        if(duk_get_int(ctx,-1)==1){duk_pop(ctx);
            duk_get_prop_string(ctx,style,"x0");x0=duk_to_number(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,style,"y0");y0=duk_to_number(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,style,"x1");x1=duk_to_number(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,style,"y1");y1=duk_to_number(ctx,-1);duk_pop(ctx);
            duk_get_prop_string(ctx,style,"stops");n=duk_get_length(ctx,-1);if(n>16)n=16;
            for(duk_uarridx_t i=0;i<n;i++){duk_get_prop_index(ctx,-1,i);duk_get_prop_string(ctx,-1,"offset");stops[count].offset=(float)duk_to_number(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,-1,"color");stops[count].color=(uint32_t)duk_get_uint(ctx,-1);duk_pop(ctx);duk_pop(ctx);count++;}duk_pop(ctx);
            for(size_t i=1;i<count;i++){GraphicsGradientStop v=stops[i];size_t j=i;while(j&&stops[j-1].offset>v.offset){stops[j]=stops[j-1];j--;}stops[j]=v;}
            graphics_fill_linear_gradient_rect(g,x,y,w,h,(float)x0,(float)y0,(float)x1,(float)y1,stops,count);
        }else{duk_pop(ctx);graphics_set_fill_color(g,0xff000000u);graphics_fill_rect(g,x,y,w,h);}
    } else { const char *s=duk_safe_to_string(ctx,style);graphics_set_fill_color(g,css_color(s));graphics_fill_rect(g,x,y,w,h); }
    duk_pop_2(ctx);
}
static duk_ret_t canvas_fill_rect(duk_context *ctx){context_fill_rect(ctx,arg_int(ctx,0),arg_int(ctx,1),arg_int(ctx,2),arg_int(ctx,3));return 0;}
static duk_ret_t canvas_clear_rect(duk_context *ctx){graphics_clear_rect(canvas2d_context(),arg_int(ctx,0),arg_int(ctx,1),arg_int(ctx,2),arg_int(ctx,3));return 0;}
static duk_ret_t canvas_stroke_rect(duk_context *ctx){graphics_set_stroke_color(canvas2d_context(),context_color(ctx,"strokeStyle"));graphics_set_line_width(canvas2d_context(),context_line_width(ctx));graphics_stroke_rect(canvas2d_context(),arg_int(ctx,0),arg_int(ctx,1),arg_int(ctx,2),arg_int(ctx,3));return 0;}
static duk_ret_t canvas_draw_image(duk_context *ctx);
static duk_ret_t canvas_begin_path(duk_context *ctx){runtime_from_ctx(ctx)->path_count=0;return 0;}
static void add_path_point(JsRuntime*r,float x,float y){if(r->path_count<128){r->path_x[r->path_count]=(int)(x>=0?x+0.5f:x-0.5f);r->path_y[r->path_count]=(int)(y>=0?y+0.5f:y-0.5f);r->path_count++;}}
static duk_ret_t canvas_move_to(duk_context *ctx){JsRuntime*r=runtime_from_ctx(ctx);add_path_point(r,arg_float(ctx,0),arg_float(ctx,1));return 0;}
static duk_ret_t canvas_path_point(duk_context *ctx){add_path_point(runtime_from_ctx(ctx),arg_float(ctx,0),arg_float(ctx,1));return 0;}
static duk_ret_t canvas_arc(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);float cx=arg_float(ctx,0),cy=arg_float(ctx,1),radius=arg_float(ctx,2),start=arg_float(ctx,3),end=arg_float(ctx,4);int ccw=duk_to_boolean(ctx,5);float tau=6.28318530718f,delta=end-start;int steps;if(radius<0)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"arc radius must be non-negative");if(ccw){while(delta< -tau)delta+=tau;while(delta>0)delta-=tau;}else{while(delta<0)delta+=tau;while(delta>tau)delta-=tau;}steps=(int)(fabsf(delta)*(radius>4.0f?radius/4.0f:2.0f));if(steps<1)steps=1;if(steps>96)steps=96;for(int i=0;i<=steps;i++){float a=start+delta*((float)i/steps);add_path_point(r,cx+cosf(a)*radius,cy+sinf(a)*radius);}return 0;}
static duk_ret_t canvas_ellipse(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);float cx=arg_float(ctx,0),cy=arg_float(ctx,1),rx=arg_float(ctx,2),ry=arg_float(ctx,3),rot=arg_float(ctx,4),start=arg_float(ctx,5),end=arg_float(ctx,6),tau=6.28318530718f,delta=end-start;int ccw=duk_to_boolean(ctx,7),steps;if(rx<0||ry<0)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"ellipse radii must be non-negative");if(ccw){while(delta< -tau)delta+=tau;while(delta>0)delta-=tau;}else{while(delta<0)delta+=tau;while(delta>tau)delta-=tau;}steps=(int)(fabsf(delta)*(rx>ry?rx:ry)/4.0f);if(steps<1)steps=1;if(steps>96)steps=96;for(int i=0;i<=steps;i++){float a=start+delta*((float)i/steps),u=rx*cosf(a),v=ry*sinf(a);add_path_point(r,cx+u*cosf(rot)-v*sinf(rot),cy+u*sinf(rot)+v*cosf(rot));}return 0;}
static duk_ret_t canvas_fill_path(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);if(r->path_count>=3){int xy[256];for(int i=0;i<r->path_count;i++){xy[i*2]=r->path_x[i];xy[i*2+1]=r->path_y[i];}graphics_set_fill_color(canvas2d_context(),context_color(ctx,"fillStyle"));graphics_fill_polygon(canvas2d_context(),xy,(size_t)r->path_count);}return 0;}
static duk_ret_t canvas_stroke_path(duk_context *ctx){JsRuntime*r=runtime_from_ctx(ctx);GraphicsContext*g=canvas2d_context();graphics_set_stroke_color(g,context_color(ctx,"strokeStyle"));graphics_set_line_width(g,context_line_width(ctx));for(int i=1;i<r->path_count;i++)graphics_draw_line(g,r->path_x[i-1],r->path_y[i-1],r->path_x[i],r->path_y[i]);return 0;}
static duk_ret_t canvas_add_color_stop(duk_context*ctx);
static duk_ret_t canvas_create_gradient(duk_context*ctx){duk_push_object(ctx);duk_push_int(ctx,1);duk_put_prop_string(ctx,-2,"\xff" "web2psp.gradient");duk_push_number(ctx,arg_float(ctx,0));duk_put_prop_string(ctx,-2,"x0");duk_push_number(ctx,arg_float(ctx,1));duk_put_prop_string(ctx,-2,"y0");duk_push_number(ctx,arg_float(ctx,2));duk_put_prop_string(ctx,-2,"x1");duk_push_number(ctx,arg_float(ctx,3));duk_put_prop_string(ctx,-2,"y1");duk_push_array(ctx);duk_put_prop_string(ctx,-2,"stops");duk_push_c_function(ctx,canvas_add_color_stop,2);duk_put_prop_string(ctx,-2,"addColorStop");return 1;}
static duk_ret_t canvas_add_color_stop(duk_context*ctx){double offset=duk_to_number(ctx,0);const char*s=duk_require_string(ctx,1);duk_push_this(ctx);duk_get_prop_string(ctx,-1,"stops");duk_idx_t arr=duk_normalize_index(ctx,-1);duk_uarridx_t n=duk_get_length(ctx,arr);if(!(offset>=0&&offset<=1))return duk_error(ctx,DUK_ERR_RANGE_ERROR,"gradient stop offset must be between 0 and 1");if(n>=16)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"gradient stop limit is 16");duk_push_object(ctx);duk_push_number(ctx,offset);duk_put_prop_string(ctx,-2,"offset");duk_push_uint(ctx,css_color(s));duk_put_prop_string(ctx,-2,"color");duk_put_prop_index(ctx,arr,n);return 0;}
static duk_ret_t canvas_fill_text(duk_context*ctx){const char*text=duk_safe_to_string(ctx,0);float x=arg_float(ctx,1),y=arg_float(ctx,2);int size=10,bold=0,align=0;const char*font;duk_push_this(ctx);duk_get_prop_string(ctx,-1,"font");font=duk_safe_to_string(ctx,-1);{const char*p=font;while(*p){if(*p>='0'&&*p<='9'){size=atoi(p);break;}p++;}}bold=strstr(font,"bold")!=NULL;duk_pop(ctx);duk_get_prop_string(ctx,-1,"textAlign");{const char*a=duk_safe_to_string(ctx,-1);if(!strcmp(a,"center"))align=1;else if(!strcmp(a,"right" )||!strcmp(a,"end"))align=2;}duk_pop(ctx);duk_pop(ctx);canvas_text_draw(canvas2d_context(),text,x,y,(unsigned)(size>0?size:10),context_color(ctx,"fillStyle"),align,bold);return 0;}
static duk_ret_t js_prevent_default(duk_context*ctx){duk_push_this(ctx);duk_push_true(ctx);duk_put_prop_string(ctx,-2,"defaultPrevented");duk_pop(ctx);return 0;}
static duk_ret_t canvas_get_context(duk_context *ctx);
static duk_ret_t document_get_element(duk_context *ctx)
{
    JsRuntime *r=runtime_from_ctx(ctx);const char *id=duk_get_string(ctx,0);
    if(id&&r->canvas_id[0]&&!strcmp(id,r->canvas_id)){
        duk_push_object(ctx);duk_push_c_function(ctx,canvas_get_context,1);duk_put_prop_string(ctx,-2,"getContext");
        duk_push_string(ctx,"width");duk_push_c_function(ctx,js_canvas_width_get,0);duk_push_c_function(ctx,js_canvas_width_set,1);duk_def_prop(ctx,-4,DUK_DEFPROP_HAVE_GETTER|DUK_DEFPROP_HAVE_SETTER);
        duk_push_string(ctx,"height");duk_push_c_function(ctx,js_canvas_height_get,0);duk_push_c_function(ctx,js_canvas_height_set,1);duk_def_prop(ctx,-4,DUK_DEFPROP_HAVE_GETTER|DUK_DEFPROP_HAVE_SETTER);
        return 1;
    }
    duk_push_null(ctx);return 1;
}
static duk_ret_t canvas_get_context(duk_context *ctx){const char*type=duk_get_string(ctx,0);if(type&&strcmp(type,"2d")){duk_push_null(ctx);return 1;}duk_push_object(ctx);duk_push_string(ctx,"#000000");duk_put_prop_string(ctx,-2,"fillStyle");duk_push_string(ctx,"#000000");duk_put_prop_string(ctx,-2,"strokeStyle");duk_push_string(ctx,"10px sans-serif");duk_put_prop_string(ctx,-2,"font");duk_push_string(ctx,"left");duk_put_prop_string(ctx,-2,"textAlign");duk_push_int(ctx,1);duk_put_prop_string(ctx,-2,"lineWidth");duk_push_c_function(ctx,canvas_fill_rect,4);duk_put_prop_string(ctx,-2,"fillRect");duk_push_c_function(ctx,canvas_clear_rect,4);duk_put_prop_string(ctx,-2,"clearRect");duk_push_c_function(ctx,canvas_stroke_rect,4);duk_put_prop_string(ctx,-2,"strokeRect");duk_push_c_function(ctx,canvas_draw_image,DUK_VARARGS);duk_put_prop_string(ctx,-2,"drawImage");duk_push_c_function(ctx,canvas_begin_path,0);duk_put_prop_string(ctx,-2,"beginPath");duk_push_c_function(ctx,canvas_move_to,2);duk_put_prop_string(ctx,-2,"moveTo");duk_push_c_function(ctx,canvas_path_point,2);duk_put_prop_string(ctx,-2,"lineTo");duk_push_c_function(ctx,canvas_arc,6);duk_put_prop_string(ctx,-2,"arc");duk_push_c_function(ctx,canvas_ellipse,8);duk_put_prop_string(ctx,-2,"ellipse");duk_push_c_function(ctx,canvas_fill_path,0);duk_put_prop_string(ctx,-2,"fill");duk_push_c_function(ctx,canvas_stroke_path,0);duk_put_prop_string(ctx,-2,"stroke");duk_push_c_function(ctx,canvas_create_gradient,4);duk_put_prop_string(ctx,-2,"createLinearGradient");duk_push_c_function(ctx,canvas_fill_text,3);duk_put_prop_string(ctx,-2,"fillText");return 1;}
static duk_ret_t js_load_bmp(duk_context *ctx)
{
    JsRuntime *r=runtime_from_ctx(ctx);const char *path=duk_require_string(ctx,0);const uint8_t *data;size_t size;int w=0,h=0;size_t cap=(size_t)512*512;void *buf;
    if(!project_bundle_find(r->bundle,path,&data,&size))return duk_error(ctx,DUK_ERR_ERROR,"BMP asset not found");
    buf=duk_push_fixed_buffer(ctx,cap*sizeof(uint32_t));
    if(!graphics_decode_bmp(data,size,(uint32_t*)buf,cap,&w,&h))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"unsupported BMP; expected uncompressed 24/32-bit image <=512x512");
    duk_push_buffer_object(ctx,-1,0,(duk_size_t)((size_t)w*h*sizeof(uint32_t)),DUK_BUFOBJ_UINT32ARRAY);duk_remove(ctx,-2);duk_push_object(ctx);
    duk_push_int(ctx,w);duk_put_prop_string(ctx,-2,"width");duk_push_int(ctx,h);duk_put_prop_string(ctx,-2,"height");duk_dup(ctx,-2);duk_put_prop_string(ctx,-2,"pixels");duk_remove(ctx,-2);return 1;
}
#define JS3D_MAX_VERTICES 128
#define JS3D_MAX_INDICES 384
typedef struct { float x,y,z,u,v,nx,ny,nz; } Js3DPoint;
static int js3d_read_array(duk_context *ctx,duk_idx_t idx,float *out,size_t capacity,size_t *count){duk_size_t n;if(!duk_is_array(ctx,idx))return 0;n=duk_get_length(ctx,idx);if((size_t)n>capacity)return 0;for(duk_uarridx_t i=0;i<n;i++){double v;duk_get_prop_index(ctx,idx,i);if(!duk_is_number(ctx,-1)){duk_pop(ctx);return 0;}v=duk_get_number(ctx,-1);duk_pop(ctx);if(!isfinite(v)||fabs(v)>1000000.0)return 0;out[i]=(float)v;}*count=(size_t)n;return 1;}
static int js3d_read_vec3(duk_context *ctx,duk_idx_t object,const char *key,float out[3],const float defaults[3]){float values[3];size_t n=0;object=duk_normalize_index(ctx,object);duk_get_prop_string(ctx,object,key);if(duk_is_undefined(ctx,-1)){duk_pop(ctx);memcpy(out,defaults,3*sizeof(float));return 1;}if(!js3d_read_array(ctx,-1,values,3,&n)||n!=3){duk_pop(ctx);return 0;}duk_pop(ctx);memcpy(out,values,3*sizeof(float));return 1;}
static int js3d_get_number(duk_context *ctx,duk_idx_t object,const char *key,float *value){object=duk_normalize_index(ctx,object);duk_get_prop_string(ctx,object,key);if(duk_is_undefined(ctx,-1)){duk_pop(ctx);return 0;}if(!duk_is_number(ctx,-1)||!isfinite(duk_get_number(ctx,-1))){duk_pop(ctx);return -1;}*value=(float)duk_get_number(ctx,-1);duk_pop(ctx);return 1;}
static int js3d_read_material(duk_context *ctx,duk_idx_t mesh,Graphics3DMaterial *m){const float default_light[3]={0,0,-1};int result;mesh=duk_normalize_index(ctx,mesh);m->color=0xffffffffu;m->light_color=0xffffffffu;m->shader=GRAPHICS3D_SHADER_UNLIT;m->ambient=0.2f;m->diffuse=0.8f;memcpy(m->light_direction,default_light,sizeof(default_light));duk_get_prop_string(ctx,mesh,"material");if(duk_is_undefined(ctx,-1)||duk_is_null(ctx,-1)){duk_pop(ctx);return 1;}if(!duk_is_object(ctx,-1)){duk_pop(ctx);return 0;}{duk_idx_t obj=duk_normalize_index(ctx,-1);duk_get_prop_string(ctx,obj,"shader");if(!duk_is_undefined(ctx,-1)){const char*s=duk_safe_to_string(ctx,-1);if(!strcmp(s,"unlit"))m->shader=GRAPHICS3D_SHADER_UNLIT;else if(!strcmp(s,"lambert"))m->shader=GRAPHICS3D_SHADER_LAMBERT;else if(!strcmp(s,"toon"))m->shader=GRAPHICS3D_SHADER_TOON;else{duk_pop_2(ctx);return 0;}}duk_pop(ctx);duk_get_prop_string(ctx,obj,"color");if(!duk_is_undefined(ctx,-1))m->color=css_color(duk_safe_to_string(ctx,-1));duk_pop(ctx);duk_get_prop_string(ctx,obj,"lightColor");if(!duk_is_undefined(ctx,-1))m->light_color=css_color(duk_safe_to_string(ctx,-1));duk_pop(ctx);result=js3d_get_number(ctx,obj,"ambient",&m->ambient);if(result<0){duk_pop(ctx);return 0;}result=js3d_get_number(ctx,obj,"diffuse",&m->diffuse);if(result<0){duk_pop(ctx);return 0;}if(!js3d_read_vec3(ctx,obj,"lightDirection",m->light_direction,default_light)){duk_pop(ctx);return 0;}duk_pop(ctx);}return m->ambient>=0.0f&&m->ambient<=1.0f&&m->diffuse>=0.0f&&m->diffuse<=1.0f;}
static duk_ret_t js_begin_3d(duk_context *ctx){JsRuntime*r=runtime_from_ctx(ctx);float fov=60.0f,near_plane=0.1f,far_plane=100.0f,camera[3]={0,0,0};uint32_t clear=0;if(duk_is_object(ctx,0)){int got;got=js3d_get_number(ctx,0,"fov",&fov);if(got<0)return duk_error(ctx,DUK_ERR_TYPE_ERROR,"begin3D fov must be numeric");got=js3d_get_number(ctx,0,"near",&near_plane);if(got<0)return duk_error(ctx,DUK_ERR_TYPE_ERROR,"begin3D near must be numeric");got=js3d_get_number(ctx,0,"far",&far_plane);if(got<0)return duk_error(ctx,DUK_ERR_TYPE_ERROR,"begin3D far must be numeric");{const float zero[3]={0,0,0};if(!js3d_read_vec3(ctx,0,"camera",camera,zero))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"begin3D camera must be [x,y,z]");}duk_get_prop_string(ctx,0,"clearColor");if(!duk_is_undefined(ctx,-1))clear=css_color(duk_safe_to_string(ctx,-1));duk_pop(ctx);}if(!(fov>=20.0f&&fov<=120.0f&&near_plane>=0.01f&&near_plane<far_plane&&far_plane<=10000.0f))return duk_error(ctx,DUK_ERR_RANGE_ERROR,"begin3D expects fov 20-120, near >= 0.01, and far > near (max 10000)");r->camera_x=camera[0];r->camera_y=camera[1];r->camera_z=camera[2];r->camera_fov=fov;r->camera_near=near_plane;r->camera_far=far_plane;graphics_clear(canvas2d_context(),clear);graphics3d_clear_depth(r->depth_buffer,(size_t)CANVAS2D_WIDTH*CANVAS2D_HEIGHT);r->graphics3d_active=1;return 0;}
static int js3d_clip_plane(const Js3DPoint *in,int count,Js3DPoint *out,float plane,int keep_greater){int n=0;for(int i=0;i<count;i++){const Js3DPoint *a=&in[(i+count-1)%count],*b=&in[i];int ina=keep_greater?a->z>=plane:a->z<=plane,inb=keep_greater?b->z>=plane:b->z<=plane;if(ina!=inb){float t=(plane-a->z)/(b->z-a->z);Js3DPoint p;p.x=a->x+(b->x-a->x)*t;p.y=a->y+(b->y-a->y)*t;p.z=plane;p.u=a->u+(b->u-a->u)*t;p.v=a->v+(b->v-a->v)*t;p.nx=a->nx+(b->nx-a->nx)*t;p.ny=a->ny+(b->ny-a->ny)*t;p.nz=a->nz+(b->nz-a->nz)*t;if(n<8)out[n++]=p;}if(inb&&n<8)out[n++]=*b;}return n;}
static duk_ret_t js_draw_mesh_3d(duk_context *ctx){JsRuntime*r=runtime_from_ctx(ctx);duk_idx_t mesh=duk_normalize_index(ctx,0);float packed[JS3D_MAX_VERTICES*3],uv[JS3D_MAX_VERTICES*2],normal_values[JS3D_MAX_VERTICES*3],index_values[JS3D_MAX_INDICES];unsigned indices[JS3D_MAX_INDICES];Js3DPoint points[JS3D_MAX_VERTICES],a[8],b[8];size_t npos=0,nuv=0,nnormal=0,nidx=0;int vertex_count,index_count;float pos[3]={0,0,0},rot[3]={0,0,0},scale[3]={1,1,1};const uint32_t*texture=NULL;int tw=0,th=0;duk_size_t texture_bytes=0;void*texture_data=NULL;float cx,sx,cy,sy,cz,sz;double focal;Graphics3DMaterial material={0xffffffffu,0xffffffffu,GRAPHICS3D_SHADER_UNLIT,0.2f,0.8f,{0,0,-1}};
    if(!r->graphics3d_active)return duk_error(ctx,DUK_ERR_ERROR,"call Web2PSP.begin3D before drawMesh3D");
    if(!duk_is_object(ctx,mesh))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"drawMesh3D expects a mesh object");
    duk_get_prop_string(ctx,mesh,"vertices");if(!js3d_read_array(ctx,-1,packed,sizeof(packed)/sizeof(packed[0]),&npos)){duk_pop(ctx);return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.vertices must be a numeric array of at most 128 xyz vertices");}duk_pop(ctx);if(!npos||npos%3)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"mesh.vertices length must be a positive multiple of 3");vertex_count=(int)(npos/3);
    duk_get_prop_string(ctx,mesh,"uvs");if(!duk_is_undefined(ctx,-1)&&!duk_is_null(ctx,-1)){if(!js3d_read_array(ctx,-1,uv,sizeof(uv)/sizeof(uv[0]),&nuv)){duk_pop(ctx);return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.uvs must be a numeric array");}if(nuv!=(size_t)vertex_count*2){duk_pop(ctx);return duk_error(ctx,DUK_ERR_RANGE_ERROR,"mesh.uvs must contain one uv pair per vertex");}}duk_pop(ctx);
    duk_get_prop_string(ctx,mesh,"normals");if(!duk_is_undefined(ctx,-1)&&!duk_is_null(ctx,-1)){if(!js3d_read_array(ctx,-1,normal_values,sizeof(normal_values)/sizeof(normal_values[0]),&nnormal)){duk_pop(ctx);return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.normals must be a numeric array");}if(nnormal!=(size_t)vertex_count*3){duk_pop(ctx);return duk_error(ctx,DUK_ERR_RANGE_ERROR,"mesh.normals must contain one xyz normal per vertex");}}duk_pop(ctx);
    duk_get_prop_string(ctx,mesh,"indices");if(duk_is_undefined(ctx,-1)||duk_is_null(ctx,-1)){duk_pop(ctx);if(vertex_count%3)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"unindexed mesh vertices must form triangles");index_count=vertex_count;for(int i=0;i<index_count;i++)indices[i]=(unsigned)i;}else{if(!js3d_read_array(ctx,-1,index_values,JS3D_MAX_INDICES,&nidx)){duk_pop(ctx);return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.indices must be a numeric array of at most 384 indices");}duk_pop(ctx);if(!nidx||nidx%3)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"mesh.indices length must be a positive multiple of 3");index_count=(int)nidx;for(int i=0;i<index_count;i++){float v=index_values[i];if(v<0||v>=vertex_count||floorf(v)!=v)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"mesh index is outside the vertex array");indices[i]=(unsigned)v;}}
    duk_get_prop_string(ctx,mesh,"texture");if(!duk_is_undefined(ctx,-1)&&!duk_is_null(ctx,-1)){duk_idx_t tex=duk_normalize_index(ctx,-1);if(!duk_is_object(ctx,tex)){duk_pop(ctx);return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.texture must be returned by Web2PSP.loadBMP");}duk_get_prop_string(ctx,tex,"width");tw=duk_get_int(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,tex,"height");th=duk_get_int(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,tex,"pixels");texture_data=duk_get_buffer_data(ctx,-1,&texture_bytes);duk_pop(ctx);if(!texture_data||tw<=0||th<=0||tw>512||th>512||texture_bytes<(duk_size_t)((size_t)tw*th*sizeof(uint32_t))){duk_pop(ctx);return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.texture must be a valid BMP image from Web2PSP.loadBMP");}texture=(const uint32_t*)texture_data;}duk_pop(ctx);
    if(!js3d_read_material(ctx,mesh,&material))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"mesh.material has an invalid shader, color, light, or intensity");
    if(duk_get_top(ctx)>1&&!duk_is_undefined(ctx,1)&&!duk_is_null(ctx,1)){const float zero[3]={0,0,0},one[3]={1,1,1};if(!duk_is_object(ctx,1))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"drawMesh3D transform must be an object");if(!js3d_read_vec3(ctx,1,"position",pos,zero)||!js3d_read_vec3(ctx,1,"rotation",rot,zero)||!js3d_read_vec3(ctx,1,"scale",scale,one))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"transform position, rotation, and scale must be 3-number arrays");}
    cx=cosf(rot[0]);sx=sinf(rot[0]);cy=cosf(rot[1]);sy=sinf(rot[1]);cz=cosf(rot[2]);sz=sinf(rot[2]);for(int i=0;i<vertex_count;i++){float x=packed[i*3]*scale[0],y=packed[i*3+1]*scale[1],z=packed[i*3+2]*scale[2],y1=y*cx-z*sx,z1=y*sx+z*cx,x2=x*cy+z1*sy,z2=-x*sy+z1*cy,x3=x2*cz-y1*sz,y3=x2*sz+y1*cz;float nx=0.0f,ny=0.0f,nz=0.0f;if(nnormal){float n0=scale[0]!=0.0f?normal_values[i*3]/scale[0]:0.0f,n1=scale[1]!=0.0f?normal_values[i*3+1]/scale[1]:0.0f,n2=scale[2]!=0.0f?normal_values[i*3+2]/scale[2]:0.0f,ny1=n1*cx-n2*sx,nz1=n1*sx+n2*cx,nx2=n0*cy+nz1*sy,nz2=-n0*sy+nz1*cy;nx=nx2*cz-ny1*sz;ny=nx2*sz+ny1*cz;nz=nz2;}points[i].x=x3+pos[0]-r->camera_x;points[i].y=y3+pos[1]-r->camera_y;points[i].z=z2+pos[2]-r->camera_z;points[i].u=nuv?uv[i*2]:0.0f;points[i].v=nuv?uv[i*2+1]:0.0f;points[i].nx=nx;points[i].ny=ny;points[i].nz=nz;}
    focal=(double)CANVAS2D_HEIGHT*0.5/tan((double)r->camera_fov*0.008726646259971648);for(int t=0;t<index_count;t+=3){Js3DPoint tri[3]={points[indices[t]],points[indices[t+1]],points[indices[t+2]]};if(!nnormal){float ux=tri[1].x-tri[0].x,uy=tri[1].y-tri[0].y,uz=tri[1].z-tri[0].z,vx=tri[2].x-tri[0].x,vy=tri[2].y-tri[0].y,vz=tri[2].z-tri[0].z,nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx,length=sqrtf(nx*nx+ny*ny+nz*nz);if(length>1.0e-8f){nx/=length;ny/=length;nz/=length;}for(int j=0;j<3;j++){tri[j].nx=nx;tri[j].ny=ny;tri[j].nz=nz;}}int count=js3d_clip_plane(tri,3,a,r->camera_near,1);count=js3d_clip_plane(a,count,b,r->camera_far,0);for(int k=1;k+1<count;k++){Js3DPoint*src[3]={&b[0],&b[k],&b[k+1]};Graphics3DVertex projected[3];for(int q=0;q<3;q++){projected[q].x=(float)(CANVAS2D_WIDTH*0.5+src[q]->x*focal/src[q]->z);projected[q].y=(float)(CANVAS2D_HEIGHT*0.5-src[q]->y*focal/src[q]->z);projected[q].inverse_z=1.0f/src[q]->z;projected[q].u=src[q]->u;projected[q].v=src[q]->v;projected[q].normal_x=src[q]->nx;projected[q].normal_y=src[q]->ny;projected[q].normal_z=src[q]->nz;}if(!graphics3d_draw_triangle(canvas2d_context(),r->depth_buffer,(size_t)CANVAS2D_WIDTH*CANVAS2D_HEIGHT,projected,texture,tw,th,&material))return duk_error(ctx,DUK_ERR_ERROR,"3D triangle rasterization failed");}}
    return 0;}

static duk_ret_t canvas_draw_image(duk_context *ctx)
{
    int w,h,dx,dy,dw,dh,sx=0,sy=0,sw,sh;duk_idx_t argc=duk_get_top(ctx);duk_size_t n;void *pixels;
    duk_get_prop_string(ctx,0,"width");w=duk_get_int(ctx,-1);duk_pop(ctx);duk_get_prop_string(ctx,0,"height");h=duk_get_int(ctx,-1);duk_pop(ctx);
    if(argc==3){dx=arg_int(ctx,1);dy=arg_int(ctx,2);dw=sw=w;dh=sh=h;}
    else if(argc==5){dx=arg_int(ctx,1);dy=arg_int(ctx,2);dw=arg_int(ctx,3);dh=arg_int(ctx,4);sw=w;sh=h;}
    else if(argc==9){sx=arg_int(ctx,1);sy=arg_int(ctx,2);sw=arg_int(ctx,3);sh=arg_int(ctx,4);dx=arg_int(ctx,5);dy=arg_int(ctx,6);dw=arg_int(ctx,7);dh=arg_int(ctx,8);}
    else return duk_error(ctx,DUK_ERR_TYPE_ERROR,"drawImage expects 3, 5, or 9 arguments");
    duk_get_prop_string(ctx,0,"pixels");pixels=duk_get_buffer_data(ctx,-1,&n);
    if(!pixels||w<=0||h<=0||w>512||h>512||n<(duk_size_t)((size_t)w*h*sizeof(uint32_t)))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"drawImage expects an image returned by Web2PSP.loadBMP");
    if(dw<=0||dh<=0||sw<=0||sh<=0||sx<0||sy<0||(int64_t)sx+sw>w||(int64_t)sy+sh>h)return duk_error(ctx,DUK_ERR_RANGE_ERROR,"drawImage source and destination rectangles must have positive in-bounds dimensions");
    graphics_draw_argb8888_scaled(canvas2d_context(),dx,dy,dw,dh,(const uint32_t*)pixels,w,h,sx,sy,sw,sh);duk_pop(ctx);return 0;
}

static void timer_key(int id,char*out,size_t n){snprintf(out,n,"timer_%d",id);}
static duk_ret_t js_set_timer(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);int slot=-1,id;double delay=duk_is_undefined(ctx,1)?0:duk_to_number(ctx,1);uint64_t d;if(!(delay>0.0))delay=0.0;if(delay>3600000.0)delay=3600000.0;d=(uint64_t)delay;for(int i=0;i<TIMER_CAP;i++)if(!r->timers[i].active){slot=i;break;}if(slot<0)return duk_error(ctx,DUK_ERR_ERROR,"timer limit reached");if(!duk_is_function(ctx,0))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"timer callback must be a function");id=++r->next_id;r->timers[slot].id=id;r->timers[slot].active=1;r->timers[slot].interval=duk_get_current_magic(ctx)?(d?d:1):0;r->timers[slot].due=r->now_ms+d;duk_push_heap_stash(ctx);duk_dup(ctx,0);{char key[24];timer_key(id,key,sizeof(key));duk_put_prop_string(ctx,-2,key);}duk_pop(ctx);duk_push_int(ctx,id);return 1;}
static duk_ret_t js_clear_timer(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);int id=duk_to_int(ctx,0);for(int i=0;i<TIMER_CAP;i++)if(r->timers[i].active&&r->timers[i].id==id){char key[24];timer_key(id,key,sizeof(key));r->timers[i].active=0;duk_push_heap_stash(ctx);duk_del_prop_string(ctx,-1,key);duk_pop(ctx);}return 0;}
static duk_ret_t js_add_listener(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);const char*type=duk_require_string(ctx,0);int slot=-1,id;if(!duk_is_function(ctx,1))return duk_error(ctx,DUK_ERR_TYPE_ERROR,"listener must be a function");for(int i=0;i<LISTENER_CAP;i++)if(!r->listeners[i].active){slot=i;break;}if(slot<0)return duk_error(ctx,DUK_ERR_ERROR,"event listener limit reached");id=++r->next_listener;r->listeners[slot].active=1;r->listeners[slot].id=id;snprintf(r->listeners[slot].type,sizeof(r->listeners[slot].type),"%.19s",type);duk_push_heap_stash(ctx);duk_dup(ctx,1);{char key[24];snprintf(key,sizeof(key),"event_%d",id);duk_put_prop_string(ctx,-2,key);}duk_pop(ctx);return 0;}
static duk_ret_t js_remove_listener(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);const char*type=duk_get_string(ctx,0);for(int i=0;i<LISTENER_CAP;i++)if(r->listeners[i].active&&type&&!strcmp(type,r->listeners[i].type)){char key[24];snprintf(key,sizeof(key),"event_%d",r->listeners[i].id);r->listeners[i].active=0;duk_push_heap_stash(ctx);duk_del_prop_string(ctx,-1,key);duk_pop(ctx);}return 0;}
static duk_ret_t js_body_get_text(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);duk_push_string(ctx,r->body_text);return 1;}
static duk_ret_t js_body_set_text(duk_context*ctx){JsRuntime*r=runtime_from_ctx(ctx);const char*s=duk_safe_to_string(ctx,0);snprintf(r->body_text,sizeof(r->body_text),"%s",s);r->body_text_dirty=1;return 0;}

static duk_ret_t js_console_log(duk_context *ctx) {
    duk_idx_t i, n = duk_get_top(ctx);
    fprintf(stdout, "[Web2PSP JS]");
    for (i = 0; i < n; i++) fprintf(stdout, " %s", duk_safe_to_string(ctx, i));
    fputc('\n', stdout);
    return 0;
}

static void put_function(duk_context *ctx, duk_idx_t obj, const char *name, duk_c_function fn, duk_idx_t nargs) {
    obj = duk_normalize_index(ctx, obj);
    duk_push_c_function(ctx, fn, nargs);
    duk_put_prop_string(ctx, obj, name);
}
static void put_timer_global(duk_context*ctx,const char*name,int repeat){duk_push_c_function(ctx,js_set_timer,2);duk_set_magic(ctx,-1,repeat);duk_put_global_string(ctx,name);}
static void put_timer_method(duk_context*ctx,duk_idx_t obj,const char*name,int repeat){obj=duk_normalize_index(ctx,obj);duk_push_c_function(ctx,js_set_timer,2);duk_set_magic(ctx,-1,repeat);duk_put_prop_string(ctx,obj,name);}
static void put_clear_method(duk_context*ctx,duk_idx_t obj,const char*name){obj=duk_normalize_index(ctx,obj);duk_push_c_function(ctx,js_clear_timer,1);duk_put_prop_string(ctx,obj,name);}
static void put_event_methods(duk_context*ctx,duk_idx_t obj){obj=duk_normalize_index(ctx,obj);put_function(ctx,obj,"addEventListener",js_add_listener,2);put_function(ctx,obj,"removeEventListener",js_remove_listener,2);}

JsRuntime *js_runtime_create(const ProjectBundle *bundle) {
    JsRuntime *r;
    duk_context *ctx;
    if (!bundle || !bundle->valid) return NULL;
    r = (JsRuntime *)calloc(1, sizeof(*r));
    if (!r) return NULL;
    ctx = duk_create_heap_default();
    if (!ctx) { free(r); return NULL; }
    r->ctx = ctx; r->bundle = bundle;
    r->depth_buffer=(float*)calloc((size_t)CANVAS2D_WIDTH*CANVAS2D_HEIGHT,sizeof(float));
    if(!r->depth_buffer){duk_destroy_heap(ctx);free(r);return NULL;}
    r->camera_fov=60.0f;r->camera_near=0.1f;r->camera_far=100.0f;
    canvas2d_init();
    duk_push_heap_stash(ctx);
    duk_push_pointer(ctx, r);
    duk_put_prop_string(ctx, -2, RUNTIME_KEY);
    duk_pop(ctx);

    duk_push_object(ctx);
    put_function(ctx, -1, "readText", js_read_text, 1);
    put_function(ctx, -1, "readBytes", js_read_bytes, 1);
    put_function(ctx, -1, "assetSize", js_asset_size, 1);
    put_function(ctx, -1, "loadBMP", js_load_bmp, 1);
    put_function(ctx, -1, "begin3D", js_begin_3d, 1);
    put_function(ctx, -1, "drawMesh3D", js_draw_mesh_3d, 2);
    put_function(ctx, -1, "playWav", js_play_wav, 1);
    put_function(ctx, -1, "playTone", js_play_tone, 2);
    put_function(ctx, -1, "playAudio", js_play_audio, 1);
    put_function(ctx, -1, "captureMicrophone", js_capture_microphone, 3);
    put_function(ctx, -1, "setScreenSize", js_set_screen_size, 2);
    put_function(ctx, -1, "getScreenSize", js_get_screen_size, 0);
    put_function(ctx, -1, "getCanvasWidth", js_canvas_width_get, 0);
    put_function(ctx, -1, "getCanvasHeight", js_canvas_height_get, 0);
    duk_put_global_string(ctx, "Web2PSP");

    duk_push_object(ctx);
    put_function(ctx, -1, "getItem", js_local_storage_get, 1);
    put_function(ctx, -1, "setItem", js_local_storage_set, 2);
    put_function(ctx, -1, "removeItem", js_local_storage_remove, 1);
    put_function(ctx, -1, "clear", js_local_storage_clear, 0);
    put_function(ctx, -1, "key", js_local_storage_key, 1);
    duk_push_string(ctx, "length");
    duk_push_c_function(ctx, js_local_storage_length, 0);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_GETTER);
    duk_put_global_string(ctx, "localStorage");

    duk_push_object(ctx);
    put_function(ctx, -1, "getElementById", document_get_element, 1);
    put_event_methods(ctx,-1);
    duk_push_object(ctx);
    duk_push_string(ctx,"textContent");duk_push_c_function(ctx,js_body_get_text,0);duk_push_c_function(ctx,js_body_set_text,1);
    duk_def_prop(ctx,-4,DUK_DEFPROP_HAVE_GETTER|DUK_DEFPROP_HAVE_SETTER);
    duk_push_string(ctx,"innerText");duk_push_c_function(ctx,js_body_get_text,0);duk_push_c_function(ctx,js_body_set_text,1);
    duk_def_prop(ctx,-4,DUK_DEFPROP_HAVE_GETTER|DUK_DEFPROP_HAVE_SETTER);
    duk_put_prop_string(ctx,-2,"body");
    duk_put_global_string(ctx, "document");

    duk_push_object(ctx);put_event_methods(ctx,-1);duk_get_global_string(ctx,"document");duk_put_prop_string(ctx,-2,"document");duk_get_global_string(ctx,"localStorage");duk_put_prop_string(ctx,-2,"localStorage");
    duk_push_c_function(ctx,js_audio_context_ctor,0);duk_put_prop_string(ctx,-2,"AudioContext");
    duk_push_c_function(ctx,js_audio_context_ctor,0);duk_put_prop_string(ctx,-2,"webkitAudioContext");
    put_timer_method(ctx,-1,"setTimeout",0);put_timer_method(ctx,-1,"setInterval",1);put_clear_method(ctx,-1,"clearTimeout");put_clear_method(ctx,-1,"clearInterval");put_timer_method(ctx,-1,"requestAnimationFrame",0);put_clear_method(ctx,-1,"cancelAnimationFrame");duk_put_global_string(ctx,"window");
    put_timer_global(ctx,"setTimeout",0);put_timer_global(ctx,"setInterval",1);
    duk_push_c_function(ctx,js_clear_timer,1);duk_put_global_string(ctx,"clearTimeout");
    duk_push_c_function(ctx,js_clear_timer,1);duk_put_global_string(ctx,"clearInterval");
    put_timer_global(ctx,"requestAnimationFrame",0);
    duk_push_c_function(ctx,js_clear_timer,1);duk_put_global_string(ctx,"cancelAnimationFrame");
    duk_push_c_function(ctx,js_audio_context_ctor,0);duk_put_global_string(ctx,"AudioContext");
    duk_push_c_function(ctx,js_audio_context_ctor,0);duk_put_global_string(ctx,"webkitAudioContext");

    duk_push_object(ctx);
    put_function(ctx, -1, "log", js_console_log, DUK_VARARGS);
    duk_put_global_string(ctx, "console");
    duk_push_c_function(ctx, js_console_log, DUK_VARARGS);
    duk_put_global_string(ctx, "print");
    return r;
}

void js_runtime_destroy(JsRuntime *r) {
    if (!r) return;
    if (r->ctx) duk_destroy_heap(r->ctx);
    free(r->depth_buffer);
    free(r);
}

int js_runtime_eval(JsRuntime *r, const char *source, size_t length, const char *filename) {
    if (!r || !source) return 0;
    r->error[0] = 0;
    if (duk_peval_lstring(r->ctx, source, length) != 0) {
        snprintf(r->error, sizeof(r->error), "%s: %s", filename ? filename : "script", duk_safe_to_string(r->ctx, -1));
        duk_pop(r->ctx);
        return 0;
    }
    duk_pop(r->ctx);
    return 1;
}

void js_runtime_pump(JsRuntime*r,uint64_t now_ms){duk_context*ctx;if(!r)return;ctx=r->ctx;r->now_ms=now_ms;for(int i=0;i<TIMER_CAP;i++){JsTimer*t=&r->timers[i];if(!t->active||t->due>now_ms)continue;int id=t->id;char key[24];timer_key(id,key,sizeof(key));if(t->interval)t->due=now_ms+t->interval;else t->active=0;duk_push_heap_stash(ctx);duk_get_prop_string(ctx,-1,key);duk_remove(ctx,-2);if(duk_is_function(ctx,-1)){if(duk_pcall(ctx,0)!=0)snprintf(r->error,sizeof(r->error),"timer: %s",duk_safe_to_string(ctx,-1));duk_pop(ctx);}else duk_pop(ctx);if(!t->interval){duk_push_heap_stash(ctx);duk_del_prop_string(ctx,-1,key);duk_pop(ctx);}}}
static int input_key_code(const char*k){if(!k||!k[0])return 0;if(!strcmp(k,"ArrowLeft"))return 37;if(!strcmp(k,"ArrowUp"))return 38;if(!strcmp(k,"ArrowRight"))return 39;if(!strcmp(k,"ArrowDown"))return 40;if(!strcmp(k,"Enter"))return 13;if(!strcmp(k,"Escape"))return 27;if(!strcmp(k," "))return 32;return (unsigned char)k[0];}
static void map_pointer_to_canvas(int px,int py,int *x,int *y){*x=px;*y=py;}
void js_runtime_dispatch_input(JsRuntime*r,const InputEvent*in){const char*type,*key;duk_context*ctx;int mx,my;if(!r||!in)return;ctx=r->ctx;switch(in->type){case INPUT_EVENT_KEY_DOWN:type="keydown";break;case INPUT_EVENT_KEY_UP:type="keyup";break;case INPUT_EVENT_POINTER_MOVE:type="pointermove";break;case INPUT_EVENT_POINTER_DOWN:type="pointerdown";break;case INPUT_EVENT_POINTER_UP:type="pointerup";break;case INPUT_EVENT_BUTTON_DOWN:type="pspbuttondown";break;case INPUT_EVENT_BUTTON_UP:type="pspbuttonup";break;default:return;}key=in->key_name[0]?in->key_name:"";mx=in->x;my=in->y;if(type[0]=='p'&&(in->type==INPUT_EVENT_POINTER_MOVE||in->type==INPUT_EVENT_POINTER_DOWN||in->type==INPUT_EVENT_POINTER_UP))map_pointer_to_canvas(in->x,in->y,&mx,&my);for(int i=0;i<LISTENER_CAP;i++){JsListener*l=&r->listeners[i];if(!l->active||strcmp(l->type,type))continue;char name[24];snprintf(name,sizeof(name),"event_%d",l->id);duk_push_heap_stash(ctx);duk_get_prop_string(ctx,-1,name);duk_remove(ctx,-2);if(!duk_is_function(ctx,-1)){duk_pop(ctx);continue;}duk_push_object(ctx);duk_push_string(ctx,type);duk_put_prop_string(ctx,-2,"type");duk_push_string(ctx,key);duk_put_prop_string(ctx,-2,"key");duk_push_string(ctx,key);duk_put_prop_string(ctx,-2,"code");duk_push_int(ctx,input_key_code(key));duk_put_prop_string(ctx,-2,"keyCode");duk_push_int(ctx,mx);duk_put_prop_string(ctx,-2,"clientX");duk_push_int(ctx,my);duk_put_prop_string(ctx,-2,"clientY");duk_push_int(ctx,mx);duk_put_prop_string(ctx,-2,"offsetX");duk_push_int(ctx,my);duk_put_prop_string(ctx,-2,"offsetY");duk_push_uint(ctx,in->buttons);duk_put_prop_string(ctx,-2,"buttons");duk_push_uint(ctx,in->buttons);duk_put_prop_string(ctx,-2,"buttonMask");duk_push_string(ctx,(in->type==INPUT_EVENT_BUTTON_DOWN||in->type==INPUT_EVENT_BUTTON_UP)?key:"");duk_put_prop_string(ctx,-2,"buttonName");duk_push_int(ctx,0);duk_put_prop_string(ctx,-2,"button");duk_push_c_function(ctx,js_prevent_default,0);duk_put_prop_string(ctx,-2,"preventDefault");duk_push_false(ctx);duk_put_prop_string(ctx,-2,"defaultPrevented");if(duk_pcall(ctx,1)!=0)snprintf(r->error,sizeof(r->error),"event %s: %s",type,duk_safe_to_string(ctx,-1));duk_pop(ctx);}}
int js_runtime_take_text_update(JsRuntime*r,char*out,size_t capacity){size_t n;if(!r||!out||!capacity||!r->body_text_dirty)return 0;n=strlen(r->body_text);if(n+1>capacity)return 0;memcpy(out,r->body_text,n+1);r->body_text_dirty=0;return 1;}

static int eq_ci(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (!x || !y) return 0;
        if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + 32);
        if (x != y) return 0;
    }
    return 1;
}

static const char *find_ci(const char *p, const char *end, const char *needle) {
    size_t n = strlen(needle);
    while (p + n <= end) { if (eq_ci(p, needle, n)) return p; p++; }
    return NULL;
}

static void get_attr(const char *p, const char *end, const char *key, char *out, size_t cap) {
    size_t kn = strlen(key); out[0] = 0;
    while (p < end) {
        const char *k, *v; size_t n; char quote = 0;
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '/')) p++;
        k = p; while (p < end && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '-' || *p == '_')) p++;
        n = (size_t)(p - k); while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p >= end || *p != '=') { while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++; continue; }
        p++; while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p < end && (*p == '\'' || *p == '"')) quote = *p++;
        v = p; while (p < end && (quote ? *p != quote : *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != '>')) p++;
        if (n == kn && eq_ci(k, key, kn)) { n = (size_t)(p - v); if (n >= cap) n = cap - 1; memcpy(out, v, n); out[n] = 0; return; }
        if (quote && p < end) p++;
    }
}

static int classic_script_type(const char *type) {
    char token[64]; size_t n = 0;
    while (*type == ' ' || *type == '\t' || *type == '\r' || *type == '\n') type++;
    while (*type && *type != ';' && *type != ' ' && *type != '\t' && *type != '\r' && *type != '\n' && n + 1 < sizeof(token)) token[n++] = *type++;
    token[n] = 0;
    return !n || eq_ci(token, "text/javascript", n) || eq_ci(token, "application/javascript", n) || eq_ci(token, "text/ecmascript", n) || eq_ci(token, "application/ecmascript", n);
}
static int remote_url(const char *s) {
    return !strncmp(s, "//", 2) || !strncmp(s, "http://", 7) || !strncmp(s, "https://", 8) || !strncmp(s, "data:", 5);
}

static int resolve_script_path(const char *page_path, const char *src, char *out, size_t cap) {
    char joined[SCRIPT_PATH_CAP]; size_t n = 0;
    const char *slash;
    if (!src[0] || src[0] == '/' || strstr(src, "://") || src[0] == '#') return 0;
    slash = strrchr(page_path, '/');
    if (slash) { size_t prefix = (size_t)(slash - page_path + 1); if (prefix >= sizeof(joined)) return 0; memcpy(joined, page_path, prefix); n = prefix; }
    for (const char *p = src; *p && *p != '?' && *p != '#'; p++) { if (n + 1 >= sizeof(joined)) return 0; joined[n++] = *p; }
    joined[n] = 0;
    {
        char normalized[SCRIPT_PATH_CAP]; size_t w = 0; const char *p = joined;
        while (*p) {
            const char *start; size_t len;
            while (*p == '/') p++;
            if (!*p) break;
            start = p; while (*p && *p != '/') p++; len = (size_t)(p - start);
            if (len == 1 && start[0] == '.') continue;
            if (len == 2 && start[0] == '.' && start[1] == '.') return 0;
            if (w && w + 1 < sizeof(normalized)) normalized[w++] = '/';
            if (w + len >= sizeof(normalized)) return 0;
            memcpy(normalized + w, start, len); w += len;
        }
        if (!w || w >= cap) return 0;
        normalized[w] = 0; memcpy(out, normalized, w + 1);
    }
    return 1;
}

int js_runtime_run_html(JsRuntime *r, const char *html, size_t length, const char *html_path) {
    const char *p = html, *end = html + length;
    int ok = 1; char first_error[JS_ERROR_CAP] = {0};
    if (!r || !html || !html_path) return 0;
    r->error[0] = 0;
    {
        const char *tag=find_ci(html,end,"<canvas"),*gt;
        r->canvas_id[0]=0;
        if(tag&&(gt=memchr(tag,'>',(size_t)(end-tag)))!=NULL)
            get_attr(tag+7,gt,"id",r->canvas_id,sizeof(r->canvas_id));
        canvas2d_set_size(CANVAS2D_WIDTH,CANVAS2D_HEIGHT);
    }
    while (p < end) {
        const char *tag = find_ci(p, end, "<script");
        const char *gt, *close;
        char src[SCRIPT_PATH_CAP], type[64];
        if (!tag) break;
        gt = memchr(tag, '>', (size_t)(end - tag)); if (!gt) { snprintf(r->error, sizeof(r->error), "unterminated script tag"); return 0; }
        get_attr(tag + 7, gt, "src", src, sizeof(src));
        get_attr(tag + 7, gt, "type", type, sizeof(type));
        close = find_ci(gt + 1, end, "</script"); if (!close) { snprintf(r->error, sizeof(r->error), "unterminated script body"); return 0; }
        if (!classic_script_type(type)) { p = close + 8; continue; }
        if (src[0] && remote_url(src)) { p = close + 8; continue; }
        if (src[0]) {
            char path[SCRIPT_PATH_CAP]; const uint8_t *data; size_t size;
            if (resolve_script_path(html_path, src, path, sizeof(path)) && project_bundle_find(r->bundle, path, &data, &size)) {
                if (!js_runtime_eval(r, (const char *)data, size, path)) { if (!first_error[0]) snprintf(first_error, sizeof(first_error), "%s", r->error); ok = 0; }
            } else { snprintf(r->error, sizeof(r->error), "external script missing or path rejected: %.180s", src); if (!first_error[0]) snprintf(first_error, sizeof(first_error), "%s", r->error); ok = 0; }
        } else if (!js_runtime_eval(r, gt + 1, (size_t)(close - (gt + 1)), html_path)) { if (!first_error[0]) snprintf(first_error, sizeof(first_error), "%s", r->error); ok = 0; }
        p = close + 8;
    }
    if (first_error[0]) snprintf(r->error, sizeof(r->error), "%s", first_error);
    return ok;
}

const char *js_runtime_last_error(const JsRuntime *r) { return r ? r->error : "no JavaScript runtime"; }
const uint32_t *js_runtime_canvas_pixels(const JsRuntime *r) { return r ? canvas2d_pixels() : NULL; }
