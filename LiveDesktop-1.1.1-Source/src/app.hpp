#pragma once
#include "config.hpp"
#include "shell.hpp"
#include "media.hpp"
namespace ld {
struct Box {float x,y,w,h; bool has(float px,float py)const{return px>=x && px<x+w && py>=y && py<y+h;}};
struct Control {
    Box rect;
    std::function<void()> click;
    std::function<void(float)> slide;
};
enum Page {Home,Library,Lists,Settings,Performance,About};
class App {
public:
    HWND wnd=nullptr,preview=nullptr,edit=nullptr;
    HDC paintDC=nullptr;
    HBITMAP paintBitmap=nullptr;
    HGDIOBJ paintOriginal=nullptr;
    int paintW=0,paintH=0;
    void releasePaintBuffer();
    HFONT editFont=nullptr;
    HBRUSH editBrush=CreateSolidBrush(RGB(42,41,53));
    HICON icon=nullptr;
    Config cfg;
    Str path=configPath(),query,category,toastText,inputTitle;
    vector<Screen> monitors=screens();
    Metrics meter;
    Desktop desk;
    std::unique_ptr<Player> player;
    std::unique_ptr<Thumbnails> thumbs;
    ImagePtr image;
    Status status;
    Focus environment;
    bool game=false,previewPaused=false,locked=false,attached=false,playingPreview=false,autostart=false,autoPaused=false;
    bool suspended=false,dirty=false,exiting=false,shownError=false,hiddenStart=false;
    double gameCheck=0,nextSwitch=0,toastUntil=0,saveAt=0,lastPaint=0,hoverStart=0,previewPos=0;
    int overload=0,recover=0,reduction=0,choice=-1,filter=0,sortBy=0,scroll=0,maxScroll=0;
    int list=0,inspector=0,hot=-1,previousHot=-1,drag=-1;
    UINT taskbar=RegisterWindowMessageW(L"TaskbarCreated");
    Page page=Home;
    float scale=1,W=1180,H=740;
    vector<Control> controls;
    std::function<void(Str)> inputResult;
    std::mt19937 rng{unsigned(GetTickCount64())};
    bool has()const{return cfg.contains(choice);}
    Str tr(const wchar_t* ru,const wchar_t* en)const{return cfg.english?en:ru;}
    Str pageName(int i)const;
    Str errorMessage()const;
    Str displayName(const Str&)const;
    RECT pixels(Box b)const;
    void refresh();
    void toast(Str s);
    void changed(bool apply=true);
    void save();
    void start();
    void navigate(Page);
    void onFrame();
    void tick();
    void syncTaskbar(bool force=false);
    double nextTaskbarTry=0;
    void play(int id,bool temporary,double pos=0);
    void apply();
    void stop();
    void back();
    void togglePause();
    void toggleSound();
    void advance(bool random);
    void setInterval();
    void setupKeys();
    void tray(bool add);
    void popup();
    void hide();
    void show();
    void exit();
    void files(const vector<Str>&);
    void browse(int type=0);
    void itemMenu(int id);
    void menu(const vector<Str>&,std::function<void(int)>,int checked=-1);
    void input(Str title,Str initial,std::function<void(Str)> cb);
    void closeInput(bool accept);
    void paint();
    void previewPaint();
    void resize();
    void move(int x,int y,bool pressed);
    Options options()const;
    LRESULT message(UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK mainProc(HWND,UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK previewProc(HWND,UINT,WPARAM,LPARAM);
    ~App(){releasePaintBuffer();if(editFont) DeleteObject(editFont);DeleteObject(editBrush);}
};
}
