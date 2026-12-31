#include "media.hpp"
#include "config.hpp"
#include "shell.hpp"
#include <iostream>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

using namespace ld;
static int fails=0;
void test(bool ok,const char *label){
    std::cout<<(ok?"PASS ":"FAIL ")<<label<<std::endl;
    if(!ok) fails++;
}
bool waitFor(std::function<bool()> predicate,double timeout=6.){
    auto start=now();
    while(!predicate() && now()-start<timeout) {
        MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
        Sleep(10);
    }
    return predicate();
}
// Inspect the H.264 decoder's actual list of candidate formats. This tests
// build configuration independently from the host's D3D device/driver.
bool offersD3D11(const Str &file){
    AVFormatContext *fmt=nullptr;
    if(avformat_open_input(&fmt,utf8(file).c_str(),nullptr,nullptr)<0)return false;
    bool offered=false;
    int index=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);
    if(index>=0){
        auto par=fmt->streams[index]->codecpar;
        auto dec=avcodec_find_decoder(par->codec_id);
        auto ctx=avcodec_alloc_context3(dec);
        auto pkt=av_packet_alloc();
        avcodec_parameters_to_context(ctx,par);
        ctx->opaque=&offered;ctx->thread_count=1;
        ctx->get_format=[](AVCodecContext *ctx,const AVPixelFormat *list){
            for(auto p=list;*p!=AV_PIX_FMT_NONE;p++)
                if(*p==AV_PIX_FMT_D3D11)*static_cast<bool*>(ctx->opaque)=true;
            return avcodec_default_get_format(ctx,list);
        };
        if(avcodec_open2(ctx,dec,nullptr)>=0){
            while(av_read_frame(fmt,pkt)>=0){
                if(pkt->stream_index==index){avcodec_send_packet(ctx,pkt);break;}
                av_packet_unref(pkt);
            }
        }
        av_packet_free(&pkt);avcodec_free_context(&ctx);
    }
    avformat_close_input(&fmt);
    return offered;
}
int wmain(int argc,wchar_t **argv){
    if(argc<2) return 2;
    Str root=argv[1],path=root+L"Тест 60.mp4";
    auto ui=CreateWindowExW(0,L"STATIC",L"",0,0,0,32,32,HWND_MESSAGE,nullptr,nullptr,nullptr);
    if(argc==3){
        Config seed;seed.quality=1;
        for(auto p:{L"Тест 60.mp4",L"check.webm",L"check.avi",L"check.mov",L"check.mkv"})seed.add(root+p);
        seed.lists.push_back({L"Demo",{0,2,1},10});seed.library[0].favorite=true;
        seed.record(0);
        return seed.save(argv[2])?0:1;
    }
    test(offersD3D11(path),"H.264 decoder offers D3D11 output format");
    test(gameRunning(L"unrelated_app_42.exe, test.exe") && !gameRunning(L"unused_42.exe"),"user game name detection");
    {
        DWORD flags=ABS_ALWAYSONTOP;
        struct Shell {
            static UINT_PTR CALLBACK message(DWORD msg,APPBARDATA *data){
                auto &flags=*reinterpret_cast<DWORD*>(data->hWnd);
                if(msg==ABM_GETSTATE)return flags;
                if(msg!=ABM_SETSTATE)return 0;
                flags=DWORD(data->lParam);
                return TRUE;
            }
        };
        HWND bar=reinterpret_cast<HWND>(&flags);
        Taskbar tb;
        test(tb.sync(bar,true,Shell::message) && tb.owned && flags==(ABS_ALWAYSONTOP|ABS_AUTOHIDE),"enable auto-hide and preserve other shell flags");
        test(tb.sync(bar,true,Shell::message) && !tb.sync(nullptr,false,Shell::message) && tb.owned,"keep restoration pending when Explorer unavailable");
        test(tb.sync(bar,false,Shell::message) && !tb.owned && flags==ABS_ALWAYSONTOP,"restore original taskbar after reconnection");
        flags=ABS_AUTOHIDE;
        test(tb.sync(bar,true,Shell::message) && !tb.owned && tb.sync(bar,false,Shell::message) && flags==ABS_AUTOHIDE,"preserve pre-existing auto-hide");
        Frame f(16,9,16,9,16./9);
        std::fill(f.pixels.begin(),f.pixels.end(),0xffffff);
        auto screen=GetDC(nullptr);
        auto dc=CreateCompatibleDC(screen);
        auto bitmap=CreateCompatibleBitmap(screen,100,100);
        auto old=SelectObject(dc,bitmap);
        Options opt;opt.quality=1;opt.fx.enabled=true;opt.fx.zoom=40;opt.fx.x=80;opt.fx.y=-70;
        bool filled=true;
        for(int fit=0;fit<4;fit++){
            opt.fit=fit;
            PatBlt(dc,0,0,100,100,BLACKNESS);
            f.draw(dc,{0,0,100,100},opt,false,true);
            for(int x:{0,99})for(int y:{0,99})filled &= GetPixel(dc,x,y)==RGB(255,255,255);
        }
        test(filled,"coverage at all four corners for all display modes");
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
    }
    Config a,b;
    test(a.add(path)==0 && a.add(path)==0 && a.add(root+L"check.mkv")==1 &&
        a.add(L"https://invalid/video.mp4")==-1 && a.add(L"\\\\host\\share\\a.mp4")==-1,"local paths, references, deduplication");
    if(a.library.size()!=2) return 2;
    a.library[0].volume=72;a.library[0].fx.blur=38;
    a.library[1].volume=16;a.library[1].favorite=true;
    a.lists.push_back({L"Ночь",{1,0},15});a.activeList=0;a.hideTaskbar=true;a.games=L"game.exe";
    a.record(1);a.record(0);a.english=true;a.quality=2;
    test(a.save(root+L"saved.ldc")&&b.read(root+L"saved.ldc")&&b.current==0&&b.hideTaskbar&&b.games==a.games&&b.english&&b.quality==2&&
        b.library[0].volume==72&&b.library[1].volume==16&&b.library[1].favorite&&
        b.library[0].fx.blur==38&&b.lists[0].items[0]==1&&b.history[0]==0,"atomic configuration roundtrip");
    test(!b.read(root+L"bad.mp4")&&b.library.size()==2,"reject truncated import without changing library");
    b.remove(0);
    test(b.current==-1 && b.history.size()==1 && b.lists[0].items==vector<int>{0},"index repair after removal");
    Options o;o.hw=false;o.volume=0;
    for(auto name:{L"check.avi",L"check.mov",L"check.mkv",L"check.webm",L"Тест 60.mp4"}){
        Player p(ui,root+name,o);
        bool frames=waitFor([&]{return p.status().frames>=5 || p.status().err;});
        auto f=p.latest();
        std::cout<<"file "<<utf8(name)<<" frames="<<p.status().frames<<" error="<<p.status().err<<std::endl;
        test(frames && f && f->w<=854 && f->h==480 && p.status().audio && p.status().duration>1.4,"decode, 480p scaling, audio track");
    }
    {
        std::atomic<int> delivered{0};
        Player p(ui,path,o,0,[&](ImagePtr f,const Options&){if(f)++delivered;});
        test(waitFor([&]{return delivered.load()>=2;}),"direct frame sink starts");
        int before=delivered.load();
        Sleep(650); // deliberately do not pump the UI queue
        test(delivered.load()>before,"direct sink progresses while UI is blocked");
    }
    {
        Player missing(ui,root+L"missing.mp4",o);
        test(waitFor([&]{return missing.status().err==1;}),"missing video handled");
        Player p(ui,root+L"bad.mp4",o);
        test(waitFor([&]{return p.status().err!=0;})&&!p.latest(),"corrupt video handled");
    }
    {
        Thumbnails t(ui);
        test(waitFor([&]{return t.get(path)!=nullptr;}) && t.get(path)->w==320,"asynchronous preview frame");
    }
    {
        o.volume=100;
        Player p(ui,path,o);
        test(waitFor([&]{return p.status().frames>=4;}),"play with audio");
        auto s=p.status();
        auto start=now();
        bool looped=waitFor([&]{return p.status().loops>=1 && p.status().position<.4;});
        auto elapsed=now()-start;
        auto e=p.status();
        std::cout<<"loop="<<e.loops<<" frames="<<e.frames<<" audio="<<e.audioBlocks<<" elapsed="<<elapsed<<std::endl;
        test(looped && e.frames>s.frames && e.frames-s.frames<=int(15*elapsed)+3,"continuous loop, FPS cap");
        test(e.device && e.audioBlocks>=12,"waveOut opened, audio writes accepted");
        o.volume=25;p.set(o);Sleep(850);
        o.volume=0;p.set(o);Sleep(400);
        int blocks=p.status().audioBlocks;Sleep(300);
        test(p.status().audioBlocks==blocks,"fade finishes, muted audio writes stop");
        o.paused=true;p.set(o);Sleep(400);s=p.status();Sleep(280);
        test(p.status().frames==s.frames,"pause stops presentation");
        p.seek(.65);
        test(waitFor([&]{return std::abs(p.status().position-.65)<.07;}),"seek while paused");
        o.quality=1;o.speed=150;o.fx.enabled=true;o.fx.mono=true;o.fx.blur=20;o.fx.mirror=true;
        o.paused=false;p.set(o);
        test(waitFor([&]{auto f=p.latest();return f && f->w==1280;}),"resume + LOW + effects");
        auto f=p.latest();
        if(f) test(std::all_of(f->pixels.begin(),f->pixels.begin()+f->w*f->h,
          [](auto pixel){return (pixel&255)==((pixel>>8)&255) && (pixel&255)==((pixel>>16)&255);}),"monochrome pixel check");
        int loops=p.status().loops;
        test(waitFor([&]{return p.status().loops>loops;},2.),"150% playback reaches next loop");
    }
    {
        WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=Desktop::proc;wc.lpszClassName=L"LD.Surface";
        RegisterClassW(&wc);
        auto h=CreateWindowW(L"STATIC",L"Test parent",WS_POPUP,10,10,800,600,nullptr,nullptr,wc.hInstance,nullptr);
        Desktop d;d.parent=h;
        auto child=CreateWindowW(wc.lpszClassName,L"",WS_CHILD,0,0,800,600,h,nullptr,wc.hInstance,&d);
        d.surfaces.push_back(child);d.clear();
        test(child && !IsWindow(child) && IsWindow(h),"surface cleanup preserves test parent");
        DestroyWindow(h);
    }
    {
        auto millis=[]{
            FILETIME c,e,k,u;
            GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u);
            auto count=[](FILETIME t){return ((ULONGLONG(t.dwHighDateTime)<<32)|t.dwLowDateTime);};
            return (count(k)+count(u))/10000;
        };
        for(int i=0;i<4;i++){
            Options q;q.hw=false;q.quality=i;
            q.fx.enabled=true;q.fx.mono=i==0;
            Player p(ui,root+L"uhd.mp4",q);
            bool playing=waitFor([&]{return p.status().frames>1 || p.status().err;},10);
            auto f=p.latest();
            test(playing && f && f->w<=modes[i].w && f->h==modes[i].h && p.status().width==3840,
                "4K source and preset output dimensions");
            if(!f)continue;
            if(!i)test(std::any_of(f->pixels.begin(),f->pixels.begin()+f->w*f->h,
               [](auto pixel){return (pixel&255)!=((pixel>>8)&255);}),"POTATO bypasses enabled effects");
            auto start=now();auto t=millis();int frame=p.status().frames;
            Sleep(1500);
            auto cpu=millis()-t;double elapsed=now()-start;
            auto actual=p.status().frames-frame;
            std::cout<<"profile="<<i<<" size="<<f->w<<"x"<<f->h<<" dt="<<elapsed<<" frames="<<actual
                <<" CPU_ms="<<cpu<<std::endl;
            test(actual>0 && actual<=modes[i].fps*elapsed+2,"presented FPS within profile budget");
        }
    }
    {
        Options q;q.hw=true;
        Player p(ui,path,q);
        test(waitFor([&]{return p.status().frames>=5;},8),"automatic decoder selection with software fallback");
        std::cout<<"hardware="<<p.status().hardware<<std::endl;
    }
    DestroyWindow(ui);
    std::cout<<"FAILURES "<<fails<<std::endl;
    return fails?1:0;
}
