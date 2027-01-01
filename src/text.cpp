// SPDX-License-Identifier: GPL-3.0-or-later
#include "base.hpp"

namespace {
// Read outlines as data only. No font instructions are interpreted.
struct Point { double x,y; bool on; };
struct Segment { double x,y,u,v; };
struct Glyph { int advance=0,left=0,top=0,w=0,h=0; Bytes alpha; };
using Lines=std::vector<Segment>;
struct Face {
    Bytes data;
    size_t cmap=0,loca=0,glyf=0,hmtx=0;
    unsigned units=0,metrics=0,glyphs=0;
    bool large=false;
    int u(size_t p) const { return (data.at(p)<<8)|data.at(p+1); }
    int s(size_t p) const { return int16_t(u(p)); }
    unsigned d(size_t p) const { return unsigned(u(p))<<16|unsigned(u(p+2)); }
    explicit Face(const Path &file) {
        std::ifstream f(file,std::ios::binary|std::ios::ate);
        auto length=f.tellg();
        if(length<128 || length>32*1024*1024) throw std::runtime_error("No outlines");
        data.resize(length);
        if(!f.seekg(0).read(reinterpret_cast<char*>(data.data()),length)) throw std::runtime_error("Unreadable font");
        std::map<Text,size_t> tables;
        for(int i=0;i<u(4);i++) {
            size_t p=12+16*i;
            auto offset=d(p+8),n=d(p+12);
            if(offset<data.size() && n<=data.size()-offset)
                tables.emplace(Text(reinterpret_cast<char*>(data.data()+p),4),offset);
        }
        auto head=tables.at("head");
        units=u(head+18); large=u(head+50)==1;
        loca=tables.at("loca"); glyf=tables.at("glyf"); hmtx=tables.at("hmtx");
        metrics=u(tables.at("hhea")+34); glyphs=u(tables.at("maxp")+4);
        auto map=tables.at("cmap");
        for(int i=0;i<u(map+2);++i) {
            size_t p=map+4+8*i;
            if(u(p)!=0 && u(p)!=3) continue;
            auto off=map+d(p+4);
            if(u(off)==4) cmap=off;
            if(u(off)==12) { cmap=off; break; }
        }
        if(!cmap || !metrics || units<16 || !glyphs) throw std::runtime_error("Unsupported font tables");
    }
    unsigned index(unsigned code) const {
        if(u(cmap)==12) {
            unsigned a=0,b=std::min(100000u,d(cmap+12));
            while(a<b) {
                unsigned m=(a+b)/2;
                size_t p=cmap+16+12*m;
                if(code<d(p)) b=m;
                else if(code>d(p+4)) a=m+1;
                else return d(p+8)+(code-d(p));
            }
        } else if(code<=65535) {
            int n=u(cmap+6)/2;
            for(int i=0;i<n;++i) {
                auto p=cmap+14+i*2;
                if(code>unsigned(u(p))) continue;
                p+=2+2*n;
                auto start=unsigned(u(p));
                if(code<start) return 0;
                int delta=s(p+2*n);
                p+=4*n;
                if(!u(p)) return (code+delta)&65535;
                int id=u(p+u(p)+2*(code-start));
                return id?(id+delta)&65535:0;
            }
        }
        return 0;
    }
    size_t offset(unsigned id) const { return glyf+(large?d(loca+id*4):2*u(loca+id*2)); }
    void outline(unsigned id,Lines &out,unsigned depth,int &budget) const {
        if(id>=glyphs || depth>8 || --budget<0) throw std::runtime_error("Invalid shape");
        auto p=offset(id);
        if(p>=offset(id+1)) return;
        int contours=s(p); p+=10;
        if(contours<0) {
            unsigned flags;
            do {
                flags=u(p); unsigned child=u(p+2); p+=4;
                int dx=0,dy=0;
                if(flags&1) { dx=s(p);dy=s(p+2);p+=4; }
                else { dx=int8_t(data.at(p));dy=int8_t(data.at(p+1));p+=2; }
                if(!(flags&2)) dx=dy=0;
                auto factor=[&](){ p+=2;return s(p-2)/16384.; };
                double a=1,b=0,c=0,e=1;
                if(flags&8) a=e=factor();
                else if(flags&64) {a=factor();e=factor();}
                else if(flags&128) {a=factor();b=factor();c=factor();e=factor();}
                size_t start=out.size();
                outline(child,out,depth+1,budget);
                auto transform=[&](double &x,double &y){ double x0=x; x=a*x+c*y+dx; y=b*x0+e*y+dy; };
                for(size_t j=start;j<out.size();++j) {
                    auto &t=out[j]; transform(t.x,t.y); transform(t.u,t.v);
                }
            } while(flags&32);
            return;
        }
        if(!contours) return;
        std::vector<size_t> ends;
        for(int i=0;i<contours;i++) { ends.push_back(1+u(p)); p+=2; }
        size_t count=ends.back();
        if(count>16000 || (budget-=int(count))<0) throw std::runtime_error("Too many points");
        p+=2+u(p);
        Bytes flags;
        while(flags.size()<count) {
            auto f=data.at(p++);
            size_t copies=(f&8)?1+data.at(p++):1;
            flags.insert(flags.end(),copies,f);
        }
        std::vector<Point> points(count);
        for(int axis=0;axis<2;++axis) {
            int pos=0;
            for(size_t i=0;i<count;i++) {
                int f=flags[i],positive=f&(16<<axis);
                if(f&(2<<axis)) pos+=(positive?1:-1)*int(data.at(p++));
                else if(!positive) { pos+=s(p); p+=2; }
                points[i].on=f&1;
                (axis?points[i].y:points[i].x)=pos;
            }
        }
        size_t start=0;
        for(auto end:ends) {
            if(end<=start || end>count) throw std::runtime_error("Invalid outline");
            std::vector<Point> ring;
            for(auto i=start;i<end;i++) {
                auto a=points[i],b=points[i+1==end?start:i+1];
                ring.push_back(a);
                if(!a.on && !b.on) ring.push_back({(a.x+b.x)/2,(a.y+b.y)/2,true});
            }
            start=end;
            if(!ring[0].on) std::rotate(ring.begin(),ring.begin()+1,ring.end());
            ring.push_back(ring.front());
            for(size_t j=1;j<ring.size();++j) {
                auto a=ring[j-1],b=ring[j];
                if(b.on) { out.push_back({a.x,a.y,b.x,b.y}); continue; }
                auto c=ring.at(++j);
                double x=a.x,y=a.y;
                for(int k=1;k<=7;k++) {
                    double t=k/7.,q=1-t;
                    double xx=q*q*a.x+2*t*q*b.x+t*t*c.x,yy=q*q*a.y+2*t*q*b.y+t*t*c.y;
                    out.push_back({x,y,xx,yy}); x=xx;y=yy;
                }
            }
        }
    }
    Glyph raster(unsigned id,int size) const {
        Lines lines;
        int budget=20000;
        outline(id,lines,0,budget);
        Glyph g;
        double scale=double(size)/units;
        g.advance=int(std::round(u(hmtx+4*std::min(metrics-1,id))*scale));
        if(lines.empty()) return g;
        double l=0,t=0,r=0,b=0;
        for(auto &a:lines) {
            a.x*=scale;a.u*=scale;a.y*=-scale;a.v*=-scale;
            l=std::min(l,a.x);r=std::max(r,a.x);t=std::min(t,a.y);b=std::max(b,a.y);
        }
        if(r-l>size*5 || b-t>size*5) throw std::runtime_error("Oversize glyph");
        g.left=int(std::floor(l));g.top=int(std::floor(t));
        g.w=int(std::ceil(r))-g.left;g.h=int(std::ceil(b))-g.top;
        g.alpha.resize(g.w*g.h);
        std::vector<std::pair<double,int>> hits;
        for(int j=0;j<g.h*5;++j) {
            double y=g.top+(j+.5)/5;
            hits.clear();
            for(auto a:lines) if((a.y>y)!=(a.v>y))
                hits.emplace_back(a.x+(a.u-a.x)*(y-a.y)/(a.v-a.y)-g.left,a.v>a.y?1:-1);
            std::sort(hits.begin(),hits.end());
            int winding=0;
            double begin=0;
            for(auto [x,dir]:hits) {
                if(!winding) begin=x;
                winding+=dir;
                if(winding) continue;
                for(int k=std::max(0,int(begin));k<g.w && k<x;++k) {
                    double area=std::min(x,k+1.)-std::max(begin,double(k));
                    auto &a=g.alpha[(j/5)*g.w+k];
                    a=uint8_t(std::min(255,int(a+area*51+.5)));
                }
            }
        }
        return g;
    }
};
Glyph fallback(unsigned code,int size) {
    // Seven five-bit rows per character for desktops with no usable outline fonts.
    static const Text keys="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_/:+?! ";
    static const char *rows[]={
        "0e11111f111111","1e11111e11111e","0f10101010100f","1e11111111111e","1f10101e10101f",
        "1f10101e101010","0f10101311110f","1111111f111111","0e04040404040e","0702020202120c",
        "11121418141211","1010101010101f","111b1515111111","11191515131111","0e11111111110e",
        "1e11111e101010","0e11111115120d","1e11111e141211","0f10100e01011e","1f040404040404",
        "1111111111110e","11111111110a04","1111111515150a","11110a040a1111","11110a04040404",
        "1f01020408101f","0e11131519110e","040c040404040e","0e11010204081f","1e01010e01011e",
        "02060a121f0202","1f10101e01011e","0e10101e11110e","1f010204080808","0e11110e11110e",
        "0e11110f01010e","00000000000606","0000001f000000","0000000000001f","01010204081010",
        "00040000000400","0004041f040400","0e110102040004","04040404040004","00000000000000"};
    auto n=code<128?keys.find(char(std::toupper(code))):Text::npos;
    Text data=rows[n==Text::npos?keys.find('?'):n];
    Glyph g;
    g.h=std::max(7,size*3/4);g.w=g.h*5/7;g.advance=g.w+2;g.top=-g.h;
    for(int y=0;y<g.h;++y) for(int x=0;x<g.w;++x)
        g.alpha.push_back((std::stoi(data.substr(2*(y*7/g.h),2),nullptr,16)&(16>>(x*5/g.w)))?255:0);
    return g;
}
const Glyph &glyph(unsigned cp,int size) {
    static auto faces=[] {
        std::vector<Face> out;
        for(auto path:{"dejavu/DejaVuSans.ttf","liberation2/LiberationSans-Regular.ttf",
                       "noto/NotoSans-Regular.ttf","freefont/FreeSans.ttf","unifont/unifont.ttf"}) {
            try { out.emplace_back(Path("/usr/share/fonts/truetype")/path); } catch(const std::exception &) {}
        }
        return out;
    }();
    static thread_local std::map<std::pair<unsigned,int>,Glyph> cache;
    if(cache.size()>=8192) cache.clear();
    auto [it,created]=cache.try_emplace({cp,size});
    if(!created) return it->second;
    for(auto &face:faces) try {
        unsigned index=face.index(cp);
        if(index && index<face.glyphs) { it->second=face.raster(index,size); return it->second; }
    } catch(const std::exception &) {}
    it->second=fallback(cp,size);
    return it->second;
}
}
static Strings splitLines(const Text &,int,int);
int IntuiTextLength(const Text &s,int size,int width,Strings *lines) {
    if(lines) *lines=splitLines(s,width,size);
    int n=0;
    for(size_t i=0;i<s.size();) n+=glyph(codepoint(s,i),size).advance;
    return n;
}
static Strings splitLines(const Text &s,int width,int size) {
    Strings rows;
    Text line;
    int x=0;
    for(size_t i=0;i<s.size();) {
        auto cp=codepoint(s,i);
        if(cp=='\n') { rows.push_back(line);line.clear();x=0;continue; }
        int w=glyph(cp,size).advance;
        if(x+w>width && !line.empty()) {
            auto pos=line.find_last_of(' ');
            rows.push_back(line.substr(0,pos));
            line=pos==Text::npos?"":line.substr(pos+1); x=IntuiTextLength(line,size);
        }
        line+=unicode(cp); x+=w;
    }
    if(!line.empty()) rows.push_back(line);
    return rows;
}
void PrintIText(Canvas &canvas,Box b,const Text &s,Colour colour,int size,int align) {
    auto area=canvas.clip.cut(b);
    if(!area.w || !area.h) return;
    std::deque<unsigned> chars;
    int length=0;
    for(size_t i=0;i<s.size();) {
        auto cp=codepoint(s,i);
        chars.push_back(cp); length+=glyph(cp,size).advance;
    }
    if(length>b.w) {
        int ellipsis=glyph(0x2026,size).advance;
        std::deque<unsigned> tail;
        int space=std::max(0,b.w-ellipsis),used=0;
        while(!chars.empty() && used<space/3) {
            int add=glyph(chars.back(),size).advance;
            if(used+add>space) break;
            used+=add;tail.push_front(chars.back());chars.pop_back();
        }
        length=used+ellipsis;
        auto it=chars.begin();
        for(;it!=chars.end();++it) {
            int add=glyph(*it,size).advance;
            if(length+add>b.w) break;
            length+=add;
        }
        chars.erase(it,chars.end()); chars.push_back(0x2026);
        chars.insert(chars.end(),tail.begin(),tail.end());
    }
    int x=b.x+(align<0?0:align==0?(b.w-length)/2:b.w-length);
    int baseline=b.y+(b.h+int(size*.7))/2;
    for(unsigned c:chars) {
        auto &g=glyph(c,size);
        int l=x+g.left,t=baseline+g.top;
        auto part=area.cut({l,t,g.w,g.h});
        for(int v=part.y;v<part.bottom();++v) for(int u=part.x;u<part.right();++u)
            canvas.at(u,v)=blend(canvas.at(u,v),colour,g.alpha[(v-t)*g.w+u-l]);
        x+=g.advance;
    }
}
