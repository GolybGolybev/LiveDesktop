#include "shell.hpp"
#include <pdhmsg.h>
#include <tlhelp32.h>
namespace ld {
namespace {
bool cls(HWND w,const wchar_t *match){
    wchar_t name[96]{};
    return GetClassNameW(w,name,96) && wcscmp(name,match)==0;
}
bool selected(const Screen &s,const Str &id,const vector<Screen> &list) {
    return id.empty() || id==L"*" || id==s.id ||
       (s.primary && std::none_of(list.begin(),list.end(),[&](auto &m){return m.id==id;}));
}
struct ShellView { HWND icons{},behind{};DWORD explorer{}; };
BOOL CALLBACK findView(HWND top,LPARAM lp){
    auto &v=*reinterpret_cast<ShellView*>(lp);
    DWORD pid=0;GetWindowThreadProcessId(top,&pid);
    if(pid!=v.explorer) return TRUE;
    HWND view=FindWindowExW(top,nullptr,L"SHELLDLL_DefView",nullptr);
    if(!view) return TRUE;
    v.icons=view;
    HWND sibling=top;
    while((sibling=FindWindowExW(nullptr,sibling,L"WorkerW",nullptr))){
        GetWindowThreadProcessId(sibling,&pid);
        if(pid==v.explorer && IsWindowVisible(sibling) && !FindWindowExW(sibling,nullptr,L"SHELLDLL_DefView",nullptr)){
            v.behind=sibling;break;
        }
    }
    return FALSE;
}
}
vector<Screen> screens(){
    vector<Screen> list;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR h,HDC,LPRECT,LPARAM lp)->BOOL {
        MONITORINFOEXW info{};info.cbSize=sizeof(info);
        if(GetMonitorInfoW(h,&info)) reinterpret_cast<vector<Screen>*>(lp)->push_back(
            {info.rcMonitor,info.rcWork,info.szDevice,!!(info.dwFlags&MONITORINFOF_PRIMARY)});
        return TRUE;
    },LPARAM(&list));
    std::sort(list.begin(),list.end(),[](auto &a,auto &b){return a.id<b.id;});
    return list;
}
bool Taskbar::sync(HWND bar,bool enable,decltype(&SHAppBarMessage) send){
    if(!enable && !owned){active=false;return true;}
    if(!bar)return false;
    APPBARDATA data{sizeof(data)};
    data.hWnd=bar;
    DWORD state=DWORD(send(ABM_GETSTATE,&data));
    if(bool(state & ABS_AUTOHIDE)!=enable){
        data.lParam=enable ? state|ABS_AUTOHIDE : state & ~DWORD(ABS_AUTOHIDE);
        if(!send(ABM_SETSTATE,&data))return false;
        // Keep ownership across Explorer recreation and failed restore attempts.
        if(enable)owned=true;
        if(bool(send(ABM_GETSTATE,&data)&ABS_AUTOHIDE)!=enable)return false;
    }
    active=enable;
    if(!enable)owned=false;
    return true;
}
bool Desktop::alive() const {
    if(!IsWindow(parent)|| !IsWindow(icons)||surfaces.empty() || !IsWindowVisible(parent)) return false;
    for(auto h:surfaces) if(!IsWindow(h)||GetParent(h)!=parent ||
        reinterpret_cast<Desktop*>(GetWindowLongPtrW(h,GWLP_USERDATA))!=this) return false;
    if(layered && GetParent(icons)!=parent) return false;
    return true;
}
void Desktop::clear(){
    std::lock_guard lock(renderGuard);
    directEnabled=false;
    for(auto h:surfaces) if(IsWindow(h) && GetWindowLongPtrW(h,GWLP_USERDATA)==LONG_PTR(this)) DestroyWindow(h);
    surfaces.clear();
    if(parent && IsWindow(parent)) RedrawWindow(parent,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE);
    parent=nullptr;icons=nullptr;
}
bool Desktop::attach(const vector<Screen> &list,const Str &monitor){
    std::lock_guard lock(renderGuard);
    clear(); retry=now()+4;
    HWND prog=FindWindowW(L"Progman",nullptr);
    if(!prog || list.empty()) return false;
    DWORD_PTR ignored=0;
    for(LPARAM arg:{0,1})
        SendMessageTimeoutW(prog,0x052C,0xD,arg,SMTO_ABORTIFHUNG|SMTO_NORMAL,500,&ignored);
    ShellView v;
    GetWindowThreadProcessId(prog,&v.explorer);
    EnumWindows(findView,LPARAM(&v));
    if(!v.icons) return false;
    icons=v.icons;
    // Raised desktop (Windows 11): DefView and the wallpaper WorkerW share Progman.
    // The alpha-enabled child must sit between those two windows.
    layered=GetParent(icons)==prog && ((GetWindowLongPtrW(prog,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)
                                    || FindWindowExW(prog,nullptr,L"WorkerW",nullptr));
    if(layered) parent=prog;
    else if(v.behind) parent=v.behind;
    else if(GetParent(icons)==prog){parent=prog;layered=true;}
    if(!parent) return false;
    vector<RECT> rects;
    if(monitor==L"*") {
        RECT all=list[0].bounds;
        for(auto &s:list) UnionRect(&all,&all,&s.bounds);
        rects.push_back(all);
    }else for(auto &s:list) if(selected(s,monitor,list)) rects.push_back(s.bounds);

    for(auto r:rects){
        MapWindowPoints(nullptr,parent,(POINT*)&r,2);
        DWORD ex=WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|(layered?WS_EX_LAYERED:0);
        auto h=CreateWindowExW(ex,L"LD.Surface",L"",WS_CHILD|WS_CLIPSIBLINGS,
           r.left,r.top,r.right-r.left,r.bottom-r.top,parent,nullptr,GetModuleHandleW(nullptr),this);
        if(!h){clear();return false;}
        surfaces.push_back(h);
        if(layered && !SetLayeredWindowAttributes(h,0,255,LWA_ALPHA)){clear();return false;}
        if(!SetWindowPos(h,layered?icons:HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW)){
            clear();return false;
        }
    }
    directEnabled=alive();
    return directEnabled;
}
void Desktop::show(ImagePtr image,const Options &opt){
    std::lock_guard lock(renderGuard);
    frame=std::move(image);view=opt;
    for(auto h:surfaces) if(IsWindow(h)) InvalidateRect(h,nullptr,FALSE);
}
void Desktop::enableDirect(bool enabled){std::lock_guard lock(renderGuard);directEnabled=enabled;}
void Desktop::resetFrame(){std::lock_guard lock(renderGuard);frame.reset();}
void Desktop::setCover(bool value){std::lock_guard lock(renderGuard);cover=value;}
void Desktop::present(ImagePtr image,const Options &opt){
    // Called on the presentation worker, not the control-window message queue.
    std::lock_guard lock(renderGuard);
    if(!directEnabled || !image)return;
    frame=std::move(image);view=opt;
    for(HWND h:surfaces){
        if(!IsWindow(h))continue;
        HDC dc=GetDC(h);
        if(!dc)continue;
        RECT r{};
        if(GetClientRect(h,&r))frame->draw(dc,r,view,false,cover);
        GdiFlush();ReleaseDC(h,dc);
    }
}
LRESULT CALLBACK Desktop::proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE) SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCT*>(l)->lpCreateParams));
    if(m==WM_NCHITTEST) return HTTRANSPARENT;
    if(m==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if(m==WM_ERASEBKGND) return TRUE;
    if(m==WM_PAINT){
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);
        auto d=reinterpret_cast<Desktop*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        RECT r;GetClientRect(h,&r);
        if(d){
            std::lock_guard lock(d->renderGuard);
            if(d->frame)d->frame->draw(dc,r,d->view,false,d->cover);
            else FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
        }else FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(h,&ps);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}

