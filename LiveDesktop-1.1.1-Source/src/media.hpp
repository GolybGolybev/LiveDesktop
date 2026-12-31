#pragma once
#include "common.hpp"
namespace ld {
class Player {
    std::mutex guard;
    std::condition_variable changed;
    std::thread worker,presenter;
    std::mutex presentGuard;
    std::condition_variable presentReady;
    ImagePtr pendingImage;
    Options pendingOptions;
    bool presentQuit=false;
    std::function<void(ImagePtr,const Options&)> output;
    void publish(ImagePtr,const Options&);
    void presentLoop();
    HWND notify;
    Options desired;
    ImagePtr frame;
    Status state;
    double target=-1,stopAt=0,pauseAt=0;
    bool pending=false;
    std::atomic<bool> abortIO=false;
    void play(const Str&,bool,double);
    void run(Str,double);
public:
    Player(HWND window,Str path,const Options &settings,double from=0,std::function<void(ImagePtr,const Options&)> sink={});
    ~Player();
    void set(const Options&);
    void seek(double seconds);
    Status status();
    ImagePtr latest();
};
class Thumbnails {
    std::atomic<bool> quit=false;
    std::mutex guard;
    std::condition_variable ready;
    std::map<Str,ImagePtr> images;
    std::deque<Str> waiting,cache;
    std::thread worker;
    HWND notify;
    void run();
public:
    explicit Thumbnails(HWND);
    ~Thumbnails();
    ImagePtr get(const Str&);
    void clear();
};
}
