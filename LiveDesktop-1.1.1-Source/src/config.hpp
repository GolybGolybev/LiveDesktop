#pragma once
#include "common.hpp"
namespace ld {
struct Item {
    Str path,category;
    int volume=35,speed=100,fit=2;
    bool favorite=false;
    Visual fx;
};
struct Playlist {
    Str name;
    vector<int> items;
    int interval=300;
};
struct Config {
    vector<Item> library;
    vector<int> history;
    vector<Playlist> lists;
    Str monitor,games;
    int current=-1,activeList=-1,quality=0;
    bool english=false,muted=true,hw=true,paused=false;
    bool pauseFull=true,muteFull=true,onlyDesktop=false,pauseCover=false;
    bool battery=true,adaptive=true,hideTaskbar=false;
    std::array<int,3> hotkeys={'P','M','N'};
    int add(const Str&);
    void remove(int);
    void record(int);
    bool save(const Str&) const;
    bool read(const Str&);
    bool contains(int id) const{return id>=0 && id<int(library.size());}
};
Str configPath();
}
