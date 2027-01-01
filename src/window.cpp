// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.hpp"
#include "surface.hpp"
#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

namespace desktop {
namespace {
unsigned u16(const Bytes &b,size_t n) { return b.at(n)|(unsigned(b.at(n+1))<<8); }
Id u32(const Bytes &b,size_t n) { return u16(b,n)|(u16(b,n+2)<<16); }
void put(Bytes &b,size_t n,Id x) { for(unsigned i=0;i<4;i++) b.at(n+i)=uint8_t(x>>(8*i)); }
Id pair(int x,int y) { return uint16_t(x)|(Id(y)<<16); }
Bytes request(unsigned op,Id detail,std::initializer_list<Id> words={}) {
    Bytes r(4+4*words.size());
    r[0]=op; r[1]=detail;
    size_t p=4;
    for(Id x:words) { put(r,p,x); p+=4; }
    return r;
}
void append(Bytes &b,const void *ptr,size_t length) {
    if(!length) return;
    size_t p=b.size(); b.resize(p+((length+3)&~size_t(3)));
    std::memcpy(&b[p],ptr,length);
}
// Read the display manager's local authorisation record for this display only.
Text authorisation(const Text &display) {
    std::ifstream f(env("XAUTHORITY",env("HOME")+"/.Xauthority"),std::ios::binary);
    auto word=[&](){ int hi=f.get(),lo=f.get(); return hi<0 || lo<0?0:hi*256+lo; };
    auto field=[&](){ Text v(word(),0); f.read(v.data(),v.size()); return v; };
    char host[256]{};
    gethostname(host,sizeof(host)-1);
    while(f.peek()>=0) {
        int family=word();
        auto machine=field(),number=field(),name=field(),data=field();
        if(!f) break;
        if((family==65535 || (family==256 && (machine.empty() || machine==host || machine==env("XAUTHLOCALHOSTNAME")))) &&
           (number.empty() || number==display) && name=="MIT-MAGIC-COOKIE-1" && data.size()==16) return data;
    }
    return {};
}
}
class NativeScreen final : public Display {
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
    void initialise();
    explicit NativeScreen(WindowStyle options):Display(std::move(options)) {initialise();}
    ~NativeScreen() override {if(fd>=0) ::close(fd);}
    Id atom(const Text &);
    void property(Id,Id,Id,unsigned,const void *,size_t);
    void client(Id,Id,std::array<Id,5>,bool wm=false);
    Id create(const Text &,int,int,Id);
    void title(Id,const Text &);
    void destroy(Id);
    void show(Id,const Canvas &);
    void fullscreen(Id,bool) override;
    void copy(Id,Bytes) override;
    void paste(Id) override;
    Event pollEvent(int timeout) override;
};

Display *OpenScreen(WindowStyle options) {return new NativeScreen(std::move(options));}
void CloseScreen(Display *screen) {delete screen;}
static NativeScreen &native(Display &screen) {return static_cast<NativeScreen &>(screen);}

void NativeScreen::sendBytes(const void *p,size_t n) {
    auto *data=static_cast<const uint8_t *>(p);
    while(n) {
        ssize_t done=::send(fd,data,n,MSG_NOSIGNAL);
        if(done<0 && errno==EINTR) continue;
        if(done<=0) throw std::runtime_error("Lost the display connection.");
        data+=done; n-=size_t(done);
    }
}
Bytes NativeScreen::readBytes(size_t n) {
    Bytes b(n);
    for(size_t pos=0;pos<n;) {
        ssize_t k=::read(fd,b.data()+pos,n-pos);
        if(k<0 && errno==EINTR) continue;
        if(k<=0) throw std::runtime_error("The display closed.");
        pos+=size_t(k);
    }
    return b;
}
void NativeScreen::connectLocal() {
    auto address=env("DISPLAY");
    if(address.rfind("unix:",0)==0) address.erase(0,4);
    if(address.empty() || address[0]!=':') throw std::runtime_error("A local X11 or XWayland display is required.");
    auto dot=address.find('.');
    Text display=address.substr(1,dot==Text::npos?dot:dot-1);
    int screen=dot==Text::npos?0:number(address.substr(dot+1),0);
    if(display.empty() || display.size()>8 || display.find_first_not_of("0123456789")!=Text::npos)
        throw std::runtime_error("Invalid display number.");
    Text path="/tmp/.X11-unix/X"+display;
    for(int offset:{0,1}) {
        fd=::socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);
        if(fd<0) continue;
        sockaddr_un socketName{};
        socketName.sun_family=AF_UNIX;
        std::memcpy(socketName.sun_path+offset,path.data(),path.size());
        if(!::connect(fd,reinterpret_cast<sockaddr*>(&socketName),offsetof(sockaddr_un,sun_path)+1+path.size())) break;
        ::close(fd); fd=-1;
    }
    if(fd<0) throw std::runtime_error("Cannot open this display.");
    Text data=authorisation(display), name=data.empty()?"":"MIT-MAGIC-COOKIE-1";
    Bytes hello(12);
    hello[0]='l'; hello[2]=11; hello[6]=name.size(); hello[8]=data.size();
    append(hello,name.data(),name.size()); append(hello,data.data(),data.size());
    sendBytes(hello.data(),hello.size());
    auto header=readBytes(8),setup=readBytes(4*u16(header,6));
    if(header[0]!=1 || setup.size()<32) throw std::runtime_error("Display connection denied.");
    base=u32(setup,4); mask=u32(setup,8); step=mask&(~mask+1);
    limit=u16(setup,18)*4u;
    firstKey=setup[26]; count=setup[27]+1-firstKey;
    if(!step || limit<4096 || count>255 || screen<0 || screen>=setup[20] || setup[22]!=0)
        throw std::runtime_error("Unsupported display layout.");
    size_t pos=32+((u16(setup,16)+3)&~3u);
    std::set<unsigned> formats;
    for(int n=0;n<setup[21];++n,pos+=8)
        if(setup.at(pos+1)==32) formats.insert(setup.at(pos));
    bool trueColour=false;
    for(int s=0;s<=screen;s++) {
        root=u32(setup,pos); width=u16(setup,pos+20); height=u16(setup,pos+22);
        Id visual=u32(setup,pos+32); depth=setup.at(pos+38);
        int n=setup.at(pos+39); pos+=40;
        trueColour=false;
        for(int d=0;d<n;++d) {
            int num=u16(setup,pos+2); pos+=8;
            for(int j=0;j<num;++j,pos+=24)
                if(u32(setup,pos)==visual && u32(setup,pos+8)==0xff0000 &&
                   u32(setup,pos+12)==0xff00 && u32(setup,pos+16)==0xff) trueColour=true;
        }
    }
    if(!formats.count(depth) || !trueColour) throw std::runtime_error("An RGB display is required.");
}
void NativeScreen::initialise() {
    try {
        connectLocal();
        gc=allocate();
        issue(request(55,0,{gc,root,1u<<16,0}));
        keymap();
        for(auto s:{"WM_PROTOCOLS","WM_DELETE_WINDOW","UTF8_STRING","_NET_WM_NAME",
                    "CLIPBOARD","TARGETS","image/png","INCR","XdndPosition","XdndDrop","XdndEnter",
                    "XdndSelection","XdndActionCopy","text/uri-list","_INTUITION_SELECTION"}) atom(s);
    } catch(...) { if(fd>=0) ::close(fd); throw; }
}

