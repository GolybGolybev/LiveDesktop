#include "config.hpp"
namespace ld {
namespace {
constexpr int limit=16*1024*1024;
struct Data {
    vector<BYTE> bytes;
    size_t cursor=0;
    void put(int v) {auto b=reinterpret_cast<BYTE*>(&v);bytes.insert(bytes.end(),b,b+4);}
    void put(const Str &v){
        put(int(v.size()));
        auto b=reinterpret_cast<const BYTE*>(v.c_str());
        bytes.insert(bytes.end(),b,b+v.size()*sizeof(wchar_t));
    }
    void ids(const vector<int> &items){put(int(items.size()));for(auto i:items) put(i);}
    int get(int lo=0,int hi=1){
        if(cursor+4>bytes.size()) throw 1;
        int n;memcpy(&n,bytes.data()+cursor,4);cursor+=4;
        if(n<lo||n>hi) throw 1;
        return n;
    }
    Str str(int maxLen=128){
        int len=get(0,maxLen);
        if(cursor+len*2>bytes.size()) throw 1;
        Str s(len,0);memcpy(s.data(),bytes.data()+cursor,len*2);cursor+=len*2;
        if(s.find(L'\0')!=Str::npos || (!s.empty() && utf8(s).empty())) throw 1;
        return s;
    }
    vector<int> ids(int count,int high){
        vector<int> items;
        for(int n=get(0,count);n>0;n--) items.push_back(get(0,high));
        return items;
    }
    uint32_t checksum(size_t bytesToCheck){
        uint32_t h=2166136261U;
        for(size_t i=0;i<bytesToCheck;i++) h=(h^bytes[i])*16777619U;
        return h;
    }
};
}
Str configPath(){
    wchar_t p[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA|CSIDL_FLAG_CREATE,nullptr,0,p))) return {};
    Str dir=Str(p)+L"\\LiveDesktop";
    CreateDirectoryW(dir.c_str(),nullptr);
    return dir+L"\\library.ldc";
}
int Config::add(const Str &p){
    if(!localVideo(p)) return -1;
    auto norm=lower(p);
    for(size_t i=0;i<library.size();i++) if(lower(library[i].path)==norm) return int(i);
    if(library.size()>=10000) return -1;
    library.push_back({p});return int(library.size())-1;
}
void Config::remove(int i){
    if(!contains(i)) return;
    auto update=[&](auto &v){
        std::erase(v,i);
        for(auto &id:v) if(id>i) id--;
    };
    update(history);
    for(auto &l:lists) update(l.items);
    if(current==i) current=-1;
    else if(current>i) current--;
    if(activeList>=0 && lists[activeList].items.empty()) activeList=-1;
    library.erase(library.begin()+i);
}
void Config::record(int i){
    if(!contains(i)) return;
    current=i;
    std::erase(history,i);history.insert(history.begin(),i);
    if(history.size()>100) history.pop_back();
}
bool Config::save(const Str &path) const {
    Data d;
    d.put(0x3143444c);
    d.put(int(library.size()));
    for(auto &i:library){
        d.put(i.path);d.put(i.category);
        auto &v=i.fx;
        for(int n:{i.volume,i.speed,i.fit,int(i.favorite),v.brightness,v.contrast,v.saturation,v.warmth,
                   v.dim,v.blur,v.zoom,v.x,v.y,int(v.enabled),int(v.mirror),int(v.mono)}) d.put(n);
        if(d.bytes.size()>limit) return false;
    }
    d.ids(history);d.put(int(lists.size()));
    for(auto &l:lists){d.put(l.name);d.put(l.interval);d.ids(l.items);}
    d.put(monitor);d.put(current);d.put(activeList);d.put(quality);
    for(bool b:{english,muted,hw,paused,pauseFull,muteFull,onlyDesktop,pauseCover,battery,adaptive}) d.put(b);
    for(int k:hotkeys)d.put(k);
    d.put(games);d.put(int(hideTaskbar));
    d.put(int(d.checksum(d.bytes.size())));
    if(d.bytes.size()>limit || path.empty()) return false;
    Str tmp=path+L"."+to_wstring(GetCurrentProcessId())+L"."+to_wstring(GetTickCount64())+L".tmp";
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    bool ok=WriteFile(f,d.bytes.data(),DWORD(d.bytes.size()),&n,nullptr)&&n==d.bytes.size()&&FlushFileBuffers(f);
    CloseHandle(f);
    if(ok && MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());return false;
}
bool Config::read(const Str &path) {
    Data d;
    auto f=_wfopen(path.c_str(),L"rb");
    if(!f) return false;
    _fseeki64(f,0,SEEK_END);
    auto len=_ftelli64(f);
    if(len<12 || len>limit){fclose(f);return false;}
    rewind(f);
    d.bytes.resize(size_t(len));
    auto n=fread(d.bytes.data(),1,len,f);fclose(f);
    if(n!=d.bytes.size())return false;
    uint32_t check;memcpy(&check,d.bytes.data()+n-4,4);
    if(check!=d.checksum(n-4)) return false;
    Config result;
    try{
        d.get(0x3143444c,0x3143444c);
        int count=d.get(0,10000);
        for(int j=0;j<count;j++){
            Item i;
            i.path=d.str(32760);i.category=d.str();
            if(i.path.empty()) return false;
            i.volume=d.get(0,100);i.speed=d.get(25,200);i.fit=d.get(0,3);i.favorite=d.get();
            auto &v=i.fx;
            v.brightness=d.get(-100,100);v.contrast=d.get(0,200);v.saturation=d.get(0,200);
            v.warmth=d.get(-100,100);v.dim=d.get(0,100);v.blur=d.get(0,80);
            v.zoom=d.get(25,300);v.x=d.get(-100,100);v.y=d.get(-100,100);
            v.enabled=d.get();v.mirror=d.get();v.mono=d.get();
            result.library.push_back(i);
        }
        result.history=d.ids(100,count-1);
        int listsCount=d.get(0,100);
        for(int j=0;j<listsCount;j++){
            Playlist l;
            l.name=d.str();l.interval=d.get(5,86400);l.items=d.ids(count,count-1);
            result.lists.push_back(l);
        }
        result.monitor=d.str();result.current=d.get(-1,count-1);
        result.activeList=d.get(-1,listsCount-1);result.quality=d.get(0,3);
        for(bool *b:{&result.english,&result.muted,&result.hw,&result.paused,&result.pauseFull,
                    &result.muteFull,&result.onlyDesktop,&result.pauseCover,&result.battery,&result.adaptive}) *b=d.get();
        for(int &k:result.hotkeys){k=d.get(0,'Z');if(k && k<'A')return false;}
        if(d.cursor+4<n) result.games=d.str();
        if(d.cursor+4<n) result.hideTaskbar=d.get();
        if(d.cursor+4!=n) return false;
    } catch(...) {return false;}
    *this=std::move(result);
    return true;
}
}
