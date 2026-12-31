#include "app.hpp"
#include <gdiplus.h>
namespace ld {
namespace {
using namespace Gdiplus;
using Fn=std::function<void()>;
using RGB32=unsigned;
constexpr RGB32 bg=0x101014,nav=0x15151b,panel=0x1b1b23,stroke=0x2a2a35,soft=0x272732,accent=0x8556fa,
               light=0xb99aff,white=0xf6f5fb,muted=0xa09fad,dim=0x787785,green=0x53dbaf;
Color col(RGB32 rgb,int a=255){return Color(BYTE(a),BYTE(rgb>>16),BYTE(rgb>>8),BYTE(rgb));}
RGB32 mix(RGB32 a,RGB32 b,float f){
    RGB32 out=0;
    for(int i=0;i<24;i+=8)out|=int(((a>>i)&255)*(1-f)+((b>>i)&255)*f)<<i;
    return out;
}
Str clockText(double time){
    wchar_t t[40]{};
    int s=int(clamp(time,0.,8640000.));
    swprintf(t,40,L"%02d:%02d",s/60,s%60);return t;
}
struct Canvas {
    Graphics g;
    App &app;
    FontFamily family{L"Segoe UI"},alternative{L"Open Sans"};
    const FontFamily *face;
    Canvas(HDC dc,App &a,float scale):g(dc),app(a){
        face=family.IsAvailable()?&family:alternative.IsAvailable()?&alternative:FontFamily::GenericSansSerif();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.ScaleTransform(scale,scale);
    }
    void text(const Str &s,Box b,float px=14,RGB32 color=white,bool bold=false,int align=0) {
        if(s.empty() || b.w<1)return;
        Font font(face,px,bold && face->IsStyleAvailable(FontStyleBold)?FontStyleBold:FontStyleRegular,UnitPixel);
        StringFormat format(StringFormatFlagsNoWrap|StringFormatFlagsNoClip);
        format.SetAlignment(StringAlignment(align));format.SetLineAlignment(StringAlignmentCenter);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush brush(col(color));
        g.DrawString(s.c_str(),-1,&font,RectF(b.x,b.y,b.w,b.h),&format,&brush);
    }
    void shape(Box b,float radius,RGB32 fill,RGB32 border=0,RGB32 end=0){
        if(b.w<.5f||b.h<.5f)return;
        float d=min({b.w,b.h,2*radius});
        GraphicsPath p;
        if(!d)p.AddRectangle(RectF(b.x,b.y,b.w,b.h));
        else{
            p.AddArc(b.x,b.y,d,d,180,90);p.AddArc(b.x+b.w-d,b.y,d,d,270,90);
            p.AddArc(b.x+b.w-d,b.y+b.h-d,d,d,0,90);p.AddArc(b.x,b.y+b.h-d,d,d,90,90);
            p.CloseFigure();
        }
        if(end){
            LinearGradientBrush brush(PointF(b.x,b.y),PointF(b.x+b.w,b.y+b.h),col(fill),col(end));
            g.FillPath(&brush,&p);
        }else {SolidBrush brush(col(fill));g.FillPath(&brush,&p);}
        if(border){Pen pen(col(border),1);g.DrawPath(&pen,&p);}
    }
    void line(float x,float y,float a,float b,RGB32 color=stroke,float w=1){
        Pen pen(col(color),w);pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);g.DrawLine(&pen,x,y,a,b);
    }
    void dot(float x,float y,float r,RGB32 color){
        SolidBrush b(col(color));g.FillEllipse(&b,x-r,y-r,2*r,2*r);
    }
    void icon(int id,float x,float y,float size=20,RGB32 color=white){
        auto saved=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(size/24,size/24);
        Pen p(col(color),1.85f);p.SetLineJoin(LineJoinRound);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);
        SolidBrush b(col(color));
        auto path=[&](std::initializer_list<Point> pts){g.DrawLines(&p,pts.begin(),int(pts.size()));};
        auto fill=[&](std::initializer_list<Point> pts){g.FillPolygon(&b,pts.begin(),int(pts.size()));};
        switch(id){
            case 0:path({{3,10},{12,3},{21,10},{21,21},{15,21},{15,14},{9,14},{9,21},{3,21},{3,10}});break;
            case 1:for(int i:{3,14}) for(int j:{3,14})g.DrawRectangle(&p,i,j,7,7);break;
            case 2:for(int i:{5,11,17})g.DrawLine(&p,3,i,i==5?21:12,i);fill({{16,10},{23,15},{16,20}});break;
            case 3:for(int i:{5,12,19}){g.DrawLine(&p,3,i,21,i);dot(i==12?16:8,float(i),3,color);}break;
            case 4:path({{2,13},{7,13},{10,4},{15,20},{18,11},{22,11}});break;
            case 5:g.DrawEllipse(&p,3,3,18,18);dot(12,8,1.3f,color);g.DrawLine(&p,12,12,12,16);break;
            case 6:g.DrawLine(&p,4,12,20,12);g.DrawLine(&p,12,4,12,20);break;
            case 7:fill({{6,3},{21,12},{6,21}});break;
            case 8:g.FillRectangle(&b,5,4,5,16);g.FillRectangle(&b,14,4,5,16);break;
            case 9:fill({{4,5},{16,12},{4,19}});g.FillRectangle(&b,17,5,3,14);break;
            case 10:case 11:
                path({{3,9},{7,9},{12,5},{12,19},{7,15},{3,15},{3,9}});
                if(id==10){g.DrawArc(&p,8,6,10,12,-50,100);g.DrawArc(&p,7,2,15,20,-45,90);}
                else {g.DrawLine(&p,16,9,22,15);g.DrawLine(&p,16,15,22,9);}break;
            case 12:path({{6,10},{12,16},{18,10}});break;
            case 13:g.DrawRectangle(&p,2,4,20,13);g.DrawLine(&p,12,17,12,21);g.DrawLine(&p,8,21,16,21);break;
            case 14:case 15:{
                GraphicsPath heart;heart.AddBezier(12,21,-8,8,6,-2,12,7);heart.AddBezier(12,7,18,-2,32,8,12,21);
                if(id==15)g.FillPath(&b,&heart);else g.DrawPath(&p,&heart);break;
            }
            case 16:for(int i:{5,12,19})dot(float(i),12,1.6f,color);break;
            case 17:g.DrawEllipse(&p,3,3,13,13);g.DrawLine(&p,15,15,21,21);break;
            case 18:path({{3,6},{7,6},{16,18},{21,18}});path({{18,15},{21,18},{18,21}});
                    path({{3,18},{7,18},{16,6},{21,6}});path({{18,3},{21,6},{18,9}});break;
            case 19:g.DrawLine(&p,5,5,19,19);g.DrawLine(&p,5,19,19,5);break;
            case 20:path({{4,12},{10,18},{20,6}});break;
            case 21:path({{15,5},{8,12},{15,19}});break;
            case 22:path({{9,5},{16,12},{9,19}});break;
            case 23:g.DrawArc(&p,3,3,18,18,-58,296);g.DrawLine(&p,12,2,12,12);break;
            case 24:fill({{3,2},{10,6},{10,18},{3,22}});fill({{13,7},{22,12},{13,17}});break;
            case 25:path({{6,14},{12,8},{18,14}});break;
        }
        g.Restore(saved);
    }
    float hover(){
        auto t=clamp(float((now()-app.hoverStart)*7),0.f,1.f);
        int i=int(app.controls.size());
        return app.hot==i?t:app.previousHot==i?1-t:0;
    }
    void link(Box r,Fn f){app.controls.push_back({r,std::move(f),{}});}
    void button(Box r,Str title,Fn f,int glyph=-1,bool primary=false,RGB32 fg=white,bool bare=false){
        float h=hover();
        if(primary)shape(r,10,mix(0x9667ff,0xb08bff,h),0,mix(0x6a42ee,0x865cff,h));
        else if(!bare || h>0)shape(r,9,mix(bare?panel:soft,0x3c374f,h),bare?0:0x34343f);
        if(glyph>=0){
            icon(glyph,r.x+(title.empty()?(r.w-19)/2:13),r.y+(r.h-19)/2,19,fg);
            if(!title.empty())text(title,{r.x+36,r.y,r.w-43,r.h},14,fg,primary,1);
        }else text(title,r,14,fg,primary,1);
        link(r,std::move(f));
    }
    void select(Box b,Str value,Fn f,int glyph=-1){
        shape(b,9,mix(soft,0x393348,hover()),0x353540);
        if(glyph>=0)icon(glyph,b.x+11,b.y+(b.h-18)/2,18,muted);
        float offset=glyph>=0?36:12;
        text(value,{b.x+offset,b.y,b.w-offset-32,b.h},14);
        icon(12,b.x+b.w-28,b.y+(b.h-16)/2,16,muted);link(b,std::move(f));
    }
    void toggle(Box b,Str title,bool value,Fn f){
        text(title,{b.x,b.y,b.w-54,b.h},14,mix(white,light,hover()));
        float x=b.x+b.w-39,y=b.y+b.h/2;
        shape({x,y-11,39,22},11,value?accent:0x393945);dot(x+(value?28:11),y,8,value?white:0xb7b5c3);
        link(b,std::move(f));
    }
    void slider(Box b,float v,std::function<void(float)> slide){
        float y=b.y+b.h*.5f;
        v=clamp(v,0.f,1.f);
        shape({b.x,y-2,b.w,4},2,0x414150);
        shape({b.x,y-2,b.w*v,4},2,0x996efa);
        dot(b.x+b.w*v,y,5.5f+hover(),white);
        app.controls.push_back({b,{},std::move(slide)});
    }
    void thumb(Box b,int id){
        auto im=app.thumbs->get(app.cfg.library[id].path);
        if(!im){shape(b,9,0x24212f);icon(7,b.x+b.w/2-9,b.y+b.h/2-9,18,dim);return;}
        Bitmap bitmap(im->w,im->h,im->w*4,PixelFormat32bppRGB,reinterpret_cast<BYTE*>(im->pixels.data()));
        float w=im->w,h=im->h,fit=max(b.w/w,b.h/h);
        auto saved=g.Save();
        GraphicsPath clip;
        float d=16;
        clip.AddArc(b.x,b.y,d,d,180,90);clip.AddArc(b.x+b.w-d,b.y,d,d,270,90);
        clip.AddArc(b.x+b.w-d,b.y+b.h-d,d,d,0,90);clip.AddArc(b.x,b.y+b.h-d,d,d,90,90);clip.CloseFigure();
        g.SetClip(&clip);
        g.DrawImage(&bitmap,RectF(b.x+(b.w-w*fit)/2,b.y+(b.h-h*fit)/2,w*fit,h*fit));
        g.Restore(saved);
    }
    void brand(float x,float y,float side){
        shape({x,y,side,side},side*.29f,0xbb92ff,0,0x6533ef);
        icon(24,x+side*.16f,y+side*.16f,side*.68f);
    }
    // Static illustration, drawn only for an empty library or the About page.
    void landscape(Box b){
        auto save=g.Save();g.SetClip(RectF(b.x,b.y,b.w,b.h));g.TranslateTransform(b.x,b.y);
        float w=b.w,h=b.h;
        LinearGradientBrush sky(PointF(0,0),PointF(0,h),col(0x120f28),col(0xab72fb));
        g.FillRectangle(&sky,0.f,0.f,w,h);
        std::mt19937 gen(1);
        for(int i=0;i<170;i++){
            float x=w*(gen()%1000)/1000,y=h*(gen()%600)/1000;
            dot(x,y,gen()%9?.5f:1,0xcac1ff);
        }
        float x=w*.72f,y=h*.38f,r=h*.195f;
        for(int i=16;i>=1;i--){
            float radius=r*(1+i*.09f);
            SolidBrush glow(col(0xe59eff,4));g.FillEllipse(&glow,x-radius,y-radius,radius*2,radius*2);
        }
        LinearGradientBrush sun(PointF(x,y-r),PointF(x,y+r),col(0xffdfd8),col(0xda92ff));
        g.FillEllipse(&sun,x-r,y-r,r*2,r*2);
        for(int i=0;i<5;i++){
            vector<PointF> pts{{0,h}};
            for(int j=0;j<=190;j++){
                float f=j/190.f;
                float z=.48f+.097f*i+.08f*std::sin(f*13+i*5)+.047f*std::sin(f*30+2*i)
                    +.012f*std::sin(f*112+i)+.012f*(gen()%100)/100;
                pts.push_back({w*f,h*z});
            }
            pts.push_back({w,h});
            SolidBrush mountain(col(mix(0x7451b2,0x19152b,i/4.f)));g.FillPolygon(&mountain,pts.data(),int(pts.size()));
        }
        LinearGradientBrush fade(PointF(0,0),PointF(w*.85f,0),col(0x100e22,190),col(0x100e22,0));
        g.FillRectangle(&fade,0.f,0.f,w*.85f,h);
        g.Restore(save);
    }
};
}
void App::previewPaint(){
    PAINTSTRUCT ps;auto dc=BeginPaint(preview,&ps);
    RECT r;GetClientRect(preview,&r);
    if(image && !status.err)image->draw(dc,r,options(),true);
    else {
        Canvas c(dc,*this,scale);
        float w=r.right/scale,h=r.bottom/scale;
        c.landscape({0,0,w,h});
        float y=h*.53f;
        c.text(has()?(status.err?errorMessage():tr(L"Открываем видео…",L"Opening video…")):
             tr(L"Добавьте своё видео",L"Add your first video"),{30,y,w-52,40},24,white,true);
        c.text(has()?titleOf(cfg.library[choice].path):tr(L"Перетащите файл сюда или нажмите для выбора",L"Drop a file here or click to browse"),
             {30,y+39,w-47,26},14,0xe3dafb);
        if(!has())c.text(L"MP4    ·    WEBM    ·    MKV    ·    AVI    ·    MOV",{31,y+78,w-50,22},11,0xc9b3ff,true);
    }
    EndPaint(preview,&ps);
}