Id NativeScreen::allocate() {
    serial+=step;
    if(!serial || (serial&~mask)) throw std::runtime_error("Display resources exhausted.");
    return base|serial;
}
void NativeScreen::issue(Bytes b) {
    if(b.size()>limit || b.size()%4) throw std::runtime_error("Invalid display packet.");
    b[2]=uint8_t(b.size()/4); b[3]=uint8_t(b.size()/1024);
    sendBytes(b.data(),b.size()); ++sequence;
}
Bytes NativeScreen::packet() {
    auto b=readBytes(32);
    if(b[0]==1 || (b[0]&127)==35) {
        auto extra=u32(b,4);
        if(extra>4194304) throw std::runtime_error("Oversize display response.");
        auto tail=readBytes(extra*4);
        b.insert(b.end(),tail.begin(),tail.end());
    }
    return b;
}
Bytes NativeScreen::reply(Bytes b) {
    issue(std::move(b));
    for(;;) {
        auto answer=packet();
        if(answer[0]==1 || answer[0]==0) {
            if(u16(answer,2)!=sequence) continue;
            if(!answer[0]) throw std::runtime_error("Display request rejected.");
            return answer;
        }
        events.push_back(std::move(answer));
    }
}
void NativeScreen::keymap() {
    auto b=reply(request(101,0,{firstKey|(count<<8)}));
    keys.resize(count);
    for(unsigned i=0;i<count;++i) {
        size_t p=32+4*i*b[1];
        auto a=u32(b,p),altCode=b[1]>1?u32(b,p+4):0;
        if(!altCode) altCode=a>='a' && a<='z'?a-32:a;
        keys[i]={a,altCode};
    }
}
Id NativeScreen::atom(const Text &s) {
    auto found=names.find(s);
    if(found!=names.end()) return found->second;
    auto r=request(16,0,{Id(s.size())});
    append(r,s.data(),s.size());
    return names[s]=u32(reply(std::move(r)),8);
}
void NativeScreen::property(Id w,Id name,Id type,unsigned bits,const void *data,size_t n) {
    auto p=request(18,0,{w,name,type,bits,Id(n/(bits/8))});
    append(p,data,n); issue(std::move(p));
}
void NativeScreen::client(Id w,Id type,std::array<Id,5> args,bool wm) {
    auto b=request(25,0,{wm?root:w,wm?0x180000u:0u,33|(32u<<8),w,type});
    append(b,args.data(),sizeof(args)); issue(std::move(b));
}
void NativeScreen::title(Id w,const Text &s) {
    property(w,39,31,8,s.data(),std::min(size_t(2048),s.size()));
    property(w,atom("_NET_WM_NAME"),atom("UTF8_STRING"),8,s.data(),std::min(size_t(2048),s.size()));
}
Id OpenWindow(Display &d,const Text &name,int w,int h) {return native(d).create(name,w,h,0);}
void CloseWindow(Display &d,Id id) {native(d).destroy(id);}
Id Request(Display &d,Id parent,const Text &name,int w,int h) {return native(d).create(name,w,h,parent);}
void EndRequest(Display &d,Id id) {CloseWindow(d,id);}
void SetWindowTitles(Display &d,Id id,const Text &caption) {native(d).title(id,caption);}
void WindowLimits(Display &d,Id id,int minW,int minH,int maxW,int maxH) {
    std::array<Id,18> hints{};
    hints[0]=(maxW>0 && maxH>0)?48:16;
    hints[5]=std::max(1,minW); hints[6]=std::max(1,minH);
    hints[7]=std::max(minW,maxW); hints[8]=std::max(minH,maxH);
    native(d).property(id,40,41,32,hints.data(),sizeof(hints));
}
std::unique_ptr<Canvas> BeginRefresh(const Window &w) {return std::make_unique<Surface>(w.w,w.h);}
void EndRefresh(const Window &w,const Canvas &c) {native(w.display).show(w.id,c);}
bool DoubleClick(unsigned previous,unsigned current,unsigned interval) {
    return current-previous<interval;
}
bool ActivateGadget(int &focus,int target,int count,bool &dirty) {
    if(target<0 || target>=count) return false;
    focus=target;dirty=true;return true;
}
int EasyRequestArgs(Window &parent,const Text &title,const Text &message,Strings actions,
                    int def,RequestPresenter present) {
    if(!present || actions.empty()) return -1;
    Strings lines;
    IntuiTextLength(message,14,410,&lines);
    int height=std::clamp(110+int(lines.size())*22,152,516);
    def=std::clamp(def,0,int(actions.size())-1);
    return present(parent,title,lines,std::move(actions),def,466,height);
}
Id NativeScreen::create(const Text &caption,int w,int h,Id parent) {
    auto id=allocate();
    constexpr unsigned input=1|4|8|32|64|(1<<15)|(1<<17)|(1<<21)|(1<<22);
    issue(request(1,0,{id,root,pair((width-w)/2,(height-h)/2),pair(w,h),pair(0,1),0,
                       2u|(1u<<11),panel,input}));
    SetWindowTitles(*this,id,caption);
    const Text cls=style.instance+'\0'+style.application;
    property(id,67,31,8,cls.c_str(),cls.size()+1);
    Id del=atom("WM_DELETE_WINDOW"),pid=getpid(),version=5;
    property(id,atom("WM_PROTOCOLS"),4,32,&del,4);
    property(id,atom("_NET_WM_PID"),6,32,&pid,4);
    if(parent) {
        property(id,68,33,32,&parent,4);
        if(style.modal) {
            Id modal=atom("_NET_WM_STATE_MODAL");
            property(id,atom("_NET_WM_STATE"),4,32,&modal,4);
        }
        Id kind=atom("_NET_WM_WINDOW_TYPE_DIALOG");
        property(id,atom("_NET_WM_WINDOW_TYPE"),4,32,&kind,4);
    } else property(id,atom("XdndAware"),4,32,&version,4);
    bool fixed=parent && !style.resizableRequest;
    WindowLimits(*this,id,fixed?w:std::min(w,style.minWidth),fixed?h:std::min(h,style.minHeight),
                 fixed?w:0,fixed?h:0);
    if(style.logo) {
        Surface logo(48,48); style.logo(logo,0,0,48);
        std::vector<Id> icon={48,48};
        for(auto c:logo.pixels) icon.push_back(0xff000000|c);
        if(icon.size()*4+24<limit) property(id,atom("_NET_WM_ICON"),6,32,icon.data(),icon.size()*4);
    }
    issue(request(8,0,{id}));
    return id;
}
void NativeScreen::destroy(Id id) { issue(request(4,0,{id})); }
void NativeScreen::fullscreen(Id id,bool on) {
    client(id,atom("_NET_WM_STATE"),{on?1u:0u,atom("_NET_WM_STATE_FULLSCREEN"),0,1,0},true);
}
void NativeScreen::show(Id id,const Canvas &canvas) {
    int w=canvas.w,h=canvas.h;
    auto buffer=allocate();
    issue(request(53,depth,{buffer,id,pair(w,h)}));
    int stride=std::min(w,int(limit-24)/4);
    int block=(limit-24)/(stride*4);
    for(int y=0;y<h;y+=block) for(int x=0;x<w;x+=stride) {
        int cols=std::min(w-x,stride),rows=std::min(h-y,block);
        auto r=request(72,2,{buffer,gc,pair(cols,rows),pair(x,y),depth<<8});
        append(r,canvas.pixels.data()+size_t(y)*w+x,size_t(cols)*rows*4);
        issue(std::move(r));
    }
    issue(request(62,0,{buffer,id,gc,0,0,pair(w,h)}));
    issue(request(54,0,{buffer}));
}

