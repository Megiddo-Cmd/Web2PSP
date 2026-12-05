#include "js_runtime.h"
#include "page_loader.h"
#include "html.h"
#include "canvas2d.h"
#include "audio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern const unsigned char web2psp_project_bundle_start[];
extern const unsigned char web2psp_project_bundle_end[];

static int wav_calls, tone_calls, encoded_calls, microphone_calls, oscillator_calls;
static unsigned captured_samples, captured_rate, capture_total;
int audio_play_wav(const void *bytes, size_t length) { assert(bytes && length >= 44); wav_calls++; return 0; }
int audio_play_tone(unsigned frequency, unsigned duration_ms) { assert(frequency == 440 && duration_ms == 50); tone_calls++; return 0; }
int audio_play_encoded(const void *bytes, size_t length) { assert(bytes && length); encoded_calls++; return 0; }
int audio_capture_mono(int16_t *samples, unsigned count, unsigned rate, unsigned gain) {
    assert(samples && (count & 63u) == 0 && gain == 4096); microphone_calls++; captured_samples=count; captured_rate=rate; capture_total+=count; assert(count<=65472);
    for (unsigned i=0;i<count;i++) samples[i]=(int16_t)i;
    return 0;
}
int audio_play_oscillator(double frequency, unsigned duration, int waveform, float a, float b) {
    assert(frequency==440.0 && duration==50 && waveform==AUDIO_WAVE_SINE && a==0.5f && b==0.5f); oscillator_calls++; return 0;
}

