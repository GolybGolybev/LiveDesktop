#pragma once
#include "common.hpp"
#include <pdh.h>
namespace ld {
struct Screen {RECT bounds,work;Str id;bool primary;};
vector<Screen> screens();
// Own only the auto-hide bit when we changed it from off to on.
struct Taskbar {
    bool active=false,owned=false;
    bool sync(HWND bar,bool enable,decltype(&SHAppBarMessage) send=SHAppBarMessage);
};
struct Desktop {
    Taskbar taskbar;
    HWND parent=nullptr,icons=nullptr;
    vector<HWND> surfaces;
    std::recursive_mutex renderGuard;
    ImagePtr frame;
    bool directEnabled=false,cover=false;
    void enableDirect(bool enabled);
    void present(ImagePtr,const Options&);
    void setCover(bool);
    void resetFrame();
    Options view;
    bool layered=false;
    double retry=0;
    ~Desktop(){clear();}
    bool attach(const vector<Screen>&,const Str&);
    void clear();
    void show(ImagePtr image,const Options&);
    bool alive() const;
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
};
struct Focus {
    bool desktop=false,fullscreen=false,covered=false,battery=false;
};
Focus focus(const vector<Screen>&,const Str&,bool);
struct Metrics {
    ULONGLONG prevSystem=0,prevIdle=0,prevProc=0;
    int cpu=-1,total=-1,ram=0,gpu=-1;
    PDH_HQUERY query=nullptr;
    PDH_HCOUNTER counter=nullptr;
    bool tried=false;
    void sample(bool);
    ~Metrics();
};
bool startup(bool write=false,bool value=false);
Str appPath();
bool gameRunning(const Str &names);
}