void App::releasePaintBuffer(){
    if(paintDC){if(paintOriginal)SelectObject(paintDC,paintOriginal);if(paintBitmap)DeleteObject(paintBitmap);DeleteDC(paintDC);}
    paintDC=nullptr;paintBitmap=nullptr;paintOriginal=nullptr;paintW=paintH=0;
}
void App::paint(){
    PAINTSTRUCT ps;auto out=BeginPaint(wnd,&ps);RECT r;GetClientRect(wnd,&r);
    if(!r.right || !r.bottom){EndPaint(wnd,&ps);return;}
    if(!paintDC || paintW!=r.right || paintH!=r.bottom){
        releasePaintBuffer();paintDC=CreateCompatibleDC(out);
        if(paintDC)paintBitmap=CreateCompatibleBitmap(out,r.right,r.bottom);
        if(!paintDC || !paintBitmap){releasePaintBuffer();EndPaint(wnd,&ps);return;}
        paintOriginal=SelectObject(paintDC,paintBitmap);
        if(!paintOriginal || paintOriginal==HGDI_ERROR){paintOriginal=nullptr;releasePaintBuffer();EndPaint(wnd,&ps);return;}
        paintW=r.right;paintH=r.bottom;
    }
    HDC dc=paintDC;
    controls.clear();
    {
    Canvas c(dc,*this,scale);
    c.g.SetClip(Gdiplus::RectF(ps.rcPaint.left/scale,ps.rcPaint.top/scale,
               (ps.rcPaint.right-ps.rcPaint.left)/scale,(ps.rcPaint.bottom-ps.rcPaint.top)/scale));
    c.g.Clear(col(bg));
    const float left=236,wide=W-left-26,top=92,bottom=H-24,height=bottom-top;
    c.shape({0,0,208,H},0,nav);c.line(208,0,208,H,0x24242c);
    c.brand(20,25,37);
    c.text(L"LIVE DESKTOP",{65,24,139,39},16,white,true);
    c.text(tr(L"КОЛЛЕКЦИЯ",L"COLLECTION"),{23,94,169,17},10,dim,true);
    for(int i=0;i<6;i++){
        float y=122+i*49.f+(i>=3?56:0);
        bool selected=i==page;
        if(i==3)c.text(tr(L"СИСТЕМА",L"SYSTEM"),{23,y-29,169,16},10,dim,true);
        Box b{12,y,184,43};
        if(selected)c.shape(b,10,0x32264d,0,0x28213c);
        else if(c.hover())c.shape(b,10,mix(nav,soft,c.hover()));
        c.icon(i,24,y+12,19,selected?light:muted);
        c.text(pageName(i),{51,y,143,43},i==4?12.5f:14,selected?0xd4c0ff:0xbdbbc9,selected);
        c.link(b,[this,i]{navigate(Page(i));});
    }
    bool live=cfg.contains(cfg.current) && attached && !playingPreview && !status.err;
    Str state=playingPreview?tr(L"Предпросмотр",L"Preview"):!has()?tr(L"Нет обоев",L"No wallpaper"):
              status.err?tr(L"Ошибка видео",L"Video error"):!attached?tr(L"Ожидание Explorer",L"Waiting for Explorer"):
              options().paused?tr(L"На паузе",L"Paused"):tr(L"Воспроизведение",L"Playing");
    c.shape({13,H-142,182,72},12,0x1e1e27,stroke);
    c.dot(30,H-117,4,live&&!options().paused?green:light);
    c.text(state,{41,H-132,148,30},13,white,true);
    c.text(modes[has()?options().quality:cfg.quality].name,{39,H-104,149,25},11,muted,true);
    c.button({15,H-55,178,36},tr(L"Завершить",L"Exit app"),[this]{exit();},23,false,muted,true);
    c.text(pageName(page),{left-2,19,wide-245,52},27,white,true);
    c.button({W-248,25,42,40},L"",[this]{advance(true);},18);
    c.button({W-196,25,170,40},tr(L"Добавить видео",L"Add video"),[this]{browse();},6,true);
    if(page!=Home || edit)ShowWindow(preview,SW_HIDE);
    if(page==Home){
        const float side=300,x=W-26-side,vw=x-left-18;
        float strip=H>735?169:142;
        float cardH=height-strip;
        c.shape({left,top,vw,cardH},16,panel,stroke);
        float videoH=cardH-112;
        if(!edit && IsWindowVisible(wnd) && !IsIconic(wnd)){
            auto a=pixels({left+1,top+1,vw-2,videoH});
            RECT oldRect{};GetWindowRect(preview,&oldRect);MapWindowPoints(nullptr,wnd,(POINT*)&oldRect,2);
            if(!EqualRect(&a,&oldRect)){
                MoveWindow(preview,a.left,a.top,a.right-a.left,a.bottom-a.top,FALSE);
                int radius=int(scale*30);
                auto region=CreateRoundRectRgn(0,0,a.right-a.left+1,a.bottom-a.top+radius,radius,radius);
                if(!SetWindowRgn(preview,region,TRUE))DeleteObject(region);
                InvalidateRect(preview,nullptr,TRUE);
            }
            if(!IsWindowVisible(preview))ShowWindow(preview,SW_SHOWNOACTIVATE);
        }
        float y=top+videoH;
        c.text(has()?titleOf(cfg.library[choice].path):tr(L"Выберите обои",L"Choose a wallpaper"),
               {left+17,y+5,vw-203,33},16,white,true);
        Str resolution=status.width?to_wstring(status.width)+L" × "+to_wstring(status.height):L"";
        c.text(resolution,{left+vw-188,y+5,124,33},13,muted,false,2);
        if(has())c.button({left+vw-49,y+4,35,32},L"",[this]{auto &f=cfg.library[choice].favorite;f=!f;changed(false);},
                             cfg.library[choice].favorite?15:14,false,light,true);
        c.slider({left+23,y+32,vw-46,23},status.duration>0?float(status.position/status.duration):0,[this](float v){
           if(player && status.duration>0)player->seek(status.duration*v);
        });
        y+=61;
        c.button({left+16,y,40,38},L"",[this]{if(!player)browse();else togglePause();},
                 !has() || options().paused?7:8,true);
        c.button({left+62,y,36,38},L"",[this]{advance(false);},9,false,white,true);
        c.text(clockText(status.position)+L"   /   "+clockText(status.duration),{left+103,y,140,38},13,muted);
        c.button({left+vw-227,y,36,38},L"",[this]{toggleSound();},cfg.muted?11:10,false,white,true);
        int vol=has()?cfg.library[choice].volume:0;
        c.slider({left+vw-180,y,105,38},cfg.muted?0:vol/100.f,[this](float v){
            if(has()){cfg.library[choice].volume=int(round(v*100));cfg.muted=false;changed();}
        });
        c.text(to_wstring(cfg.muted?0:vol)+L"%",{left+vw-65,y,46,38},13,muted,false,2);

        y=top+cardH+13;
        c.text(tr(L"Недавние",L"Recent"),{left,y,186,32},17,white,true);
        c.button({left+vw-129,y,129,31},tr(L"Все обои",L"View library"),[this]{navigate(Library);},22,false,light,true);
        vector<int> recent=cfg.history;
        for(int i=int(cfg.library.size())-1;recent.size()<4 && i>=0;i--)
            if(std::find(recent.begin(),recent.end(),i)==recent.end())recent.push_back(i);
        y+=42;
        if(recent.empty()){
            c.shape({left,y,vw,bottom-y},12,panel,stroke);
            c.icon(1,left+22,y+(bottom-y)/2-12,24,light);
            c.text(tr(L"Здесь появятся добавленные видео",L"Added videos will appear here"),
                  {left+58,y,vw-88,bottom-y},14,muted);
        }
        for(int j=0;j<min(4,int(recent.size()));j++){
            int id=recent[j];float w=(vw-33)/4;
            Box b{left+j*(w+11),y,w,bottom-y-23};
            c.thumb(b,id);
            c.text(titleOf(cfg.library[id].path),{b.x,b.y+b.h+2,w,23},12,c.hover()?light:muted);
            c.link({b.x,b.y,w,b.h+23},[this,id]{play(id,true);});
        }

        c.shape({x,top,side,height},16,panel,stroke);
        const float rx=x+18,rw=side-36;
        y=top+17;
        c.shape({rx,y,rw,38},10,0x121218);
        for(int i=0;i<2;i++){
            Box b{rx+i*rw/2+3,y+3,rw/2-6,32};
            if(inspector==i)c.shape(b,8,0x363245);
            c.text(i?tr(L"Эффекты",L"Effects"):tr(L"Параметры",L"Playback"),b,13,inspector==i?white:muted,true,1);
            c.link(b,[this,i]{inspector=i;refresh();});
        }
        y+=53;
        auto fitName=[&](int i){
            const wchar_t* ru[]={L"Растянуть",L"Вписать",L"Заполнить",L"Оригинальный размер"};
            const wchar_t* en[]={L"Stretch",L"Fit",L"Fill",L"Original size"};
            return Str(tr(ru[i],en[i]));
        };
        if(!inspector){
            float step=min(86.f,(height-218)/4);
            auto caption=[&](Str s){c.text(s,{rx,y,rw,22},13,muted);};
            caption(tr(L"Монитор",L"Monitor"));
            c.select({rx,y+26,rw,38},displayName(cfg.monitor),[this]{
                vector<Str> ids{L"",L"*"},names;
                for(auto &m:monitors)ids.push_back(m.id);
                int active=0;
                for(int i=0;i<int(ids.size());i++){names.push_back(displayName(ids[i]));if(ids[i]==cfg.monitor)active=i;}
                menu(names,[this,ids](int i){
                    cfg.monitor=ids[i];
                    if(attached)attached=desk.attach(monitors,cfg.monitor);
                    changed();
                },active);
            },13);y+=step;
            caption(tr(L"Заполнение экрана",L"Display mode"));
            c.select({rx,y+26,rw,38},fitName(has()?cfg.library[choice].fit:2),[this,fitName]{
                if(!has()){browse();return;}
                menu({fitName(0),fitName(1),fitName(2),fitName(3)},[this](int i){cfg.library[choice].fit=i;changed();},cfg.library[choice].fit);
            });y+=step;
            caption(tr(L"Профиль качества",L"Quality preset"));
            c.select({rx,y+26,rw,38},modes[cfg.quality].name,[this]{
                vector<Str> labels;
                for(auto &m:modes)labels.push_back(Str(m.name)+L"   ·   "+to_wstring(m.h)+L"p   /   "+to_wstring(m.fps)+L" FPS");
                menu(labels,[this](int i){cfg.quality=i;reduction=0;changed();},cfg.quality);
            },4);y+=step;
            caption(tr(L"Скорость воспроизведения",L"Playback speed"));
            c.select({rx,y+26,rw,38},to_wstring(has()?cfg.library[choice].speed:100)+L"%",[this]{
                if(!has()){browse();return;}
                menu({L"25%",L"50%",L"75%",L"100%",L"125%",L"150%",L"175%",L"200%"},[this](int i){
                    cfg.library[choice].speed=(i+1)*25;changed();
                },cfg.library[choice].speed/25-1);
            });y+=step;
            c.toggle({rx,y+1,rw,38},tr(L"Звук видео",L"Video audio"),!cfg.muted,[this]{toggleSound();});
            if(y+78<bottom-112)c.text(status.audio && !cfg.muted && !status.device && status.frames>7?
                tr(L"Нет вывода звука",L"No audio output"):has() && image && !status.audio?
                tr(L"Нет звуковой дорожки",L"No audio track"):tr(L"Громкость хранится для каждого видео",L"Volume is saved for each video"),
                {rx,y+37,rw,26},12,dim);
        }else if(!has() || !options().quality){
            c.icon(3,rx+rw/2-17,y+34,34,light);
            c.text(has()?tr(L"Эффекты отключены",L"Effects disabled"):tr(L"Сначала выберите видео",L"Select a video first"),
                  {rx,y+78,rw,31},16,white,true,1);
            if(has())c.button({rx,y+129,rw,39},tr(L"Перейти на LOW",L"Switch to LOW"),[this]{
                cfg.quality=1;reduction=0;inspector=0;changed();
                if(options().quality==0)toast(tr(L"Активна экономия заряда",L"Battery saver is active"));
            });
        }else{
            auto &v=cfg.library[choice].fx;
            c.toggle({rx,y,rw,32},tr(L"Включить эффекты",L"Enable effects"),v.enabled,[this,&v]{v.enabled=!v.enabled;changed();});
            y+=42;
            float row=min(39.f,(height-305)/9);
            auto adj=[&](Str label,int &value,int lo,int hi){
                c.text(label,{rx,y,112,row},12,v.enabled?white:muted);
                c.slider({rx+113,y,rw-157,row},float(value-lo)/(hi-lo),[this,&value,lo,hi,&v](float f){
                    value=lo+int(round(f*(hi-lo)));v.enabled=true;changed();
                });
                c.text(to_wstring(value),{rx+rw-39,y,39,row},12,muted,false,2);y+=row;
            };
            adj(tr(L"Яркость",L"Brightness"),v.brightness,-100,100);
            adj(tr(L"Контраст",L"Contrast"),v.contrast,0,200);
            adj(tr(L"Насыщенность",L"Saturation"),v.saturation,0,200);
            adj(tr(L"Температура",L"Temperature"),v.warmth,-100,100);
            adj(tr(L"Затемнение",L"Dim"),v.dim,0,100);
            adj(tr(L"Размытие",L"Blur"),v.blur,0,80);
            adj(tr(L"Масштаб",L"Scale"),v.zoom,25,300);
            adj(tr(L"Смещение X",L"Offset X"),v.x,-100,100);
            adj(tr(L"Смещение Y",L"Offset Y"),v.y,-100,100);
            c.toggle({rx,y,rw*.54f,33},tr(L"Зеркало",L"Mirror"),v.mirror,[this,&v]{v.enabled=true;v.mirror=!v.mirror;changed();});
            c.toggle({rx+rw*.61f,y,rw*.39f,33},tr(L"Ч/б",L"B/W"),v.mono,[this,&v]{v.enabled=true;v.mono=!v.mono;changed();});
            c.button({rx,y+42,rw,31},tr(L"Сбросить",L"Reset"),[this,&v]{v={};changed();},-1,false,muted,true);
        }
        c.line(rx,bottom-110,rx+rw,bottom-110);
        c.button({rx,bottom-95,rw,44},has()?tr(L"Установить обои",L"Set wallpaper"):tr(L"Выбрать видео",L"Choose video"),
            [this]{if(!has())browse();else if(status.err)play(choice,true);else apply();},has()?13:6,true);
        if(has()) c.button({rx,bottom-44,rw,35},playingPreview?tr(L"Отменить просмотр",L"Cancel preview"):tr(L"Убрать живые обои",L"Remove wallpaper"),
             [this]{if(playingPreview)back();else stop();},-1,false,muted,true);
        else c.text(tr(L"Хранятся только пути к файлам",L"Only file paths are stored"),{rx,bottom-44,rw,35},12,dim,false,1);
    }

    auto pager=[&](int count,int perPage,int step){
        maxScroll=max(0,(count-perPage+step-1)/step);
        scroll=clamp(scroll,0,maxScroll);
        int start=scroll*step;
        if(count>0)c.text(to_wstring(start+1)+L" – "+to_wstring(min(count,start+perPage))+L"   /   "+to_wstring(count),
            {left,bottom-34,220,32},13,muted);
        if(maxScroll){
            c.button({W-108,bottom-35,36,34},L"",[this]{scroll=max(0,scroll-1);refresh();},21);
            c.button({W-63,bottom-35,36,34},L"",[this]{scroll=min(maxScroll,scroll+1);refresh();},22);
        }
        return start;
    };
    if(page==Library){
        float x=left,y=top;
        vector<Str> filters{tr(L"Все обои",L"All wallpapers"),tr(L"Избранное",L"Favorites"),tr(L"История",L"History")};
        vector<Str> order{tr(L"По дате",L"Newest first"),tr(L"По названию",L"Name A–Z"),tr(L"Обратный порядок",L"Oldest first")};
        float search=wide-493;
        c.button({x,y,search,41},query.empty()?tr(L"Поиск по названию",L"Search by title"):query,
            [this]{input(tr(L"Поиск по названию",L"Search by title"),query,[this](Str s){query=s;scroll=0;refresh();});},17,false,query.empty()?muted:white);
        if(!query.empty())c.button({x+search-38,y+3,34,35},L"",[this]{query.clear();scroll=0;refresh();},19,false,muted,true);
        x+=search+10;
        c.select({x,y,142,41},filters[filter],[this,filters]{menu(filters,[this](int i){filter=i;scroll=0;refresh();},filter);});
        x+=152;
        c.select({x,y,153,41},category.empty()?tr(L"Категории",L"Categories"):category,[this]{
            vector<Str> labels{tr(L"Все категории",L"All categories")};
            for(auto &i:cfg.library)if(!i.category.empty() && std::find(labels.begin()+1,labels.end(),i.category)==labels.end())labels.push_back(i.category);
            menu(labels,[this,labels](int i){category=i?labels[i]:L"";scroll=0;refresh();});
        });
        x+=163;
        c.select({x,y,168,41},filter==2?tr(L"По использованию",L"Last used"):order[sortBy],[this,order]{
            menu(order,[this](int i){sortBy=i;scroll=0;if(filter==2)filter=0;refresh();},sortBy);
        });
        vector<int> visible;
        auto q=lower(query);
        auto add=[&](int id){
            auto &it=cfg.library[id];
            if(filter==1 && !it.favorite)return;
            if(!category.empty() && category!=it.category)return;
            if(q.empty() || lower(titleOf(it.path)).find(q)!=Str::npos)visible.push_back(id);
        };
        if(filter==2){for(int id:cfg.history)add(id);}
        else{
            for(int i=int(cfg.library.size())-1;i>=0;i--)add(i);
            if(sortBy==1)std::sort(visible.begin(),visible.end(),[this](int a,int b){
                return lower(titleOf(cfg.library[a].path))<lower(titleOf(cfg.library[b].path));
            });
            if(sortBy==2)std::reverse(visible.begin(),visible.end());
        }
        int cols=clamp(int(wide/235),3,6),rows=clamp(int((height-100)/205),2,5);
        float cw=(wide+16)/cols,ch=(height-87)/rows;
        int first=pager(int(visible.size()),rows*cols,cols);
        if(visible.empty()){
            c.shape({left,top+62,wide,height-66},16,panel,stroke);
            c.icon(1,left+wide/2-20,H/2-57,40,light);
            c.text(cfg.library.empty()?tr(L"В библиотеке пока нет видео",L"Your library is empty"):tr(L"Ничего не найдено",L"No matches"),
                {left,H/2,wide,42},19,white,true,1);
            c.button({left+wide/2-103,H/2+57,206,40},cfg.library.empty()?tr(L"Добавить видео",L"Add video"):tr(L"Сбросить фильтры",L"Clear filters"),
               [this]{if(cfg.library.empty())browse();else {category.clear();query.clear();filter=scroll=0;refresh();}},-1,true);
        }
        for(int j=0;j<rows*cols && j+first<int(visible.size());j++){
            auto id=visible[first+j];auto &i=cfg.library[id];
            float bx=left+(j%cols)*cw,by=top+60+(j/cols)*ch,w=cw-16,h=ch-17;
            c.shape({bx,by,w,h},13,mix(panel,soft,c.hover()),id==cfg.current?accent:stroke);
            c.thumb({bx+6,by+6,w-12,h-72},id);
            c.text(titleOf(i.path),{bx+12,by+h-60,w-91,27},14,white,true);
            c.text(i.category.empty()?lower(i.path.substr(i.path.rfind(L'.')+1)):i.category,
                  {bx+12,by+h-34,w-92,22},12,muted);
            c.link({bx,by,w,h},[this,id]{play(id,true);});
            c.button({bx+w-78,by+h-51,34,36},L"",[this,id]{auto &f=cfg.library[id].favorite;f=!f;changed(false);},
                i.favorite?15:14,false,i.favorite?light:muted,true);
            c.button({bx+w-41,by+h-51,33,36},L"",[this,id]{itemMenu(id);},16,false,muted,true);
        }
    }
    if(page==Lists){
        auto create=[this]{
            if(cfg.lists.size()>=100)return;
            input(tr(L"Новый плейлист",L"New playlist"),L"",[this](Str s){
                if(s.empty())return;
                cfg.lists.push_back({s});list=int(cfg.lists.size())-1;scroll=0;changed(false);
            });
        };
        c.button({left,top,224,42},tr(L"Новый плейлист",L"New playlist"),create,6,true);
        if(cfg.lists.empty()){
            c.shape({left,top+65,wide,height-65},16,panel,stroke);
            c.icon(2,left+wide/2-24,H/2-59,48,light);
            c.text(tr(L"Создайте первый плейлист",L"Create your first playlist"),{left,H/2,wide,40},21,white,true,1);
            c.text(tr(L"Выберите видео и интервал автоматической смены",L"Choose videos and set the switching interval"),
                {left,H/2+44,wide,30},15,muted,false,1);
        }else{
            list=clamp(list,0,int(cfg.lists.size())-1);
            auto &p=cfg.lists[list];
            bool active=list==cfg.activeList;
            c.select({left+236,top,wide-292,42},p.name,[this]{
                vector<Str> labels;
                for(auto &l:cfg.lists)labels.push_back(l.name);
                menu(labels,[this](int i){list=i;scroll=0;refresh();},list);
            },2);
            c.button({W-69,top,43,42},L"",[this]{
                menu({tr(L"Переименовать",L"Rename"),tr(L"Удалить плейлист",L"Delete playlist")},[this](int i){
                    if(!i){input(tr(L"Название",L"Name"),cfg.lists[list].name,[this](Str s){if(!s.empty()){cfg.lists[list].name=s;changed(false);}});return;}
                    if(MessageBoxW(wnd,tr(L"Удалить плейлист?",L"Delete playlist?").c_str(),L"LIVE DESKTOP",MB_YESNO)!=IDYES)return;
                    if(cfg.activeList==list)cfg.activeList=-1;
                    else if(cfg.activeList>list)cfg.activeList--;
                    cfg.lists.erase(cfg.lists.begin()+list);list=scroll=0;changed(false);
                });
            },16);
            float y=top+59;
            c.select({left,y,224,39},tr(L"Интервал   ·   ",L"Interval   ·   ")+to_wstring(p.interval)+tr(L" сек.",L" sec"),[this]{
                input(tr(L"Интервал в секундах (5 – 86400)",L"Interval in seconds (5 – 86400)"),to_wstring(cfg.lists[list].interval),[this](Str s){
                    auto v=wcstol(s.c_str(),nullptr,10);
                    if(v>=5 && v<=86400){cfg.lists[list].interval=int(v);setInterval();changed(false);}
                    else toast(tr(L"Укажите от 5 до 86400 секунд",L"Use 5 to 86400 seconds"));
                });
            });
            c.button({left+236,y,188,39},active?tr(L"Остановить смену",L"Stop rotation"):tr(L"Запустить",L"Start rotation"),[this]{
                auto &v=cfg.lists[list].items;
                if(cfg.activeList==list)cfg.activeList=-1;
                else if(!v.empty()){cfg.activeList=list;cfg.record(v[0]);cfg.paused=false;play(v[0],false);setInterval();}
                else toast(tr(L"Выберите видео из списка",L"Select videos below"));
                changed();
            },active?8:7,false,active?light:white);
            c.text(tr(L"В плейлисте   ",L"Selected   ")+to_wstring(p.items.size()),{left+437,y,wide-438,39},14,muted,false,2);
            int per=int((height-157)/64);
            int first=pager(int(cfg.library.size()),per,1);
            if(cfg.library.empty())c.text(tr(L"Добавьте видео в библиотеку",L"Add videos to the library"),{left,H/2,wide,32},18,muted,false,1);
            for(int i=first;i<first+per && i<int(cfg.library.size());i++){
                float by=top+115+(i-first)*64.f;
                auto it=std::find(p.items.begin(),p.items.end(),i);
                bool in=it!=p.items.end();
                c.shape({left,by,wide,55},10,panel,in?0x594487:stroke);
                c.thumb({left+7,by+6,78,43},i);
                c.text(titleOf(cfg.library[i].path),{left+101,by,wide-300,55},14,white,true);
                if(in)c.text(L"#"+to_wstring(it-p.items.begin()+1),{left+wide-151,by,65,55},14,light,true,2);
                c.toggle({left+wide-64,by,49,55},L"",in,[this,i]{
                    auto &v=cfg.lists[list].items;auto it=std::find(v.begin(),v.end(),i);
                    if(it==v.end())v.push_back(i);else v.erase(it);
                    if(v.empty() && cfg.activeList==list)cfg.activeList=-1;
                    changed(false);
                });
                c.link({left,by,wide-152,55},[this,i]{play(i,true);});
            }
        }
    }
    auto section=[&](float x,float y,float w,float h,Str label){
        c.shape({x,y,w,h},15,panel,stroke);
        c.text(label,{x+21,y+12,w-42,37},17,white,true);
    };
    auto toggle=[&](float x,float y,float w,Str label,bool &v){
        c.toggle({x,y,w,42},label,v,[this,&v]{v=!v;changed();});
    };
    if(page==Settings){
        float w=(wide-18)/2,x=left+w+18;
        section(left,top,w,142,tr(L"Приложение",L"Application"));
        c.text(tr(L"Язык интерфейса",L"Language"),{left+20,top+55,w-192,42});
        c.select({left+w-171,top+57,151,38},cfg.english?L"English":L"Русский",[this]{
            menu({L"Русский",L"English"},[this](int i){cfg.english=i;changed(false);InvalidateRect(preview,nullptr,TRUE);},int(cfg.english));
        });
        c.toggle({left+21,top+95,w-42,40},tr(L"Запускать вместе с Windows",L"Start with Windows"),autostart,[this]{
            if(startup(true,!autostart))autostart=startup();
            else toast(tr(L"Не удалось изменить автозапуск",L"Could not update startup"));
            refresh();
        });
        section(left,top+152,w,82,tr(L"Панель задач Windows",L"Windows taskbar"));
        c.toggle({left+21,top+194,w-42,34},tr(L"Скрывать при работе видеообоев",L"Auto-hide with live wallpapers"),
            cfg.hideTaskbar,[this]{
                cfg.hideTaskbar=!cfg.hideTaskbar;
                syncTaskbar(true);changed(false);
            });
        section(x,top,w,234,tr(L"Звук",L"Audio"));
        float v=x+20;
        c.toggle({v,top+53,w-40,42},tr(L"Звук видео",L"Play video audio"),!cfg.muted,[this]{toggleSound();});
        toggle(v,top+98,w-40,tr(L"Без звука в полноэкранном режиме",L"Mute during fullscreen apps"),cfg.muteFull);
        toggle(v,top+143,w-40,tr(L"Звук только на рабочем столе",L"Audio only on active desktop"),cfg.onlyDesktop);
        c.button({v,top+190,w-40,32},tr(L"Без звука при запуске игр…",L"Mute when games start…"),[this]{
            input(tr(L"Игры через запятую (game.exe, abc.exe)",L"Game names (game.exe, abc.exe)"),cfg.games,
                [this](Str s){cfg.games=s;game=gameRunning(s);changed();});
        },-1,false,light,true);
        float y=top+251;
        section(left,y,w,286,tr(L"Горячие клавиши",L"Hotkeys"));
        for(int i=0;i<3;i++){
            int k=cfg.hotkeys[i];
            Str s=i==0?tr(L"Пауза и продолжение",L"Play / pause"):i==1?tr(L"Звук",L"Mute"):tr(L"Следующие обои",L"Next wallpaper");
            c.text(s,{left+20,y+59+i*51.f,w-201,38});
            c.button({left+w-179,y+59+i*51.f,159,38},k?L"Ctrl + Alt + "+Str(1,wchar_t(k)):tr(L"Нет",L"Off"),[this,i]{
                vector<Str> keys{tr(L"Отключить",L"Disable")};for(wchar_t ch=L'A';ch<=L'Z';ch++)keys.push_back(L"Ctrl + Alt + "+Str(1,ch));
                menu(keys,[this,i](int index){
                    int code=index?index-1+'A':0;
                    for(int j=0;j<3;j++)if(j!=i && code && cfg.hotkeys[j]==code){
                        toast(tr(L"Выберите другую клавишу",L"Choose a different key"));return;
                    }
                    cfg.hotkeys[i]=code;setupKeys();changed(false);
                },cfg.hotkeys[i]?cfg.hotkeys[i]-'A'+1:0);
            });
        }
        c.text(tr(L"Пробел — пауза     •     Стрелки — перемотка",L"Space to pause     •     Arrow keys to seek"),
            {left+20,y+224,w-40,37},13,muted);
        section(x,y,w,286,tr(L"Данные приложения",L"Application data"));
        c.text(tr(L"В конфигурации сохраняются пути к видео,",L"Configuration includes video paths,"),
            {v,y+57,w-40,24},14,muted);
        c.text(tr(L"плейлисты и настройки воспроизведения.",L"playlists and playback preferences."),{v,y+80,w-40,24},14,muted);
        c.button({v,y+128,w-40,43},tr(L"Экспорт конфигурации",L"Export configuration"),[this]{browse(1);},-1,true);
        c.button({v,y+185,w-40,43},tr(L"Импорт конфигурации",L"Import configuration"),[this]{browse(2);});
    }
    if(page==Performance){
        float w=(wide-36)/4;
        for(int i=0;i<4;i++){
            auto &q=modes[i];float x=left+i*(w+12);
            bool active=i==cfg.quality;
            c.shape({x,top,w,110},13,active?0x31254d:mix(panel,soft,c.hover()),active?accent:stroke);
            c.text(q.name,{x+15,top+13,w-34,38},16,active?light:white,true);
            if(active)c.icon(20,x+w-36,top+22,18,light);
            c.text(to_wstring(q.h)+L"p    /    "+to_wstring(q.fps)+L" FPS",{x+15,top+52,w-24,33},14,muted);
            c.link({x,top,w,110},[this,i]{cfg.quality=i;reduction=0;changed();});
        }
        float y=top+129;
        w=(wide-18)/2;
        float x=left+w+18;
        section(left,y,w,413,tr(L"Экономия ресурсов",L"Resource usage"));
        float xx=left+20;
        c.toggle({xx,y+60,w-40,42},tr(L"Аппаратное декодирование",L"Hardware decoding"),cfg.hw,[this]{
            cfg.hw=!cfg.hw;
            if(has())play(choice,playingPreview,status.position);
            changed();
        });
        toggle(xx,y+109,w-40,tr(L"Пауза в полноэкранном режиме",L"Pause for fullscreen apps"),cfg.pauseFull);
        toggle(xx,y+158,w-40,tr(L"Пауза при перекрытии рабочего стола",L"Pause when desktop is covered"),cfg.pauseCover);
        toggle(xx,y+207,w-40,tr(L"Экономия заряда батареи",L"Battery saver"),cfg.battery);
        toggle(xx,y+256,w-40,tr(L"Адаптация при нагрузке на CPU",L"Adapt to high CPU usage"),cfg.adaptive);
        c.line(xx,y+321,xx+w-40,y+321);
        c.text(tr(L"При блокировке Windows обои",L"Playback pauses automatically"),
             {xx,y+336,w-40,26},13,muted);
        c.text(tr(L"автоматически встают на паузу.",L"when Windows is locked."),{xx,y+359,w-40,26},13,muted);
        section(x,y,w,413,tr(L"Мониторинг",L"Monitoring"));
        auto pct=[](int n){return n<0?Str(L"—"):to_wstring(n)+L"%";};
        auto stat=[&](int n,Str k,Str v){
            float a=y+57+n*43.f;
            c.text(k,{x+20,a,w*.5f,36},14,muted);c.text(v,{x+w*.49f,a,w*.51f-20,36},14,white,true,2);
        };
        stat(0,tr(L"CPU приложения",L"App CPU"),pct(meter.cpu));
        stat(1,tr(L"CPU системы",L"System CPU"),pct(meter.total));
        stat(2,tr(L"GPU приложения",L"App GPU"),pct(meter.gpu));
        stat(3,L"RAM",to_wstring(meter.ram)+L" MB");
        stat(4,tr(L"Декодер",L"Decoder"),!image?L"—":status.hardware?L"D3D11VA":L"CPU");
        stat(5,tr(L"Активный профиль",L"Active preset"),modes[has()?options().quality:cfg.quality].name);
        stat(6,tr(L"Кадр",L"Frame"),image?to_wstring(image->w)+L" × "+to_wstring(image->h):L"—");
        stat(7,tr(L"Повторов",L"Loops"),to_wstring(status.loops));
    }
    if(page==About){
        c.landscape({left,top,wide,height-142});
        c.brand(left+39,top+44,64);
        c.text(L"LIVE DESKTOP",{left+35,top+120,wide-60,64},42,white,true);
        c.text(L"MAKE YOUR DESKTOP ALIVE.",{left+39,top+182,wide-67,33},16,0xe3d3ff,true);
        c.text(L"1.1.1    /    Windows 10 + 11    /    x64",{left+39,top+224,wide-69,31},14);
        c.shape({left,bottom-125,wide,125},13,panel,stroke);
        c.text(tr(L"Бесплатно  •  Локально  •  Без рекламы и телеметрии",L"Free  •  Offline  •  No ads or telemetry"),
            {left+21,bottom-113,wide-42,35},16,white,true);
        c.text(L"Win32   /   FFmpeg 7.1.6 © FFmpeg developers   /   LGPL 2.1+",{left+21,bottom-77,wide-42,27},14,muted);
        c.text(tr(L"Исходники и лицензии входят в комплект программы.",L"Sources and license notices are included in the distribution."),
            {left+21,bottom-49,wide-42,27},13,muted);
    }
    if(!toastText.empty() && !edit){
        float w=min(490.f,wide-80);
        c.shape({left+(wide-w)/2,H-69,w,47},12,0x382a52,0x7652b8);
        c.text(toastText,{left+(wide-w)/2+9,H-69,w-18,47},14,white,true,1);
    }
    if(edit){
        controls.clear();
        SolidBrush fade(col(0x040408,186));c.g.FillRectangle(&fade,0.f,0.f,W,H);
        float x=W/2-218,y=H/2-98;
        c.shape({x,y,436,196},16,panel,0x494654);
        c.text(inputTitle,{x+22,y+16,388,38},18,white,true);
        c.shape({x+21,y+69,394,48},9,0x2a2935,accent);
        c.button({x+142,y+136,128,40},tr(L"Отмена",L"Cancel"),[this]{closeInput(false);});
        c.button({x+282,y+136,132,40},L"OK",[this]{closeInput(true);},-1,true);
    }
    }
    auto dirty=ps.rcPaint;
    BitBlt(out,dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top,dc,dirty.left,dirty.top,SRCCOPY);
    EndPaint(wnd,&ps);
}
}
