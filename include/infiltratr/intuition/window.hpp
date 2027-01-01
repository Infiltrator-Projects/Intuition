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
// OpenScreen owns the connection. Application code only sees the screen and
// its native event and selection operations, never the display protocol.
class Display {
protected:
    explicit Display(WindowStyle options):style(std::move(options)) {}
public:
    Display(const Display &)=delete;
    virtual ~Display()=default;
    int width=0,height=0;
    const WindowStyle style;
    virtual void fullscreen(Id,bool)=0;
    virtual void copy(Id,Bytes)=0;
    virtual void paste(Id)=0;
    virtual Event pollEvent(int timeout)=0;
};
extern "C" Display *OpenScreen(WindowStyle);
extern "C" void CloseScreen(Display *);
using Screen=std::unique_ptr<Display,decltype(&CloseScreen)>;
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
std::unique_ptr<Canvas> BeginRefresh(const Window &);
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
