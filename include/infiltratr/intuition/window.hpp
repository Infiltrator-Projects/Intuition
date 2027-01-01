// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "base.hpp"

// A local display connection. The server receives fully drawn pixel rectangles.
namespace desktop {
using Id=uint32_t;
enum Keys : unsigned {
    back=0xff08,tab=0xff09,enter=0xff0d,escape=0xff1b,
    home=0xff50,left,up,right,down,prior,next,end,menu=0xff67,
    f1=0xffbe,f5=0xffc2,f8=0xffc5,f9=0xffc6,f11=0xffc8,del=0xffff
};
enum Modifier { shift=1,ctrl=4,alt=8 };
struct Event {
    enum Kind { idle, redraw, resize, key, button, release, motion, close, drop, paste, blur, leave } kind=idle;
    Id window=0;
    int x=0,y=0;
    unsigned code=0,state=0,time=0;
    Text data;
    Paths dropped;
    bool has(Modifier bit) const { return state&bit; }
    char letter() const { return code<128?char(std::tolower(int(code))):0; }
};
using Logo=void (*)(Canvas &,int,int,int);
struct WindowStyle {
    Text instance,application;
    Logo logo=nullptr;
    int minWidth=360,minHeight=240;
    bool modal=false,resizableRequest=false;
};
class Display {
    int fd=-1;
    Id root=0,base=0,mask=0,step=0,serial=0,gc=0;
    unsigned depth=0,limit=0,firstKey=0,count=0;
    std::vector<std::array<unsigned,2>> keys;
    std::map<Text,Id> names;
    std::deque<Bytes> events;
    Bytes clipboard;
    struct Transfer { Id client,property; size_t position; int64_t until; };
    std::vector<Transfer> transfers;
    Id dragSource=0,dragFormat=0,owner=0;
    void enterDrag(const Bytes &);
    void finishDrag(Id,bool);
    uint16_t sequence=0;
    Id allocate();
    void connectLocal();
    void sendBytes(const void *,size_t);
    Bytes readBytes(size_t);
    Bytes packet();
    void issue(Bytes);
    Bytes reply(Bytes);
    void keymap();
    void offer(const Bytes &);
    void advance(Id,Id);
    void convert(Id,Id,Id,unsigned);
    void selection(const Bytes &,Event &);
public:
    int width=0,height=0;
    const WindowStyle style;
    void initialise();
    explicit Display(WindowStyle options):style(std::move(options)) {initialise();}
    Display(const Display &)=delete;
    ~Display() {if(fd>=0) ::close(fd);}
    Id atom(const Text &);
    void property(Id,Id,Id,unsigned,const void *,size_t);
    void client(Id,Id,std::array<Id,5>,bool wm=false);
    Id create(const Text &,int,int,Id);
    void title(Id,const Text &);
    void destroy(Id);
    void show(Id,const Canvas &);
    void fullscreen(Id,bool);
    void copy(Id,Bytes);
    void paste(Id);
    Event pollEvent(int timeout);
};
struct Window;
using RequestPresenter=int (*)(Window &,const Text &,const Strings &,Strings,int,int,int);
// First-party C++ types, with stable entry point names for dynamic linking.
extern "C" {
Id OpenWindow(Display &,const Text &,int,int);
void CloseWindow(Display &,Id);
Id Request(Display &,Id,const Text &,int,int);
void EndRequest(Display &,Id);
void SetWindowTitles(Display &,Id,const Text &);
void WindowLimits(Display &,Id,int minW,int minH,int maxW,int maxH);
Canvas BeginRefresh(const Window &);
void EndRefresh(const Window &,const Canvas &);
bool DoubleClick(unsigned previous,unsigned current,unsigned interval);
bool ActivateGadget(int &focus,int target,int count,bool &dirty);
int EasyRequestArgs(Window &,const Text &,const Text &,Strings,int,RequestPresenter);
}
struct Window {
    Display &display;
    int w,h;
    Id id,parentId;
    Text caption;
    Window(Display &d,const Text &title,int width,int height,Id parent=0):
        display(d),w(std::min(width,d.width)),h(std::min(height,d.height)),
        id(parent?Request(d,parent,title,w,h):OpenWindow(d,title,w,h)),
        parentId(parent),caption(title) {}
    ~Window() { try { if(parentId) EndRequest(display,id); else CloseWindow(display,id); } catch(...) {} }
    Window(const Window &)=delete;
    void title(const Text &s) { if(s!=caption) { caption=s; SetWindowTitles(display,id,s); } }
    bool resized(const Event &e) {
        if(e.window!=id || e.kind!=Event::resize) return false;
        w=e.x; h=e.y; return true;
    }
};
}
