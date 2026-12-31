#include "media.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}

#include "gpu.hpp"
namespace ld {
namespace {
struct MediaError {int code;};
void check(bool ok,int code=2) { if(!ok) throw MediaError{code}; }
struct Clip {
    AVFormatContext *fmt=avformat_alloc_context();
    AVCodecContext *video=nullptr,*audio=nullptr;
    AVPacket *pkt=av_packet_alloc();
    AVFrame *decoded=av_frame_alloc(),*cpu=av_frame_alloc();
    AVBufferRef *device=nullptr;
    SwsContext *scale=nullptr,*blurScale=nullptr;
    VideoScaler scaler;
    vector<ImagePtr> pool;
    vector<uint32_t> small;
    SwrContext *resample=nullptr;
    int vi=-1,ai=-1;
    double start=0,duration=0,step=.04;
    std::atomic<bool> *cancel;
    double deadline=0;

    ~Clip(){
        av_frame_free(&decoded); av_frame_free(&cpu); av_packet_free(&pkt);
        avcodec_free_context(&video); avcodec_free_context(&audio);
        avformat_close_input(&fmt);
        av_buffer_unref(&device);
        sws_freeContext(scale); sws_freeContext(blurScale); swr_free(&resample);
    }
    static int interrupt(void *p){
        auto &c=*static_cast<Clip*>(p);
        return c.cancel->load() || (c.deadline>0 && now()>c.deadline);
    }
    AVCodecContext *codec(int index,bool hardware,int threads) {
        AVCodecParameters *par=fmt->streams[index]->codecpar;
        auto dec=avcodec_find_decoder(par->codec_id);
        if(!dec) return nullptr;
        auto c=avcodec_alloc_context3(dec);
        if(!c) return nullptr;
        if(avcodec_parameters_to_context(c,par)<0){avcodec_free_context(&c);return nullptr;}
        c->max_pixels=8192LL*4320;
        c->thread_count=threads;
        c->pkt_timebase=fmt->streams[index]->time_base;
        if(hardware) {
            for(int i=0;auto hw=avcodec_get_hw_config(dec,i);i++){
                if(hw->device_type!=AV_HWDEVICE_TYPE_D3D11VA || hw->pix_fmt!=AV_PIX_FMT_D3D11) continue;
                if(av_hwdevice_ctx_create(&device,hw->device_type,nullptr,nullptr,0)==0) {
                    c->hw_device_ctx=av_buffer_ref(device);
                    c->thread_count=1;
                }
                break;
            }
        }
        if(avcodec_open2(c,dec,nullptr)<0) avcodec_free_context(&c);
        return c;
    }
    void open(const Str &path,std::atomic<bool> &stop,bool hw,int threads,bool sound=true) {
        check(localVideo(path) && GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES,1);
        check(fmt && pkt && decoded && cpu);
        cancel=&stop; deadline=now()+8;
        fmt->interrupt_callback={interrupt,this};
        fmt->probesize=4*1024*1024;
        fmt->max_analyze_duration=3*AV_TIME_BASE;
        fmt->max_streams=64;
        AVDictionary *opts=nullptr;
        av_dict_set(&opts,"protocol_whitelist","file",0);
        av_dict_set(&opts,"enable_drefs","0",0);
        av_dict_set(&opts,"max_pixels","35389440",0);
        int r=avformat_open_input(&fmt,utf8(path).c_str(),nullptr,&opts);
        av_dict_free(&opts);
        check(r>=0 && avformat_find_stream_info(fmt,nullptr)>=0);
        vi=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);
        check(vi>=0 && !(fmt->streams[vi]->disposition&AV_DISPOSITION_ATTACHED_PIC));
        video=codec(vi,hw,threads);
        check(video!=nullptr,3);
        if(sound) {
            ai=av_find_best_stream(fmt,AVMEDIA_TYPE_AUDIO,-1,vi,nullptr,0);
            if(ai>=0) audio=codec(ai,false,1);
        }
        auto fps=av_guess_frame_rate(fmt,fmt->streams[vi],nullptr);
        if(fps.num>0 && fps.den>0) step=clamp(1.0/av_q2d(fps),.001,2.);
        if(fmt->start_time!=AV_NOPTS_VALUE) start=fmt->start_time/double(AV_TIME_BASE);
        if(fmt->duration>0) duration=fmt->duration/double(AV_TIME_BASE);
        deadline=0;
    }
    double pts(int stream,double fallback){
        auto p=decoded->best_effort_timestamp;
        if(p==AV_NOPTS_VALUE) return fallback;
        double t=p*av_q2d(fmt->streams[stream]->time_base)-start;
        return std::isfinite(t)?t:fallback;
    }
    bool read(){
        av_packet_unref(pkt);
        deadline=now()+5;
        int r=av_read_frame(fmt,pkt);
        deadline=0;
        return r>=0;
    }
    bool rewindTo(double sec){
        deadline=now()+4;
        int r=av_seek_frame(fmt,-1,int64_t((start+sec)*AV_TIME_BASE),AVSEEK_FLAG_BACKWARD);
        deadline=0;
        if(r<0) return false;
        avcodec_flush_buffers(video);
        if(audio) avcodec_flush_buffers(audio);
        swr_free(&resample);
        return true;
    }

