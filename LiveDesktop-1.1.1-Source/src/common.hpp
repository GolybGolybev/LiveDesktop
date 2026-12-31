#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <wtsapi32.h>
#include <psapi.h>
#include <mmsystem.h>
#include <atomic>
#include <cmath>
#include <chrono>
#include <thread>
#include <condition_variable>
#include <mutex>
#include <memory>
#include <deque>
#include <algorithm>
#include <vector>
#include <array>
#include <functional>
#include <string>
#include <map>
#include <random>
#include <stdexcept>
#include <utility>
#include <cwctype>
#include <cstdio>

namespace ld {
using Str = std::wstring;
using std::vector;
using std::clamp;
using std::max;
using std::min;
using std::to_wstring;
using Clock = std::chrono::steady_clock;
inline double now(){ return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }
inline Str lower(Str s){ if(!s.empty()) CharLowerBuffW(s.data(),DWORD(s.size())); return s; }
inline Str titleOf(const Str &p){
    auto start=p.find_last_of(L"\\/")+1;
    return p.substr(start,p.rfind(L'.')-start);
}
inline std::string utf8(const Str &s){
    int len=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string out(len,0);
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),out.data(),len,nullptr,nullptr);
    return out;
}
inline bool localVideo(const Str &p){
    if(p.size()<7 || p.size()>32760 || !iswalpha(p[0]) || p[1]!=L':' || p[2]!=L'\\'
        || p.find(L':',2)!=Str::npos || p.find(L'\0')!=Str::npos) return false;
    auto dot=p.rfind(L'.');
    if(dot==Str::npos) return false;
    auto ext=lower(p.substr(dot));
    if(ext!=L".mp4" && ext!=L".webm" && ext!=L".mov" && ext!=L".mkv" && ext!=L".avi") return false;
    auto type=GetDriveTypeW(p.substr(0,3).c_str());
    return type==DRIVE_FIXED || type==DRIVE_REMOVABLE || type==DRIVE_RAMDISK || type==DRIVE_CDROM;
}
constexpr UINT FRAME_READY=WM_APP+10, THUMB_READY=WM_APP+11, TRAY=WM_APP+12;
struct Quality {int w,h,fps;const wchar_t *name;};
constexpr Quality modes[]={{854,480,15,L"POTATO MODE"},{1280,720,24,L"LOW"},
                           {1920,1080,30,L"BALANCED"},{3840,2160,60,L"ULTRA"}};
struct Visual {
    int brightness=0,contrast=100,saturation=100,warmth=0,dim=0,blur=0;
    int zoom=100,x=0,y=0;
    bool enabled=false,mirror=false,mono=false;
    bool operator==(const Visual&) const = default;
};
struct Options {
    int quality=0,volume=0,speed=100,fit=2;
    bool hw=true,paused=false;
    Visual fx;
};
struct Frame {
    int w,h,originalW,originalH;
    double aspect;
    vector<uint32_t> pixels;
    Frame(int w,int h,int ow,int oh,double ratio):w(w),h(h),originalW(ow),originalH(oh),aspect(ratio),pixels(size_t(w)*h){}
    void draw(HDC dc,RECT r,const Options &opt,bool preview=false,bool cover=false) const {
        int W=r.right-r.left,H=r.bottom-r.top;
        if(W<=0 || H<=0) return;
        double dw=W,dh=H;
        int fit=cover && opt.fit!=0?2:opt.fit;
        if(fit==1 || fit==2){
            dh=fit==1?min(double(H),W/aspect):max(double(H),W/aspect);
            dw=dh*aspect;
        }else if(fit==3){
            dh=originalH;
            if(preview) dh*=double(H)/max(1,GetSystemMetrics(SM_CYSCREEN));
            dw=dh*aspect;
        }
        auto fx=opt.quality && opt.fx.enabled?opt.fx:Visual{};
        if(cover) fx.zoom=max(100,fx.zoom);
        int width=clamp(int(round(dw*fx.zoom/100)),1,1000000);
        int height=clamp(int(round(dh*fx.zoom/100)),1,1000000);
        int x=(W-width)/2+fx.x*W/100,y=(H-height)/2+fx.y*H/100;
        if(cover){
            x=clamp(x,W-width,0);
            y=clamp(y,H-height,0);
        }
        int saved=SaveDC(dc);
        IntersectClipRect(dc,r.left,r.top,r.right,r.bottom);
        if(x>0||y>0||x+width<W||y+height<H) {
            int s=SaveDC(dc);
            ExcludeClipRect(dc,r.left+x,r.top+y,r.left+x+width,r.top+y+height);
            FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
            RestoreDC(dc,s);
        }
        BITMAPINFO bi{};
        bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,r.left+x,r.top+y,width,height,0,0,w,h,pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
        RestoreDC(dc,saved);
    }
};
using ImagePtr=std::shared_ptr<Frame>;
struct Status {
    double position=0,duration=0;
    int loops=0,frames=0,audioBlocks=0,err=0,width=0,height=0;
    bool hardware=false,audio=false,device=false;
};
}
