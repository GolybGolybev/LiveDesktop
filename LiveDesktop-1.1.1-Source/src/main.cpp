#include "app.hpp"
#include <gdiplus.h>
extern "C" {
#include <libavutil/log.h>
}
namespace ld {
namespace {
constexpr wchar_t windowClass[]=L"LiveDesktop.Control";
constexpr UINT showApp=WM_APP+44;
constexpr int editId=101;
}
Str App::pageName(int i)const{
    const wchar_t *ru[]={L"Главная",L"Мои обои",L"Плейлисты",L"Настройки",L"Производительность",L"О программе"};
    const wchar_t *en[]={L"Home",L"My wallpapers",L"Playlists",L"Settings",L"Performance",L"About"};
    return tr(ru[i],en[i]);
}
Str App::errorMessage()const{
    if(status.err==1) return tr(L"Локальный файл не найден",L"Local file not found");
    if(status.err==3) return tr(L"Видеокодек не поддерживается",L"Unsupported video codec");
    if(status.err) return tr(L"Не удалось прочитать видео",L"Could not decode this video");
    return {};
}
Str App::displayName(const Str &id)const{
    if(id.empty()) return tr(L"Все экраны",L"All displays");
    if(id==L"*") return tr(L"Панорама",L"Span displays");
    for(size_t i=0;i<monitors.size();i++) if(monitors[i].id==id){
        auto r=monitors[i].bounds;
        return tr(L"Экран ",L"Display ")+to_wstring(i+1)+L"   ·   "+to_wstring(r.right-r.left)+L" × "+to_wstring(r.bottom-r.top);
    }
    return tr(L"Основной экран",L"Primary display");
}
Options App::options()const{
    Options o;
    if(!has()) return o;
    auto &i=cfg.library[choice];
    o.quality=cfg.battery && environment.battery ? 0:max(0,cfg.quality-reduction);
    o.fx=i.fx;o.speed=i.speed;o.fit=i.fit;o.hw=cfg.hw;
    o.paused=(playingPreview?previewPaused:cfg.paused)||autoPaused;
    o.volume=(cfg.muted || (cfg.onlyDesktop && !environment.desktop) || game || (cfg.muteFull && environment.fullscreen))?0:i.volume;
    return o;
}
void App::refresh(){if(IsWindowVisible(wnd) && !IsIconic(wnd)) InvalidateRect(wnd,nullptr,FALSE);}
void App::toast(Str s){toastText=std::move(s);toastUntil=now()+3.4;refresh();}
void App::changed(bool applyOptions){
    dirty=true;saveAt=now()+.42;
    if(applyOptions && player){
        player->set(options());
        if(!playingPreview && image) desk.show(image,options());
        InvalidateRect(preview,nullptr,FALSE);
    }
    refresh();
}
void App::save(){
    if(!dirty) return;
    if(!cfg.save(path)) toast(tr(L"Не удалось сохранить настройки",L"Could not save settings"));
    dirty=false;
}
void App::start(){
    auto exists=GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;
    if(exists && !cfg.read(path)){
        CopyFileW(path.c_str(),(path+L"."+to_wstring(GetTickCount64())+L".bak").c_str(),TRUE);
        toast(tr(L"Конфигурация повреждена",L"Damaged configuration"));
    }
    icon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
    preview=CreateWindowExW(0,L"LD.Preview",L"",WS_CHILD,0,0,2,2,wnd,nullptr,GetModuleHandleW(nullptr),this);
    BOOL dark=TRUE;DwmSetWindowAttribute(wnd,20,&dark,sizeof(dark));
    thumbs=std::make_unique<Thumbnails>(wnd);
    WTSRegisterSessionNotification(wnd,NOTIFY_FOR_THIS_SESSION);
    DragAcceptFiles(wnd,TRUE);
    autostart=startup();
    setupKeys();tray(true);
    SetTimer(wnd,1,1000,nullptr);
    game=gameRunning(cfg.games);
    environment=focus(monitors,cfg.monitor,cfg.pauseCover);
    if(cfg.contains(cfg.current)) play(cfg.current,false);
    list=max(0,cfg.activeList);
    setInterval();resize();
}
void App::navigate(Page p){
    if(edit) closeInput(false);
    page=p;scroll=0;hot=previousHot=-1;
    if(p==Performance)meter.sample(true);
    refresh();
}
void App::play(int id,bool temporary,double pos){
    if(!cfg.contains(id)) return;
    if(temporary && !playingPreview && id==choice && player && !status.err){navigate(Home);return;}
    if(temporary && !playingPreview) previewPos=status.position;
    player.reset();
    desk.enableDirect(!temporary || id==cfg.current);
    choice=id;image.reset();status={};shownError=false;
    playingPreview=temporary && id!=cfg.current;
    previewPaused=false;autoPaused=false;
    if(temporary) navigate(Home);
    player=std::make_unique<Player>(wnd,cfg.library[id].path,options(),pos,[this](ImagePtr f,const Options &o){desk.present(std::move(f),o);});
    InvalidateRect(preview,nullptr,FALSE);refresh();
}
void App::apply(){
    if(!has() || status.err || !image) return;
    if(!desk.alive() && !desk.attach(monitors,cfg.monitor)){
        toast(tr(L"Нет доступа к слою обоев Explorer",L"Explorer wallpaper layer unavailable"));
        if(!playingPreview){attached=false;changed();}
        return;
    }
    playingPreview=false;cfg.paused=false;
    cfg.record(choice);
    attached=true;desk.enableDirect(true);syncTaskbar(true);
    desk.show(image,options());changed();
    setInterval();toast(tr(L"Обои установлены",L"Wallpaper applied"));
}
void App::stop(){
    player.reset();playingPreview=false;cfg.current=-1;cfg.activeList=-1;
    desk.clear();desk.resetFrame();attached=false;syncTaskbar(true);autoPaused=false;
    image.reset();choice=-1;status={};
    InvalidateRect(preview,nullptr,FALSE);changed();
}
void App::back(){
    if(!playingPreview) return;
    if(cfg.contains(cfg.current))play(cfg.current,false,previewPos);
    else stop();
}
void App::onFrame(){
    if(!player) return;
    status=player->status();
    image=player->latest();
    if(status.err && !shownError){
        shownError=true;toast(errorMessage());
        if(!playingPreview){desk.clear();desk.resetFrame();attached=false;syncTaskbar(true);}
        if(!playingPreview && cfg.activeList>=0)nextSwitch=now()+6;
    }
    if(!playingPreview && image && !status.err){
        if(!attached && now()>=desk.retry){
            attached=desk.attach(monitors,cfg.monitor);
            if(attached){syncTaskbar(true);desk.show(image,options());}
        }
    }
    if(page==Home && IsWindowVisible(preview)){
        InvalidateRect(preview,nullptr,FALSE);
        if(status.err || status.frames==1)refresh();
        else if(now()-lastPaint>.32){
            float y=H-24-(H>735?169.f:142.f)-112;
            auto dirtyBar=pixels({244,y+32,W-596,71});
            InvalidateRect(wnd,&dirtyBar,FALSE);lastPaint=now();
        }
    }
}
void App::togglePause(){
    if(!player) return;
    if(playingPreview)previewPaused=!previewPaused;
    else cfg.paused=!cfg.paused;
    changed();
}
void App::toggleSound(){cfg.muted=!cfg.muted;changed();}
void App::setInterval(){
    if(cfg.activeList>=0)nextSwitch=now()+cfg.lists[cfg.activeList].interval;
}
void App::advance(bool random){
    if(cfg.library.empty()){browse();return;}
    int id=-1;
    if(cfg.activeList>=0 && !random){
        auto &v=cfg.lists[cfg.activeList].items;
        if(!v.empty()){
            auto it=std::find(v.begin(),v.end(),cfg.current);
            id=(it==v.end() || ++it==v.end())?v[0]:*it;
        }
    }
    if(id<0){
        if(random){
            auto n=int(cfg.library.size());
            id=int(rng()%n);
            if(id==choice && n>1)id=(id+1+int(rng()%(n-1)))%n;
        }else id=(cfg.current+1)%int(cfg.library.size());
    }
    cfg.record(id);cfg.paused=false;play(id,false);setInterval();changed();
}
void App::syncTaskbar(bool force){
    auto &bar=desk.taskbar;
    bool enable=!exiting && cfg.hideTaskbar && attached && cfg.contains(cfg.current);
    if(!force && (now()<nextTaskbarTry || (enable==bar.active && (enable || !bar.owned))))return;
    if(!bar.sync(FindWindowW(L"Shell_TrayWnd",nullptr),enable)){
        if(!nextTaskbarTry)toast(tr(L"Панель задач Windows недоступна",L"Windows taskbar unavailable"));
        nextTaskbarTry=now()+5;
        return;
    }
    nextTaskbarTry=0;
    desk.setCover(bar.active);
    for(HWND h:desk.surfaces)if(IsWindow(h))InvalidateRect(h,nullptr,FALSE);
}
void App::tick(){
    if(dirty && now()>=saveAt)save();
    if(!toastText.empty() && now()>=toastUntil){toastText.clear();refresh();}
    const bool visible=IsWindowVisible(wnd) && !IsIconic(wnd);
    meter.sample(visible && page==Performance);
    if(player){
        environment=focus(monitors,cfg.monitor,cfg.pauseCover && !playingPreview);
        if(now()>=gameCheck){game=gameRunning(cfg.games);gameCheck=now()+2.9;}
        if(cfg.adaptive){
            if(meter.total>=86){overload++;recover=0;}
            else if(meter.total>=0 && meter.total<65){recover++;overload=0;}
            else recover=overload=0;
            if(overload>=4){reduction=min(cfg.quality,reduction+1);overload=0;}
            if(recover>=25){reduction=max(0,reduction-1);recover=0;}
        }else reduction=0;
        bool old=autoPaused;
        autoPaused=locked || suspended || (cfg.pauseFull && environment.fullscreen) ||
            (!playingPreview && cfg.pauseCover && environment.covered);
        if(!playingPreview && !status.err && image){
            if(!desk.alive()){
                attached=false;
                if(now()>=desk.retry){
                    attached=desk.attach(monitors,cfg.monitor);
                    if(attached){syncTaskbar(true);desk.show(image,options());}
                }
            }
            if(!attached)autoPaused=true;
        }
        player->set(options());
        if(old!=autoPaused) refresh();
        if(cfg.activeList>=0){
            if(playingPreview || options().paused)nextSwitch+=1.;
            else if(now()>=nextSwitch)advance(false);
        }
    }
    syncTaskbar();
    if(visible && (page==Performance || (page==Home && has() && !options().paused)))refresh();
}
void App::setupKeys(){
    for(int i=0;i<3;i++)UnregisterHotKey(wnd,200+i);
    for(int i=0;i<3;i++) if(cfg.hotkeys[i] && !RegisterHotKey(wnd,200+i,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,cfg.hotkeys[i]))
        toast(tr(L"Сочетание клавиш занято",L"Hotkey is already in use"));
}
void App::tray(bool add){
    NOTIFYICONDATAW ni{sizeof(ni)};ni.hWnd=wnd;ni.uID=1;ni.hIcon=icon;ni.uCallbackMessage=TRAY;
    ni.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
    wcscpy_s(ni.szTip,L"LIVE DESKTOP");
    Shell_NotifyIconW(add?NIM_ADD:NIM_DELETE,&ni);
}
void App::menu(const vector<Str> &labels,std::function<void(int)> callback,int checked){
    HMENU m=CreatePopupMenu();
    for(size_t i=0;i<labels.size();i++){
        auto &label=labels[i];
        AppendMenuW(m,(int(i)==checked?MF_CHECKED:0)|(label.empty()?MF_SEPARATOR:MF_STRING),i+1,label.c_str());
    }
    POINT point;GetCursorPos(&point);SetForegroundWindow(wnd);
    int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,wnd,nullptr);
    DestroyMenu(m);PostMessageW(wnd,WM_NULL,0,0);
    if(id)callback(id-1);
}
void App::popup(){
    menu({tr(L"Открыть LIVE DESKTOP",L"Open LIVE DESKTOP"),L"",
          options().paused?tr(L"Продолжить",L"Resume"):tr(L"Пауза",L"Pause"),
          tr(L"Следующие обои",L"Next wallpaper"),tr(L"Случайные обои",L"Random wallpaper"),
          cfg.muted?tr(L"Включить звук",L"Unmute"):tr(L"Отключить звук",L"Mute"),
          tr(L"Громкость +10%",L"Volume +10%"),tr(L"Громкость −10%",L"Volume −10%"),
          L"",tr(L"Убрать живые обои",L"Remove live wallpaper"),tr(L"Выход",L"Exit")},[this](int i){
        switch(i){
            case 0:show();break;
            case 2:togglePause();break;
            case 3:case 4:if(!cfg.library.empty())advance(i==4);break;
            case 5:toggleSound();break;
            case 6:case 7:if(has()){auto &v=cfg.library[choice].volume;v=clamp(v+(i==6?10:-10),0,100);cfg.muted=false;changed();}break;
            case 9:stop();break;
            case 10:exit();break;
        }
    });
}
void App::show(){ShowWindow(wnd,IsIconic(wnd)?SW_RESTORE:SW_SHOW);SetForegroundWindow(wnd);refresh();}
void App::hide(){
    ShowWindow(preview,SW_HIDE);
    ShowWindow(wnd,SW_HIDE);
    if(edit)closeInput(false);
    back();thumbs->clear();save();
}
void App::exit(){
    if(exiting)return;
    exiting=true;syncTaskbar(true);save();tray(false);WTSUnRegisterSessionNotification(wnd);
    for(int i=0;i<3;i++)UnregisterHotKey(wnd,200+i);
    player.reset();desk.clear();thumbs.reset();
    DestroyWindow(wnd);
}
void App::files(const vector<Str> &paths){
    int first=-1;
    for(auto &p:paths){int id=cfg.add(p);if(first<0) first=id;}
    if(first>=0){changed(false);play(first,true);}
    else toast(tr(L"Выберите локальный видеофайл",L"Select a local video file"));
}
void App::browse(int type){
    vector<wchar_t> buf(65536);
    OPENFILENAMEW f{sizeof(f)};
    f.hwndOwner=wnd;f.lpstrFile=buf.data();f.nMaxFile=DWORD(buf.size());
    f.lpstrFilter=type?L"LIVE DESKTOP (*.ldc)\0*.ldc\0\0":L"Video\0*.mp4;*.webm;*.mkv;*.avi;*.mov\0\0";
    f.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(type==1?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!type) f.Flags|=OFN_ALLOWMULTISELECT;
    if(type==1){
        f.lpstrDefExt=L"ldc";wcscpy_s(buf.data(),buf.size(),L"LiveDesktop.ldc");
        if(GetSaveFileNameW(&f)){
            Str file=buf.data();
            if(!lower(file).ends_with(L".ldc"))file+=L".ldc";
            if(file!=buf.data() && GetFileAttributesW(file.c_str())!=INVALID_FILE_ATTRIBUTES){
                toast(tr(L"Выберите новое имя файла",L"Choose a new filename"));return;
            }
            toast(cfg.save(file)?tr(L"Настройки экспортированы",L"Configuration exported"):tr(L"Ошибка записи",L"Write error"));
        }
    }else if(GetOpenFileNameW(&f)){
        if(type==2){
            Config imported;
            if(!imported.read(buf.data())){toast(tr(L"Неверный файл настроек",L"Invalid configuration"));return;}
            if(MessageBoxW(wnd,tr(L"Заменить библиотеку и настройки?",L"Replace library and settings?").c_str(),
                            L"LIVE DESKTOP",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
            stop();cfg=std::move(imported);game=gameRunning(cfg.games);list=max(0,cfg.activeList);setupKeys();setInterval();reduction=0;
            query.clear();category.clear();filter=0;thumbs->clear();
            if(cfg.contains(cfg.current))play(cfg.current,false);
            changed();toast(tr(L"Настройки загружены",L"Configuration imported"));
        }else{
            vector<Str> paths;
            Str base=buf.data();auto p=buf.data()+base.size()+1;
            if(!*p)paths.push_back(base);
            else for(;*p;p+=wcslen(p)+1)paths.push_back(base+L"\\"+p);
            files(paths);
        }
    }
}
void App::itemMenu(int id){
    if(!cfg.contains(id))return;
    menu({tr(L"Предпросмотр",L"Preview"),tr(L"Изменить категорию",L"Edit category"),
         tr(L"Добавить в плейлист",L"Add to playlist"),tr(L"Удалить из библиотеки",L"Remove from library")},[this,id](int k){
        if(k==0) play(id,true);
        if(k==1) input(tr(L"Категория",L"Category"),cfg.library[id].category,[this,id](Str s){
            cfg.library[id].category=s;category.clear();changed(false);
        });
        if(k==2){
            vector<Str> labels;for(auto &p:cfg.lists)labels.push_back(p.name);
            labels.push_back(tr(L"+ Новый плейлист",L"+ New playlist"));
            menu(labels,[this,id](int l){
                if(l==int(cfg.lists.size())) {
                    if(l>=100)return;
                    input(tr(L"Новый плейлист",L"New playlist"),L"",[this,id](Str s){
                        if(!s.empty()){cfg.lists.push_back({s,{id}});list=int(cfg.lists.size())-1;changed(false);navigate(Lists);}
                    });
                }else {
                    auto &v=cfg.lists[l].items;
                    if(std::find(v.begin(),v.end(),id)==v.end())v.push_back(id);
                    changed(false);toast(cfg.lists[l].name);
                }
            });
        }
        if(k==3){
            if(id==cfg.current)stop();
            else if(id==choice)back();
            if(choice>id)choice--;
            cfg.remove(id);changed(false);
        }
    });
}

void App::input(Str title,Str initial,std::function<void(Str)> cb){
    inputTitle=std::move(title);inputResult=std::move(cb);
    if(editFont) DeleteObject(editFont);
    editFont=CreateFontW(-int(17*scale),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    edit=CreateWindowExW(0,L"EDIT",initial.c_str(),WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,
        0,0,10,10,wnd,HMENU(INT_PTR(editId)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(edit,WM_SETFONT,WPARAM(editFont),TRUE);
    SendMessageW(edit,EM_LIMITTEXT,100,0);
    SendMessageW(edit,EM_SETSEL,0,-1);
    resize();SetFocus(edit);refresh();
}
void App::closeInput(bool accept){
    wchar_t text[128]{};GetWindowTextW(edit,text,128);
    DestroyWindow(edit);edit=nullptr;SetFocus(wnd);
    auto cb=std::move(inputResult);
    if(accept && cb)cb(text);
    refresh();
}
RECT App::pixels(Box b)const{
    return {LONG(round(b.x*scale)),LONG(round(b.y*scale)),LONG(round((b.x+b.w)*scale)),LONG(round((b.y+b.h)*scale))};
}
void App::resize(){
    RECT r{};GetClientRect(wnd,&r);
    if(!r.right || !r.bottom)return;
    float dpi=GetDpiForWindow(wnd)/96.f;
    scale=max(.45f,min({max(dpi,min(r.right/1400.f,r.bottom/840.f)),r.right/1100.f,r.bottom/684.f}));
    W=r.right/scale;H=r.bottom/scale;
    if(edit) {
        auto a=pixels({W/2-186,H/2-18,372,31});
        MoveWindow(edit,a.left,a.top,a.right-a.left,a.bottom-a.top,TRUE);
    }
    refresh();
}
void App::move(int x,int y,bool pressed){
    float px=x/scale,py=y/scale;
    int under=-1;
    for(int i=int(controls.size())-1;i>=0;i--) if(controls[i].rect.has(px,py)){under=i;break;}
    if(under!=hot){
        previousHot=hot;hot=under;hoverStart=now();SetTimer(wnd,2,22,nullptr);refresh();
    }
    if(pressed && under>=0){
        if(controls[under].slide){drag=under;SetCapture(wnd);}
        else {
            auto cb=controls[under].click;
            if(cb)cb();
            return;
        }
    }
    if(drag>=0 && drag<int(controls.size()) && controls[drag].slide){
        auto c=controls[drag];
        c.slide(clamp((px-c.rect.x)/c.rect.w,0.f,1.f));
    }
}
LRESULT App::message(UINT m,WPARAM w,LPARAM l){
    if(m==taskbar){
        tray(true);attached=false;desk.clear();desk.retry=now()+.5;return 0;
    }
    switch(m){
        case WM_CREATE:start();return 0;
        case WM_PAINT:paint();return 0;
        case WM_ERASEBKGND:return TRUE;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:
            SetTextColor((HDC)w,RGB(246,245,251));SetBkColor((HDC)w,RGB(42,41,53));return LRESULT(editBrush);
        case WM_GETMINMAXINFO:{
            auto info=reinterpret_cast<MINMAXINFO*>(l);
            info->ptMinTrackSize={min(940,GetSystemMetrics(SM_CXSCREEN)),min(612,GetSystemMetrics(SM_CYSCREEN))};
            return 0;
        }
        case WM_SIZE:if(w==SIZE_MINIMIZED)hide();else resize();return 0;
        case WM_DPICHANGED:{
            auto r=reinterpret_cast<RECT*>(l);
            SetWindowPos(wnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            resize();return 0;
        }
        case WM_SETTINGCHANGE:
            if(w==SPI_SETWORKAREA)monitors=screens();
            break;
        case WM_DISPLAYCHANGE:monitors=screens();attached=false;desk.clear();desk.retry=now()+.5;refresh();return 0;
        case WM_WTSSESSION_CHANGE:
            if(w==WTS_SESSION_LOCK || w==WTS_SESSION_UNLOCK){locked=w==WTS_SESSION_LOCK;tick();}return 0;
        case WM_POWERBROADCAST:
            if(w==PBT_APMSUSPEND || w==PBT_APMRESUMEAUTOMATIC){suspended=w==PBT_APMSUSPEND;tick();}
            return TRUE;
        case WM_TIMER:
            if(w==1) tick();
            if(w==2){if(now()-hoverStart>.16)KillTimer(wnd,2);refresh();}
            return 0;
        case WM_SETCURSOR:
            if(LOWORD(l)==HTCLIENT && hot>=0){SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
            break;
        case WM_MOUSEMOVE:{
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,wnd,0};TrackMouseEvent(&track);
            move(GET_X_LPARAM(l),GET_Y_LPARAM(l),false);return 0;
        }
        case WM_MOUSELEAVE:previousHot=hot=-1;refresh();return 0;
        case WM_LBUTTONDOWN:move(GET_X_LPARAM(l),GET_Y_LPARAM(l),true);return 0;
        case WM_LBUTTONUP:if(drag>=0){drag=-1;ReleaseCapture();}return 0;
        case WM_CAPTURECHANGED:drag=-1;return 0;
        case WM_MOUSEWHEEL:
            if(!edit && (page==Library||page==Lists)){
                scroll=clamp(scroll+(GET_WHEEL_DELTA_WPARAM(w)>0?-1:1),0,maxScroll);refresh();
            }
            return 0;
        case WM_KEYDOWN:
            if(w==VK_SPACE)togglePause();
            if(w==VK_ESCAPE){if(playingPreview)back();else hide();}
            if(w=='O' && GetKeyState(VK_CONTROL)<0)browse();
            if((w==VK_LEFT || w==VK_RIGHT) && player)player->seek(status.position+(w==VK_LEFT?-5:5));
            return 0;
        case WM_HOTKEY:
            if(w==200)togglePause();
            if(w==201)toggleSound();
            if(w==202 && !cfg.library.empty())advance(false);
            return 0;
        case WM_DROPFILES:{
            HDROP drop=HDROP(w);
            vector<Str> v;
            wchar_t pathbuf[32768];
            UINT n=DragQueryFileW(drop,0xffffffff,nullptr,0);
            for(UINT i=0;i<min(n,10000u);i++) if(DragQueryFileW(drop,i,pathbuf,32768))v.emplace_back(pathbuf);
            DragFinish(drop);if(!edit) files(v);
            return 0;
        }
        case FRAME_READY:onFrame();return 0;
        case THUMB_READY:if(page==Library||page==Lists||page==Home)refresh();return 0;
        case TRAY:
            if(l==WM_LBUTTONUP)show();
            if(l==WM_RBUTTONUP)popup();
            return 0;
        case showApp:show();return 0;
        case WM_CLOSE:hide();return 0;
        case WM_QUERYENDSESSION:save();return TRUE;
        case WM_ENDSESSION:if(w)exit();return 0;
        case WM_DESTROY:exiting=true;syncTaskbar(true);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(wnd,m,w,l);
}
LRESULT CALLBACK App::mainProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE){
        auto ptr=reinterpret_cast<App*>(reinterpret_cast<CREATESTRUCT*>(l)->lpCreateParams);
        ptr->wnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(ptr));
    }
    auto self=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    return self?self->message(m,w,l):DefWindowProcW(h,m,w,l);
}
LRESULT CALLBACK App::previewProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCT*>(l)->lpCreateParams));
    auto self=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if(m==WM_ERASEBKGND)return TRUE;
    if(self && m==WM_PAINT){self->previewPaint();return 0;}
    if(self && m==WM_LBUTTONUP){if(self->has())self->togglePause();else self->browse();return 0;}
    return DefWindowProcW(h,m,w,l);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR cmd,int){
    using namespace ld;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE singleton=CreateMutexW(nullptr,TRUE,L"Local\\LiveDesktop.1.Win32");
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        auto w=FindWindowW(windowClass,nullptr);
        if(w)PostMessageW(w,showApp,0,0);
        if(singleton)CloseHandle(singleton);
        return 0;
    }
    OleInitialize(nullptr);
    av_log_set_level(AV_LOG_QUIET);
    Gdiplus::GdiplusStartupInput init;
    ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&init,nullptr)!=Gdiplus::Ok)return 1;
    WNDCLASSW wc{};
    wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.lpfnWndProc=App::mainProc;wc.lpszClassName=windowClass;
    RegisterClassW(&wc);
    wc.lpfnWndProc=Desktop::proc;wc.lpszClassName=L"LD.Surface";RegisterClassW(&wc);
    wc.lpfnWndProc=App::previewProc;wc.lpszClassName=L"LD.Preview";wc.hCursor=LoadCursorW(nullptr,IDC_HAND);RegisterClassW(&wc);
    int code=0;
    {
        App app;
        RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        int width=min(int(work.right-work.left),MulDiv(1260,GetDpiForSystem(),96));
        int height=min(int(work.bottom-work.top),MulDiv(814,GetDpiForSystem(),96));
        auto h=CreateWindowExW(WS_EX_ACCEPTFILES,windowClass,L"LIVE DESKTOP",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
           (work.left+work.right-width)/2,(work.top+work.bottom-height)/2,width,height,nullptr,nullptr,instance,&app);
        if(!h) code=1;
        else{
            if(!wcsstr(cmd,L"--tray"))app.show();
            MSG m;
            while(GetMessageW(&m,nullptr,0,0)>0){
                if(app.edit && m.message==WM_KEYDOWN && (m.wParam==VK_RETURN || m.wParam==VK_ESCAPE)){
                    app.closeInput(m.wParam==VK_RETURN);continue;
                }
                TranslateMessage(&m);DispatchMessageW(&m);
            }
        }
    }
    Gdiplus::GdiplusShutdown(token);OleUninitialize();
    if(singleton)CloseHandle(singleton);
    return code;
}