    // Fixed point colour transform. The default path does not visit the pixels a second time.
    static void grade(Frame &f,const Visual &v){
        bool tint=v.brightness || v.contrast!=100 || v.saturation!=100 || v.warmth || v.dim || v.mono;
        if(!tint && !v.mirror) return;
        int sat=v.mono?0:v.saturation*256/100;
        int gain=v.contrast*(100-v.dim)*256/10000;
        int offset=(128+v.brightness*2)*(100-v.dim)*256/100-128*gain;
        int warm=v.warmth*(100-v.dim)*128/100;
        for(int y=0;y<f.h;y++){
            auto row=f.pixels.data()+y*f.w;
            if(v.mirror) std::reverse(row,row+f.w);
            if(!tint) continue;
            for(int x=0;x<f.w;x++){
                int b=row[x]&255,g=(row[x]>>8)&255,r=(row[x]>>16)&255;
                int l=(54*r+183*g+19*b)>>8;
                auto channel=[&](int c,int d){return clamp(((l+(((c-l)*sat)>>8))*gain+offset+d)>>8,0,255);};
                row[x]=(channel(r,warm)<<16)|(channel(g,0)<<8)|channel(b,-warm);
            }
        }
    }
    ImagePtr convert(Quality q,Visual v){
        AVFrame *f=decoded;
        int w=f->width,h=f->height;
        check(w>0 && h>0 && w<=16384 && h<=16384);
        auto sar=av_guess_sample_aspect_ratio(fmt,fmt->streams[vi],decoded);
        double aspect=clamp(double(w)/h*(sar.num>0 && sar.den>0 ? av_q2d(sar):1.),.05,20.);
        double ratio=min({1.,double(q.w)/w,double(q.h)/h});
        int dw=max(1,int(round(w*ratio))),dh=max(1,int(round(h*ratio)));
        int div=1+(v.blur+3)/4;
        int sw=max(1,dw/div),sh=max(1,dh/div);
        // Keep aligned output rows for the vectorized swscale writers.
        int stride=(sw*4+63)&~63;
        // The player, preview and wallpaper only share immutable completed frames.
        // Reuse a buffer exclusively when the pool owns the final reference.
        std::erase_if(pool,[&](auto &p){return p->w!=dw || p->h!=dh || p->originalW!=w || p->originalH!=h;});
        ImagePtr out;
        for(auto &p:pool) if(p.use_count()==1){out=p;break;}
        if(!out){
            out=std::make_shared<Frame>(dw,dh,w,h,aspect);
            if(pool.size()<4)pool.push_back(out);
        }
        out->aspect=aspect;
        if(f->format==AV_PIX_FMT_D3D11){
            if(device && div==1 && !(f->flags&AV_FRAME_FLAG_INTERLACED)){
                auto dev=reinterpret_cast<AVHWDeviceContext*>(device->data);
                auto ctx=static_cast<AVD3D11VADeviceContext*>(dev->hwctx);
                if(scaler.shrink(ctx,reinterpret_cast<ID3D11Texture2D*>(f->data[0]),UINT(uintptr_t(f->data[1])),*out,
                                f->colorspace==AVCOL_SPC_BT709,f->color_range==AVCOL_RANGE_JPEG)){
                    grade(*out,v);
                    return out;
                }
            }
            av_frame_unref(cpu);
            check(av_hwframe_transfer_data(cpu,f,0)>=0,4);
            f=cpu;
        }
        out->pixels.resize(max(size_t(stride/4)*sh+64,size_t(dw)*dh));
        uint8_t *to[]={reinterpret_cast<uint8_t*>(out->pixels.data()),nullptr,nullptr,nullptr};
        int lines[]={stride,0,0,0};
        scale=sws_getCachedContext(scale,w,h,AVPixelFormat(f->format),sw,sh,AV_PIX_FMT_BGRA,
                       q.h<=720?SWS_FAST_BILINEAR:SWS_BILINEAR,nullptr,nullptr,nullptr);
        check(scale!=nullptr);
        if(decoded->colorspace==AVCOL_SPC_BT709){
            auto coeff=sws_getCoefficients(SWS_CS_ITU709);
            sws_setColorspaceDetails(scale,coeff,decoded->color_range==AVCOL_RANGE_JPEG,coeff,1,0,65536,65536);
        }
        check(sws_scale(scale,f->data,f->linesize,0,h,to,lines)==sh);
        if(div>1){
            small.assign(out->pixels.begin(),out->pixels.begin()+size_t(stride/4)*sh+64);
            blurScale=sws_getCachedContext(blurScale,sw,sh,AV_PIX_FMT_BGRA,dw,dh,AV_PIX_FMT_BGRA,SWS_BILINEAR,nullptr,nullptr,nullptr);
            check(blurScale!=nullptr);
            int dst=(dw*4+63)&~63;
            out->pixels.resize(size_t(dst/4)*dh+64);
            const uint8_t *src[]={reinterpret_cast<const uint8_t*>(small.data()),nullptr,nullptr,nullptr};
            to[0]=reinterpret_cast<uint8_t*>(out->pixels.data());
            int dest[]={dst,0,0,0};
            int r=sws_scale(blurScale,src,lines,0,sh,to,dest);
            check(r==dh);
            stride=dst;
        }
        if(stride!=dw*4) for(int y=1;y<dh;y++)
            memmove(out->pixels.data()+dw*y,to[0]+y*stride,dw*4);
        grade(*out,v);
        return out;
    }
};

// All PCM buffers stay owned by the playback thread until the driver marks them done.
struct Sound {
    struct Block {WAVEHDR hdr{};vector<short> samples;};
    std::deque<Block> buffers;
    HWAVEOUT handle=nullptr;
    int speed=0,rate=0,fmt=-1,channels=0;
    double gain=0,next=-1;
    bool tried=false;
    void clean(){
        while(!buffers.empty() && (buffers.front().hdr.dwFlags&WHDR_DONE)){
            waveOutUnprepareHeader(handle,&buffers.front().hdr,sizeof(WAVEHDR));
            buffers.pop_front();
        }
    }
    void reset(){
        if(handle){waveOutReset(handle);clean();}
        next=-1;gain=0;
    }
    ~Sound(){reset();if(handle) waveOutClose(handle);}
    void start(){
        if(tried) return;
        tried=true;
        WAVEFORMATEX wf{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        if(waveOutOpen(&handle,WAVE_MAPPER,&wf,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) handle=nullptr;
    }
    bool write(Clip &clip,double at,double elapsed,int tempo,int volume){
        auto f=clip.decoded;
        if(!volume && gain==0) {next=-1;return false;}
        start();
        if(!handle || f->sample_rate<=0 || f->sample_rate>384000 || f->nb_samples>192000) return false;
        clean();
        if(buffers.size()>=64 || at>elapsed+1.0) return false;
        int hz=f->sample_rate*tempo/100;
        if(!clip.resample || speed!=tempo || rate!=hz || fmt!=f->format || channels!=f->ch_layout.nb_channels){
            swr_free(&clip.resample);
            AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
            if(swr_alloc_set_opts2(&clip.resample,&stereo,AV_SAMPLE_FMT_S16,48000,&f->ch_layout,
                   AVSampleFormat(f->format),hz,0,nullptr)<0 || swr_init(clip.resample)<0) {
                swr_free(&clip.resample);return false;
            }
            speed=tempo;rate=hz;fmt=f->format;channels=f->ch_layout.nb_channels;
        }
        int count=swr_get_out_samples(clip.resample,f->nb_samples);
        if(count<=0 || count>384000) return false;
        if(next<elapsed || buffers.empty()) next=elapsed;
        int gap=clamp(int(round((at-next)*48000)),-count,48000);
        if(abs(gap)<240) gap=0;
        buffers.emplace_back();
        auto &b=buffers.back();
        b.samples.resize(2*(count+max(0,gap)));
        uint8_t *dst=reinterpret_cast<uint8_t*>(b.samples.data()+2*max(0,gap));
        int n=swr_convert(clip.resample,&dst,count,const_cast<const uint8_t**>(f->extended_data),f->nb_samples);
        if(n<=0 || n+gap<=0){buffers.pop_back();return false;}
        auto data=b.samples.data()+2*max(0,-gap);
        double desired=volume/100.;
        for(int i=0;i<n+gap;i++){
            gain+=clamp(desired-gain,-1./5760,1./5760);
            data[i*2]=short(data[i*2]*gain);
            data[i*2+1]=short(data[i*2+1]*gain);
        }
        b.hdr.lpData=reinterpret_cast<LPSTR>(data);
        b.hdr.dwBufferLength=(n+gap)*4;
        if(waveOutPrepareHeader(handle,&b.hdr,sizeof(b.hdr))!=MMSYSERR_NOERROR){buffers.pop_back();return false;}
        if(waveOutWrite(handle,&b.hdr,sizeof(b.hdr))!=MMSYSERR_NOERROR){
            waveOutUnprepareHeader(handle,&b.hdr,sizeof(b.hdr));buffers.pop_back();return false;
        }
        next+=(n+gap)/48000.;
        return true;
    }
};
}

namespace {
struct FutureFrame { double when,pos; ImagePtr image; };
}
Player::Player(HWND wnd,Str path,const Options &settings,double from,std::function<void(ImagePtr,const Options&)> sink):output(std::move(sink)),notify(wnd),desired(settings){
    if(output)presenter=std::thread(&Player::presentLoop,this);
    try {worker=std::thread(&Player::run,this,std::move(path),from);}
    catch(...){
        {std::lock_guard lock(presentGuard);presentQuit=true;}
        presentReady.notify_one();if(presenter.joinable())presenter.join();throw;
    }
}
Player::~Player(){
    {
        std::lock_guard lock(guard);
        bool fade=state.device && !desired.paused && desired.volume;
        stopAt=now()+(fade?.29:0);
        abortIO=!fade;
    }
    changed.notify_one();
    if(worker.joinable()) worker.join();
    {std::lock_guard lock(presentGuard);presentQuit=true;pendingImage.reset();}
    presentReady.notify_one();if(presenter.joinable())presenter.join();
}
void Player::publish(ImagePtr image,const Options &opt){
    if(!output)return;
    {std::lock_guard lock(presentGuard);pendingImage=std::move(image);pendingOptions=opt;}
    presentReady.notify_one();
}
void Player::presentLoop(){
    for(;;){
        ImagePtr image;Options opt;
        {std::unique_lock lock(presentGuard);
         presentReady.wait(lock,[&]{return presentQuit || pendingImage;});
         if(presentQuit)return;
         image=std::move(pendingImage);opt=pendingOptions;}
        output(std::move(image),opt);
    }
}
void Player::set(const Options &o){
    std::lock_guard lock(guard);
    if(o.paused && !desired.paused) pauseAt=now()+(state.device && desired.volume?.29:0);
    desired=o;
    changed.notify_one();
}
void Player::seek(double seconds){
    std::lock_guard lock(guard);target=max(0.,seconds);changed.notify_one();
}
Status Player::status(){std::lock_guard lock(guard);return state;}
ImagePtr Player::latest(){std::lock_guard lock(guard);pending=false;return frame;}

void Player::run(Str path,double from){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    bool hw;
    {std::lock_guard lock(guard);hw=desired.hw;}
    try {
        try {play(path,hw,from);}
        catch(MediaError e) {
            if(!hw || e.code==1 || abortIO) throw;
            play(path,false,status().position);
        }
    } catch(...) {
        int error=2;
        try {throw;} catch(MediaError e){error=e.code;} catch(...){}
        std::lock_guard lock(guard);
        if(!stopAt){state.err=error;PostMessageW(notify,FRAME_READY,0,0);}
    }
    CoUninitialize();
}
void Player::play(const Str &path,bool hw,double from){
    Options o;
    {std::lock_guard lock(guard);o=desired;}
    Clip c;
    c.open(path,abortIO,hw,o.quality<2?2:clamp(int(std::thread::hardware_concurrency()),2,6));
    Sound sound;
    Status s;
    s.duration=c.duration;s.audio=c.audio!=nullptr;
    s.width=c.video->width;s.height=c.video->height;
    std::deque<FutureFrame> queue;
    double base=0,minPos=0,last=-1,apos=0,startClock=0,lastQueued=-1,loopEnd=0;
    int bad=0,readCount=0;
    bool hadFrame=false;
    auto seekTo=[&](double pos){
        if(c.duration>0) pos=clamp(pos,0.,max(0.,c.duration-max(.08,c.step*2)));
        if(!c.rewindTo(pos)){check(c.rewindTo(0));pos=0;}
        minPos=pos; base=0;last=-1;apos=pos;startClock=0;lastQueued=-1;loopEnd=0;
        queue.clear();sound.reset();hadFrame=false;readCount=0;bad=0;
    };
    if(from>0) seekTo(from);
    // Present on a monotonic timeline. Decode a short distance ahead so audio
    // and the first frame of the following loop are ready before the boundary.
    auto service=[&](double until){
        std::unique_lock lock(guard);
        for(;;){
            double t=now();
            if(stopAt && t>=stopAt) return -1;
            bool repaint=o.quality!=desired.quality || !(o.fx==desired.fx);
            bool restart=target>=0 || o.speed!=desired.speed;
            o=desired;
            if(stopAt || o.paused) o.volume=0;
            if(restart || (repaint && o.paused)){
                double pos=target>=0?target:s.position;
                target=-1;lock.unlock();seekTo(pos);return 1;
            }
            if(o.paused && t>=pauseAt && frame && hadFrame && !stopAt && startClock && queue.empty()){
                sound.reset();
                changed.wait(lock,[&]{return stopAt || !desired.paused || target>=0 ||
                    o.quality!=desired.quality || !(o.fx==desired.fx) || o.speed!=desired.speed;});
                if(!stopAt && !desired.paused && target<0) target=s.position;
                continue;
            }
            double elapsed=startClock?t-startClock:0;
            while(!queue.empty() && (queue.front().when<=elapsed+.0005 || (o.paused && t>=pauseAt))){
                s.position=queue.front().pos;
                frame=std::move(queue.front().image);
                queue.pop_front();s.frames++;state=s;
                publish(frame,o);
                if(!pending) pending=PostMessageW(notify,FRAME_READY,0,0)!=0;
            }
            if(o.paused && t>=pauseAt && frame && hadFrame && !stopAt) continue;
            if(!startClock || elapsed>=until-.0005) return 0;
            double wait=queue.empty()?until:min(until,queue.front().when);
            changed.wait_for(lock,std::chrono::duration<double>(clamp(wait-elapsed,.0002,.25)));
        }
    };
    while(true){
        int action=service(0);
        if(action<0) return;
        if(action>0) continue;
        bool end=!c.read();
        if(++readCount>10000) throw MediaError{2};
        bool reset=false;
        for(int pass=0;pass<2 && !reset;pass++){
            if(!end && c.pkt->stream_index!=(pass?c.ai:c.vi)) continue;
            auto decoder=pass?c.audio:c.video;
            if(!decoder) continue;
            if(pass && !o.volume && !sound.gain) continue;
            // Preserve all reference pictures. Only discard expendable pictures
            // when the source substantially exceeds the display budget.
            if(!pass){
                bool cheap=o.quality==0 && o.speed/100.>=c.step*modes[0].fps*2.5;
                bool canSkip=decoder->codec_id==AV_CODEC_ID_H264 || decoder->codec_id==AV_CODEC_ID_HEVC;
                decoder->skip_frame=cheap && canSkip?AVDISCARD_NONREF:AVDISCARD_DEFAULT;
            }
            if(avcodec_send_packet(decoder,end?nullptr:c.pkt)<0){
                if(!pass && ++bad>12) throw MediaError{2};
                continue;
            }
            while(avcodec_receive_frame(decoder,c.decoded)==0){
                double tempo=o.speed/100.;
                if(pass){
                    double at=c.pts(c.ai,apos);
                    apos=at+c.decoded->nb_samples/double(max(1,c.decoded->sample_rate));
                    if(apos<minPos || at>last+2.) continue;
                    if(!startClock) startClock=now()+.025;
                    double due=base+(at-minPos)/tempo;
                    if(sound.write(c,due,now()-startClock,o.speed,o.volume)) s.audioBlocks++;
                    s.device=sound.handle!=nullptr;
                    continue;
                }
                bad=0;readCount=0;
                double pos=c.pts(c.vi,last<0?0:last+c.step);
                if(last>=0 && (pos<=last || pos-last>8)) pos=last+c.step;
                if(last<0 && pos>minPos+10) pos=minPos;
                last=pos;
                if(pos+c.step*.5<minPos) continue;
                if(!startClock) startClock=now()+.018;
                double due=base+max(0.,pos-minPos)/tempo;
                loopEnd=due+c.step/tempo;
                auto q=modes[o.quality];
                if(hadFrame && due-lastQueued<1./q.fps-.0006) continue;
                double lead=s.audio && o.volume?.105:.025;
                if(queue.size()>=size_t(o.quality==3?3:2)) lead=0;
                action=service(due-lead);
                if(action<0) return;
                if(action>0){reset=true;break;}
                if(hadFrame && due<now()-startClock-.09) {
                    // Avoid starvation when even decoding cannot keep real time.
                    if(due-lastQueued<.25)continue;
                    startClock=now()-due;
                    sound.reset();
                }
                q=modes[o.quality];
                auto fx=o.quality && o.fx.enabled?o.fx:Visual{};
                auto image=c.convert(q,fx);
                s.hardware=c.decoded->format==AV_PIX_FMT_D3D11;
                if(!hadFrame && now()-startClock-due>.10) startClock=now()-due;
                queue.push_back({due,pos,std::move(image)});
                hadFrame=true;lastQueued=due;
            }
        }
        if(reset) continue;
        if(end){
            if(last<0 || !hadFrame){
                if(minPos>0){seekTo(0);continue;}
                throw MediaError{2};
            }
            check(c.rewindTo(0));
            s.loops++;
            if(c.duration>last && c.duration-last<.15)
                loopEnd=base+(c.duration-minPos)/(o.speed/100.);
            base=loopEnd;minPos=0;last=-1;apos=0;
            readCount=0;
        }
    }
}

Thumbnails::Thumbnails(HWND w):notify(w){worker=std::thread(&Thumbnails::run,this);}
Thumbnails::~Thumbnails(){
    {std::lock_guard lock(guard);quit=true;}
    ready.notify_one();worker.join();
}
void Thumbnails::clear(){std::lock_guard lock(guard);images.clear();waiting.clear();cache.clear();}
ImagePtr Thumbnails::get(const Str &path){
    std::lock_guard lock(guard);
    if(auto it=images.find(path);it!=images.end()) return it->second;
    if(waiting.size()<48 && std::find(waiting.begin(),waiting.end(),path)==waiting.end()){
        waiting.push_back(path);ready.notify_one();
    }
    return {};
}
void Thumbnails::run(){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    for(;;){
        Str p;
        {
            std::unique_lock lock(guard);
            ready.wait(lock,[&]{return quit || !waiting.empty();});
            if(quit) return;
            p=waiting.front();
        }
        ImagePtr image;
        try {
            Clip c;c.open(p,quit,false,1,false);
            if(c.duration>2) c.rewindTo(min(8.,c.duration*.25));
            for(int i=0;i<240 && !quit;i++){
                bool ok=c.read();
                if(ok && c.pkt->stream_index!=c.vi) continue;
                if(avcodec_send_packet(c.video,ok?c.pkt:nullptr)<0) break;
                if(avcodec_receive_frame(c.video,c.decoded)==0){
                    image=c.convert({320,180,1,L""},{});break;
                }
                if(!ok) break;
            }
        }catch(...){}
        std::lock_guard lock(guard);
        if(!waiting.empty() && waiting.front()==p){
            waiting.pop_front();
            if(cache.size()>=40){images.erase(cache.front());cache.pop_front();}
            images[p]=std::move(image);cache.push_back(p);
            PostMessageW(notify,THUMB_READY,0,0);
        }
    }
}
}