int main(void) {
    ProjectBundle bundle;
    JsRuntime *js;
    const uint8_t *data;
    size_t size;
    const size_t bundle_size = (size_t)(web2psp_project_bundle_end - web2psp_project_bundle_start);
    assert(project_bundle_init(&bundle, web2psp_project_bundle_start, bundle_size));
    assert(project_bundle_find(&bundle, "assets/message.txt", &data, &size));
    assert(size == strlen("asset-ok") && memcmp(data, "asset-ok", size) == 0);
    assert(project_bundle_find(&bundle, "assets/pixel.bin", &data, &size));
    assert(size == 4 && data[0] == 0 && data[1] == 255 && data[2] == 17 && data[3] == 34);
    assert(!project_bundle_find(&bundle, "../outside", &data, &size));
    {
        static const char html[] = "<link rel=\"stylesheet\" href=\"./styles/game.css\"><p class=\"title\">CSS</p>";
        char expanded[1024]; size_t expanded_size; HtmlDocument doc; int found = 0;
        assert(project_page_load_css(&bundle, html, sizeof(html) - 1, expanded, sizeof(expanded) - 1, &expanded_size));
        expanded[expanded_size] = 0;
        html_parse(expanded, &doc);
        for (size_t i = 0; i < doc.count; i++) if (strcmp(doc.runs[i].text, "CSS") == 0 && doc.runs[i].style.color == 0xFFFF0000u) found = 1;
        assert(found);
    }

    js = js_runtime_create(&bundle);
    assert(js != NULL);
    {
        static const char html[] =
            "<canvas id='game' width='240' height='136'></canvas>"
            "<script src=\"libs/Web2PSP.js\"></script>"
            "<script src=\"scripts/game.js\"></script>"
            "<script type=\"module\">throw new Error('module script must be skipped');</script>"
            "<script>"
            "if (loadedValue !== 42) throw new Error('external JS did not run');"
            "var storageBefore=localStorage.length;if(window.localStorage!==localStorage)throw new Error('window localStorage alias');localStorage.setItem('runtime-test','saved');if(localStorage.getItem('runtime-test')!=='saved'||localStorage.length!==storageBefore+1||localStorage.key(0)===null)throw new Error('localStorage set/get/length/key');localStorage.removeItem('runtime-test');if(localStorage.getItem('runtime-test')!==null)throw new Error('localStorage remove');"
            "var parsedObj=Web2PSP.parseOBJ('v 0 0 0\\nv 1 0 0\\nv 0 1 0\\nvt 0 0\\nvt 1 0\\nvt 0 1\\nf 1/1 2/2 3/3');if(parsedObj.vertices.length!==9||parsedObj.indices.length!==3||parsedObj.uvs.length!==6)throw new Error('OBJ parser');var fileObj=Web2PSP.loadOBJ('assets/triangle.obj');if(fileObj.vertices.length!==9)throw new Error('OBJ file loader');var animation=Web2PSP.createKeyframeAnimation([{time:0,position:[0,0,0]},{time:1000,position:[10,2,0],rotation:[0,1,0]}],{loop:false}),pose=animation.sample(500);if(pose.position[0]!==5||pose.position[1]!==1||pose.rotation[1]!==0.5)throw new Error('keyframe animation');"
            "if (Web2PSP.readText('./assets/message.txt') !== 'asset-ok') throw new Error('text asset');"
            "var bytes = Web2PSP.readBytes('./assets/pixel.bin');"
            "if (bytes.length !== 4 || bytes[0] !== 0 || bytes[1] !== 255) throw new Error('binary asset');"
            "if (Web2PSP.assetSize('assets/pixel.bin') !== 4) throw new Error('asset size');"
            "Web2PSP.playWav('assets/test.wav');Web2PSP.playTone(440,.05);Web2PSP.playAudio('assets/test.wav');"
            "var canvas=document.getElementById('game');if(canvas.width!==480||canvas.height!==272)throw new Error('fixed Canvas size');var canvasRejected=false;try{canvas.width=320;}catch(e){canvasRejected=true;}if(!canvasRejected)throw new Error('Canvas resize must fail');var canvasHeightRejected=false;try{canvas.height=200;}catch(e){canvasHeightRejected=true;}if(!canvasHeightRejected)throw new Error('Canvas height resize must fail');var screenRejected=false;try{Web2PSP.setScreenSize(240,136);}catch(e){screenRejected=true;}if(!screenRejected)throw new Error('screen resize must fail');canvas.width=480;canvas.height=272;Web2PSP.setScreenSize(480,272);var ctx=canvas.getContext('2d');"
            "var tex3d=Web2PSP.loadBMP('assets/icon.bmp'),mesh3d={vertices:[-1,-1,2,1,-1,2,0,1,2],uvs:[0,1,1,1,.5,0],indices:[0,1,2],texture:tex3d};Web2PSP.begin3D({fov:60,near:.1,far:100});Web2PSP.drawMesh3D(mesh3d);Web2PSP.drawMesh3D({vertices:mesh3d.vertices,indices:mesh3d.indices},{position:[0,0,2]});Web2PSP.begin3D({fov:60,near:.1,far:100});Web2PSP.drawMesh3D({vertices:[-1,-1,2,1,-1,2,0,1,2],normals:[0,0,1,0,0,1,0,0,1],material:{shader:'lambert',color:'#123456',ambient:0,diffuse:1,lightDirection:[0,0,1]}});"
            "ctx.fillStyle='#ff3300';ctx.fillRect(2,3,5,4);ctx.clearRect(2,3,1,1);"
            "ctx.strokeStyle='blue';ctx.strokeRect(10,10,3,3);"
            "var img=Web2PSP.loadBMP('assets/icon.bmp');ctx.drawImage(img,20,20);ctx.drawImage(img,100,100,4,4);ctx.drawImage(img,0,0,1,1,110,110,4,4);"
            "var grad=ctx.createLinearGradient(30,0,34,0);grad.addColorStop(0,'#ff0000');grad.addColorStop(1,'#0000ff');ctx.fillStyle=grad;ctx.fillRect(30,30,4,1);"
            "ctx.fillStyle='rgba(255,0,0,.5)';ctx.beginPath();ctx.arc(50,50,5,0,Math.PI*2);ctx.fill();"
            "ctx.fillStyle='#00ff00';ctx.beginPath();ctx.ellipse(70,70,5,3,.2,0,Math.PI*2);ctx.fill();"
            "ctx.font='bold 12px Arial';ctx.textAlign='center';ctx.fillStyle='white';ctx.fillText('A',80,90);"
            "var timerFired=false,lastKey='',lastX=-1,lastY=-1,blocked=false;"
            "var mappedDown='',mappedUp='',controlMapper=Web2PSP.createInputMapper({cross:'jump'});controlMapper.on('down',function(e){mappedDown=e.action;});controlMapper.on('up',function(e){mappedUp=e.action;});"
            "setTimeout(function(){timerFired=true;},10);"
            "window.addEventListener('keydown',function(e){lastKey=e.key;if(e.key==='ArrowRight')e.preventDefault();blocked=e.defaultPrevented;});"
            "document.addEventListener('pointerdown',function(e){lastX=e.clientX;lastY=e.clientY;});"
            "var mic=Web2PSP.captureMicrophone(.01,11025,4096);if(mic.length!==128||mic.sampleRate!==11025||mic.sampleCount!==128)throw new Error('microphone adapter');var longMic=Web2PSP.captureMicrophone(2,44100,4096);if(longMic.sampleCount!==88256||longMic.length!==88256)throw new Error('chunked microphone capture');var ac=new AudioContext(),osc=ac.createOscillator(),gain=ac.createGain();osc.frequency.setValueAtTime(440,0);gain.gain.setValueAtTime(.5,0);osc.connect(gain);gain.connect(ac.destination);osc.start(0);osc.stop(.05);if(ac.state!=='running')throw new Error('AudioContext state');var ss=Web2PSP.getScreenSize();if(ss.width!==480||ss.height!==272||ss.physicalWidth!==480||ss.physicalHeight!==272)throw new Error('screen size API');document.body.textContent='runtime-updated';"
            "</script>";
        if (!js_runtime_run_html(js, html, sizeof(html) - 1, "index.html")) {
            fprintf(stderr, "JavaScript runtime: %s\n", js_runtime_last_error(js));
            assert(0);
        }
        assert(wav_calls == 1 && tone_calls == 1 && encoded_calls==1 && microphone_calls==3 && captured_samples==22784 && captured_rate==44100 && capture_total==88384 && oscillator_calls==1);
        {
            const uint32_t *pixels=js_runtime_canvas_pixels(js);
            assert(pixels[3*512+2] == 0);
            assert(pixels[3*512+3] == 0xffff3300u);
            assert(pixels[10*512+10] == 0xff0000ffu);
            assert(pixels[20*512+20] == 0xffff0000u);
            assert(pixels[100*512+100] == 0xffff0000u && pixels[110*512+110] == 0xffff0000u);
            assert(pixels[150*512+240] == 0xff123456u);
            assert(pixels[136*512+240] == 0xff123456u);
            assert(canvas2d_width()==480 && canvas2d_height()==272);
            assert(((pixels[30*512+30] >> 16) & 255u) > ((pixels[30*512+30]) & 255u));
            assert(((pixels[50*512+50] >> 24) & 255u) == 128u);
            assert(pixels[70*512+70] == 0xff00ff00u);
            assert(pixels[80*512+79] != 0);
        }
        js_runtime_pump(js,0);js_runtime_pump(js,9);
        { static const char early[]="if(timerFired) throw new Error('timer fired early');";assert(js_runtime_eval(js,early,sizeof(early)-1,"timer-test.js")); }
        js_runtime_pump(js,10);
        { static const char late[]="if(!timerFired) throw new Error('timer did not fire');";assert(js_runtime_eval(js,late,sizeof(late)-1,"timer-test.js")); }
        {
            InputEvent ev;char text[64];memset(&ev,0,sizeof(ev));ev.type=INPUT_EVENT_KEY_DOWN;strcpy(ev.key_name,"ArrowLeft");js_runtime_dispatch_input(js,&ev);ev.type=INPUT_EVENT_POINTER_DOWN;ev.x=123;ev.y=45;js_runtime_dispatch_input(js,&ev);
            { static const char events[]="if(lastKey!=='ArrowLeft'||lastX!==123||lastY!==45) throw new Error('input dispatch');";assert(js_runtime_eval(js,events,sizeof(events)-1,"event-test.js")); }
            memset(&ev,0,sizeof(ev));ev.type=INPUT_EVENT_BUTTON_DOWN;ev.buttons=PSP_CTRL_CROSS;strcpy(ev.key_name,"cross");js_runtime_dispatch_input(js,&ev);
            { static const char mapped[]="if(!controlMapper.isDown('jump')||mappedDown!=='jump')throw new Error('raw PSP button map down');Web2PSP.convertInput(controlMapper,{cross:'select',circle:'back'});if(controlMapper.isDown('jump')||!controlMapper.isDown('select')||mappedUp!=='jump'||mappedDown!=='select')throw new Error('selection scene map');Web2PSP.convertInput(controlMapper,{cross:'confirm',square:'attack'});if(controlMapper.isDown('select')||!controlMapper.isDown('confirm')||mappedUp!=='select'||mappedDown!=='confirm')throw new Error('play scene map');var invalidMapRejected=false;try{Web2PSP.convertInput(controlMapper,{cross:'bad',notAButton:'bad'});}catch(e){invalidMapRejected=true;}if(!invalidMapRejected||!controlMapper.isDown('confirm'))throw new Error('convertInput validation must be atomic');";assert(js_runtime_eval(js,mapped,sizeof(mapped)-1,"event-test.js")); }
            ev.type=INPUT_EVENT_BUTTON_UP;js_runtime_dispatch_input(js,&ev);
            { static const char released[]="if(controlMapper.isDown('confirm')||mappedUp!=='confirm')throw new Error('raw PSP button map up');";assert(js_runtime_eval(js,released,sizeof(released)-1,"event-test.js")); }
            ev.type=INPUT_EVENT_KEY_DOWN;strcpy(ev.key_name,"ArrowRight");js_runtime_dispatch_input(js,&ev);
            { static const char prevented[]="if(!blocked) throw new Error('preventDefault missing');";assert(js_runtime_eval(js,prevented,sizeof(prevented)-1,"event-test.js")); }
            assert(js_runtime_take_text_update(js,text,sizeof(text)));assert(strcmp(text,"runtime-updated")==0);
        }
        {
            static const char sample_html[]="<canvas id='game'></canvas><script src='scripts/sample.js'></script>";
            InputEvent ev;static const char moved[]="if(playerX!==16) throw new Error('sample input handler');";
            assert(js_runtime_run_html(js,sample_html,sizeof(sample_html)-1,"index.html"));
            memset(&ev,0,sizeof(ev));ev.type=INPUT_EVENT_KEY_DOWN;strcpy(ev.key_name,"ArrowLeft");js_runtime_dispatch_input(js,&ev);
            assert(js_runtime_eval(js,moved,sizeof(moved)-1,"sample-test.js"));
            js_runtime_pump(js,510);
            assert(js_runtime_canvas_pixels(js)[234*512+16]==0xfff4c542u);
            assert(js_runtime_canvas_pixels(js)[238*512+390]==0xff61c0bfu);
        }

    }
    {
        static const char code[] = "if (2 + 3 !== 5) throw new Error('eval failed');";
        assert(js_runtime_eval(js, code, sizeof(code) - 1, "test.js"));
    }
    js_runtime_destroy(js);
    return 0;
}