namespace {
bool shellWindow(HWND h){
    return h==GetShellWindow()||cls(h,L"Progman")||cls(h,L"WorkerW")||cls(h,L"SHELLDLL_DefView");
}
bool visibleRect(HWND h,RECT &r){
    if(!h||!IsWindowVisible(h)||IsIconic(h)||shellWindow(h)||
       cls(h,L"Shell_TrayWnd")||cls(h,L"Shell_SecondaryTrayWnd")) return false;
    DWORD cloaked=0;
    if(SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) && cloaked) return false;
    if(FAILED(DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r)))) return GetWindowRect(h,&r);
    return true;
}
BOOL CALLBACK subtractWindow(HWND h,LPARAM p){
    RECT r{};
    if(!visibleRect(h,r) || GetWindowLongPtrW(h,GWL_EXSTYLE)&(WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_LAYERED)) return TRUE;
    HRGN desktop=reinterpret_cast<HRGN>(p);
    auto region=CreateRectRgnIndirect(&r);
    int left=CombineRgn(desktop,desktop,region,RGN_DIFF);
    DeleteObject(region);
    return left!=NULLREGION;
}
ULONGLONG ticks(FILETIME f){return (ULONGLONG(f.dwHighDateTime)<<32)|f.dwLowDateTime;}
}
Focus focus(const vector<Screen>& list,const Str &monitor,bool cover){
    Focus f;
    SYSTEM_POWER_STATUS power{};
    f.battery=GetSystemPowerStatus(&power) && power.ACLineStatus==0;
    HWND fg=GetForegroundWindow();
    f.desktop=shellWindow(fg);
    RECT r{};
    if(visibleRect(fg,r)) for(auto &m:list){
        auto b=m.bounds;
        if(r.left<=b.left+1 && r.top<=b.top+1 && r.right>=b.right-1 && r.bottom>=b.bottom-1)
            f.fullscreen=true;
    }
    QUERY_USER_NOTIFICATION_STATE state{};
    if(SUCCEEDED(SHQueryUserNotificationState(&state)) && state==QUNS_RUNNING_D3D_FULL_SCREEN) f.fullscreen=true;
    if(cover && !f.desktop && !list.empty()){
        auto area=CreateRectRgn(0,0,0,0);
        for(auto &s:list) if(selected(s,monitor,list)){
            RECT work=s.work;InflateRect(&work,-2,-2);
            auto add=CreateRectRgnIndirect(&work);
            CombineRgn(area,area,add,RGN_OR);DeleteObject(add);
        }
        EnumWindows(subtractWindow,LPARAM(area));
        f.covered=GetRgnBox(area,&r)==NULLREGION;
        DeleteObject(area);
    }
    return f;
}
Metrics::~Metrics(){if(query) PdhCloseQuery(query);}
void Metrics::sample(bool show){
    FILETIME i{},k{},u{},c{},e{},pk{},pu{};
    if(GetSystemTimes(&i,&k,&u) && GetProcessTimes(GetCurrentProcess(),&c,&e,&pk,&pu)){
        auto system=ticks(k)+ticks(u),idle=ticks(i),proc=ticks(pk)+ticks(pu);
        if(prevSystem && system>prevSystem) {
            double unit=100./double(system-prevSystem);
            cpu=clamp(int(round((proc-prevProc)*unit)),0,100);
            total=clamp(100-int(round((idle-prevIdle)*unit)),0,100);
        }
        prevSystem=system;prevIdle=idle;prevProc=proc;
    }
    if(!show){
        if(query){PdhCloseQuery(query);query=nullptr;counter=nullptr;tried=false;gpu=-1;}
        return;
    }
    PROCESS_MEMORY_COUNTERS pm{};
    if(GetProcessMemoryInfo(GetCurrentProcess(),&pm,sizeof(pm))) ram=int(pm.WorkingSetSize>>20);
    if(!tried){
        tried=true;
        if(PdhOpenQueryW(nullptr,0,&query)==ERROR_SUCCESS)
            PdhAddEnglishCounterW(query,LR"(\GPU Engine(*)\Utilization Percentage)",0,&counter);
    }
    if(!counter || PdhCollectQueryData(query)!=ERROR_SUCCESS) return;
    DWORD size=0,count=0;
    if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&count,nullptr)!=PDH_STATUS(PDH_MORE_DATA) || size>16777216) return;
    vector<BYTE> buffer(size);
    auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    Str pid=L"pid_"+to_wstring(GetCurrentProcessId())+L"_";
    gpu=-1;
    if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&count,items)==ERROR_SUCCESS)
        for(DWORD j=0;j<count;j++) if(items[j].FmtValue.CStatus<=1 && Str(items[j].szName).starts_with(pid))
            gpu=max(gpu,int(round(items[j].FmtValue.doubleValue)));
}
bool gameRunning(const Str &names){
    if(names.empty())return false;
    vector<Str> allowed;
    for(size_t start=0;start<names.size();){
        auto end=names.find(L',',start);
        Str n=lower(names.substr(start,end-start));
        n.erase(0,n.find_first_not_of(L" "));
        n.erase(n.find_last_not_of(L" ")+1);
        if(n.size()>4 && n.ends_with(L".exe"))allowed.push_back(n);
        if(end==Str::npos)break;
        start=end+1;
    }
    if(allowed.empty())return false;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return false;
    PROCESSENTRY32W e{sizeof(e)};
    bool found=false;
    if(Process32FirstW(snapshot,&e)) do{
        auto name=lower(e.szExeFile);
        if(std::find(allowed.begin(),allowed.end(),name)!=allowed.end()){found=true;break;}
    }while(Process32NextW(snapshot,&e));
    CloseHandle(snapshot);
    return found;
}
Str appPath(){
    Str p(32768,0);p.resize(GetModuleFileNameW(nullptr,p.data(),DWORD(p.size())));return p;
}
bool startup(bool write,bool value){
    const wchar_t *key=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    Str cmd=L"\""+appPath()+L"\" --tray";
    if(write){
        if(!value) {
            auto r=RegDeleteKeyValueW(HKEY_CURRENT_USER,key,L"LiveDesktop");
            return r==ERROR_SUCCESS || r==ERROR_FILE_NOT_FOUND;
        }
        return RegSetKeyValueW(HKEY_CURRENT_USER,key,L"LiveDesktop",REG_SZ,cmd.c_str(),DWORD((cmd.size()+1)*2))==ERROR_SUCCESS;
    }
    wchar_t existing[32768]{};DWORD n=sizeof(existing);
    return RegGetValueW(HKEY_CURRENT_USER,key,L"LiveDesktop",RRF_RT_REG_SZ,nullptr,existing,&n)==ERROR_SUCCESS
        && cmd==existing;
}
}
