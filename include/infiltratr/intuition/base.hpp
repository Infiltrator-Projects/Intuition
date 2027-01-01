// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
using Path=std::filesystem::path;
struct Raster {
    int cols=0,rows=0;
    std::vector<uint32_t> pixels;
    bool alpha=false;
};
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <future>
#include <sstream>
#include <cctype>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unistd.h>
using Text=std::string;
using Strings=std::vector<Text>;
using Paths=std::vector<Path>;
using Bytes=std::vector<uint8_t>;
using Colour=uint32_t;
namespace fs=std::filesystem;
inline int64_t nowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
inline Text env(const char *key,Text fallback={}) {
    auto value=std::getenv(key);
    return value && *value ? value : fallback;
}
inline Text join(const Strings &list, const Text &separator) {
    Text out;
    for (const auto &item:list) { if (!out.empty()) out+=separator; out+=item; }
    return out;
}
inline Text lower(Text t) {
    for (auto &ch:t) if (ch>='A' && ch<='Z') ch+=32;
    return t;
}
inline Text display(const Path &p) { return p.string(); }
inline Text withoutKey(Text s) {
    auto n=s.find('_');
    if(n!=Text::npos) s.erase(n,1);
    return s;
}
inline char shortcut(const Text &s) {
    auto n=s.find('_');
    return n!=Text::npos && n+1<s.size()?char(std::tolower((unsigned char)s[n+1])):0;
}
inline int number(const Text &s,int fallback) {
    try {
        size_t n=0; int value=std::stoi(s,&n);
        if(n==s.size()) return value;
    } catch(const std::exception &) {}
    return fallback;
}
inline unsigned codepoint(std::string_view s,size_t &i) {
    unsigned c=uint8_t(s[i++]);
    if(c<128) return c;
    if(c<194 || c>244) return 0xfffd;
    int n=c<224?1:c<240?2:3;
    unsigned min=n==1?128:n==2?2048:65536;
    c&=(1u<<(6-n))-1;
    while(n--) {
        if(i>=s.size() || (s[i]&0xc0)!=0x80) return 0xfffd;
        c=(c<<6)|(s[i++]&63);
    }
    return c<min || c>0x10ffff || (c>=0xd800 && c<=0xdfff)?0xfffd:c;
}
inline Text unicode(unsigned c) {
    if(c<128) return Text(1,char(c));
    Text s;
    if(c>=65536) { s+=char(240|(c>>18)); s+=char(128|((c>>12)&63)); }
    else if(c>=2048) s+=char(224|(c>>12));
    if(c>=2048) s+=char(128|((c>>6)&63));
    else s+=char(192|(c>>6));
    return s+char(128|(c&63));
}
inline Text encodePath(const Text &s) {
    constexpr char h[]="0123456789ABCDEF";
    Text t;
    for(unsigned char c:s) {
        if(std::isalnum(c) || c=='/' || c=='.' || c=='~' || c=='-' || c=='_') t+=char(c);
        else { t+='%'; t+=h[c>>4]; t+=h[c&15]; }
    }
    return t;
}
inline Text fileUri(const Path &path) { return "file://"+encodePath(fs::absolute(path).string()); }
inline Path fromUri(Text s) {
    if(s.rfind("file://localhost/",0)==0) s.erase(0,16);
    else if(s.rfind("file:///",0)==0) s.erase(0,7);
    else if(s.rfind("file:/",0)==0 && s[6]!='/') s.erase(0,5);
    else return {};
    Text out;
    for(size_t i=0;i<s.size();++i) {
        if(s[i]!='%') out+=s[i];
        else {
            if(i+2>=s.size() || !std::isxdigit(uint8_t(s[i+1])) || !std::isxdigit(uint8_t(s[i+2]))) return {};
            out+=char(std::stoi(s.substr(i+1,2),nullptr,16)); i+=2;
        }
        if(!out.back()) return {};
    }
    return out;
}
struct Box {
    int x=0,y=0,w=0,h=0;
    int right() const { return x+w; }
    int bottom() const { return y+h; }
    bool contains(int u,int v) const { return u>=x && v>=y && u<right() && v<bottom(); }
    Box inset(int n) const { return {x+n,y+n,w-2*n,h-2*n}; }
    Box cut(Box b) const {
        int l=std::max(x,b.x),t=std::max(y,b.y);
        return {l,t,std::max(0,std::min(right(),b.right())-l),std::max(0,std::min(bottom(),b.bottom())-t)};
    }
};
constexpr Colour panel=0x24272e,raised=0x30343e,edge=0x434954,ink=0xf2f5fa,
                 faint=0xabb6c6,accent=0x58ccff,selected=0x164966,muted=0x808b9b;
struct Canvas {
    int w=0,h=0;
    std::vector<Colour> pixels;
    Box clip;
    explicit Canvas(int width,int height);
    Colour &at(int x,int y) { return pixels[size_t(y)*w+x]; }
    void fill(Box b,Colour c);
    void round(Box b,int radius,Colour c);
    void line(double x,double y,double xx,double yy,Colour c,double thick=1.6);
    void circle(int x,int y,int r,Colour c,double thick=1.6);
    void icon(Box box,const Text &id,Colour c);
};
extern "C" {
void DrawBorder(Canvas &,Box,Colour);
void PrintIText(Canvas &,Box,const Text &,Colour colour=ink,int size=14,int alignment=-1);
void DrawImage(Canvas &,Box,const Raster &,double zoom,double dx=0,double dy=0,
               bool smooth=true,int alpha=0,Colour matte=0xffffff);
int IntuiTextLength(const Text &,int size=14);
}
extern "C" Strings wrap(const Text &s,int width,int size=14);
extern "C" Colour parseColour(const Text &s,Colour fallback);
inline Colour blend(Colour dst,Colour src,unsigned coverage) {
    if(coverage>=255) return src&0xffffff;
    unsigned a=coverage+(coverage>>7), b=256-a;
    return ((((src&0xff00ff)*a+(dst&0xff00ff)*b)>>8)&0xff00ff) |
           ((((src&0xff00)*a+(dst&0xff00)*b)>>8)&0xff00);
}