void NativeScreen::copy(Id win,Bytes png) {
    if(png.empty()) throw std::runtime_error("The picture could not be copied.");
    clipboard=std::move(png); owner=win; transfers.clear();
    issue(request(22,0,{win,atom("CLIPBOARD"),0}));
}
void NativeScreen::offer(const Bytes &b) {
    Id time=u32(b,4),client=u32(b,12),selection=u32(b,16),target=u32(b,20),prop=u32(b,24);
    if(!prop) prop=target;
    if(selection!=atom("CLIPBOARD") || clipboard.empty() || !owner || client==owner) prop=0;
    else if(target==atom("TARGETS")) {
        Id types[]={atom("TARGETS"),atom("image/png")};
        property(client,prop,4,32,types,sizeof(types));
    } else if(target==atom("image/png")) {
        if(clipboard.size()<=limit-24) property(client,prop,target,8,clipboard.data(),clipboard.size());
        else if(transfers.size()<32) {
            unsigned length=clipboard.size();
            issue(request(2,0,{client,1u<<11,1u<<22}));
            transfers.push_back({client,prop,0,nowUs()+15000000});
            property(client,prop,atom("INCR"),32,&length,4);
        } else prop=0;
    } else prop=0;
    issue(request(25,0,{client,0,31,time,client,selection,target,prop,0,0}));
}
void NativeScreen::advance(Id client,Id prop) {
    for(auto it=transfers.begin();it!=transfers.end();++it) {
        if(it->client!=client || it->property!=prop) continue;
        size_t n=std::min<size_t>(limit-24,clipboard.size()-it->position);
        property(client,prop,atom("image/png"),8,clipboard.data()+it->position,n);
        if(!n) transfers.erase(it);
        else { it->position+=n; it->until=nowUs()+15000000; }
        break;
    }
}
void NativeScreen::convert(Id win,Id which,Id type,unsigned time) {
    issue(request(24,0,{win,which,type,atom("_INTUITION_SELECTION"),time}));
}
void NativeScreen::paste(Id win) { convert(win,atom("CLIPBOARD"),atom("UTF8_STRING"),0); }
void NativeScreen::enterDrag(const Bytes &b) {
    dragSource=u32(b,12);dragFormat=0;
    if(!dragSource) return;
    std::vector<Id> offered;
    if(u32(b,16)&1) {
        auto list=reply(request(20,0,{dragSource,atom("XdndTypeList"),4,0,1024}));
        if(list[1]!=32 || u32(list,8)!=4) return;
        size_t n=std::min<size_t>(u32(list,16),(list.size()-32)/4);
        for(size_t i=0;i<n;++i) offered.push_back(u32(list,32+i*4));
    } else offered={u32(b,20),u32(b,24),u32(b,28)};
    for(auto name:{"text/uri-list","x-special/gnome-copied-files","x-special/gnome-icon-list",
                   "text/plain;charset=utf-8","text/plain","UTF8_STRING"}) {
        auto type=atom(name);
        if(std::find(offered.begin(),offered.end(),type)!=offered.end()) {dragFormat=type;break;}
    }
}
void NativeScreen::finishDrag(Id target,bool accepted) {
    if(dragSource) client(dragSource,atom("XdndFinished"),
                         {target,accepted?1u:0u,accepted?atom("XdndActionCopy"):0u,0,0});
    dragSource=dragFormat=0;
}
void NativeScreen::selection(const Bytes &b,Event &e) {
    e.window=u32(b,8);
    Id which=u32(b,12),prop=u32(b,20);
    bool drop=which==atom("XdndSelection");
    if(prop==atom("_INTUITION_SELECTION") && (drop || which==atom("CLIPBOARD"))) {
        auto p=reply(request(20,1,{e.window,prop,0,0,262144}));
        auto n=u32(p,16);
        if(p[1]==8 && !u32(p,12) && n<=p.size()-32) {
            e.data.assign(reinterpret_cast<char*>(p.data()+32),n);
            if(!drop) e.kind=Event::paste;
            else if(dragSource && dragFormat && u32(b,16)==dragFormat) {
                // File managers can include operation and icon-position records.
                // Ignore those, remote URIs, and comments, preserving path spaces.
                for(auto &ch:e.data) if(ch=='\r' || ch=='\0') ch='\n';
                std::istringstream lines(e.data);Text line;
                while(std::getline(lines,line)) {
                    if(line.empty() || line.front()=='#') continue;
                    auto path=line.front()=='/'?Path(line):fromUri(line);
                    if(path.is_absolute()) e.dropped.push_back(std::move(path));
                }
                if(!e.dropped.empty()) e.kind=Event::drop;
            }
        }
    }
    if(drop) finishDrag(e.window,e.kind==Event::drop);
}
Event NativeScreen::pollEvent(int timeout) {
    Event e;
    Bytes b;
    auto now=nowUs();
    transfers.erase(std::remove_if(transfers.begin(),transfers.end(),
                   [now](auto &t){return t.until<now;}),transfers.end());
    if(!events.empty()) { b=std::move(events.front()); events.pop_front(); }
    else {
        pollfd f{fd,POLLIN,0};
        if(::poll(&f,1,timeout)<=0) return e;
        b=packet();
    }
    unsigned type=b[0]&127;
    e.window=u32(b,4);
    if(type==2 || type==4 || type==5 || type==6) {
        e.window=u32(b,12); e.x=int16_t(u16(b,24)); e.y=int16_t(u16(b,26));
        e.time=u32(b,4); e.state=u16(b,28); e.code=b[1];
        if(type==2) {
            auto k=e.code-firstKey;
            if(k>=keys.size()) return e;
            bool capital=e.has(shift);
            if((e.state&2) && keys[k][0]>='a' && keys[k][0]<='z') capital=!capital;
            e.code=keys[k][capital];
            if(e.code==0xff8d) e.code=enter;
            if(e.code==0xffab) e.code='+';
            if(e.code==0xffad) e.code='-';
            if(e.code>=0xffb0 && e.code<=0xffb9) e.code-=0xffb0-'0';
            if(e.code>=0xffe1 && e.code<=0xffee) return e;
            if(e.code>=32 && e.code<=255) e.data=unicode(e.code);
            else if(e.code>=0x1000100 && e.code<=0x110ffff) e.data=unicode(e.code&0xffffff);
            e.kind=Event::key;
        } else e.kind=type==4?Event::button:type==5?Event::release:Event::motion;
    } else if(type==12) { if(!u16(b,16)) e.kind=Event::redraw; }
    else if(type==22) {
        e.window=u32(b,8); e.x=u16(b,20); e.y=u16(b,22);
        if(e.x>0 && e.y>0) e.kind=Event::resize;
    } else if(type==33) {
        Id message=u32(b,8),sender=u32(b,12);
        if(message==atom("WM_PROTOCOLS") && sender==atom("WM_DELETE_WINDOW")) e.kind=Event::close;
        else if(message==atom("XdndEnter")) enterDrag(b);
        else if(message==atom("XdndLeave") && sender==dragSource) dragSource=dragFormat=0;
        else if(message==atom("XdndPosition") && sender && sender==dragSource)
            client(sender,atom("XdndStatus"),{e.window,dragFormat?3u:2u,0,0,dragFormat?atom("XdndActionCopy"):0u});
        else if(message==atom("XdndDrop") && sender && sender==dragSource) {
            if(dragFormat) convert(e.window,atom("XdndSelection"),dragFormat,u32(b,20));
            else finishDrag(e.window,false);
        }
    } else if(type==28 && b[16]==1) advance(e.window,u32(b,8));
    else if(type==29 && u32(b,8)==owner) { clipboard.clear(); transfers.clear(); owner=0; }
    else if(type==30) offer(b);
    else if(type==31) selection(b,e);
    else if(type==34 && b[4]!=2) keymap();
    else if(type==10) e.kind=Event::blur;
    else if(type==8) { e.kind=Event::leave; e.window=u32(b,12); }
    else if(type==0 && b[1]!=3 && b[1]!=9)
        throw std::runtime_error("Desktop protocol error "+std::to_string(b[1])+" in request "+std::to_string(b[10]));
    return e;
}
}
