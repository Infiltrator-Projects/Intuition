// SPDX-License-Identifier: GPL-3.0-or-later
#include "surface.hpp"
#include "raster.hpp"
#include <dlfcn.h>

namespace {
template<class Function>
Function bind(void *library,const char *name) {
    auto entry=dlsym(library,name);
    if(!entry) throw std::runtime_error(Text("Missing graphics.so function ")+name);
    return reinterpret_cast<Function>(entry);
}
struct Graphics {
    void *library;
    decltype(&graphics::RectFill) RectFill;
    decltype(&graphics::Move) Move;
    decltype(&graphics::Draw) Draw;
    decltype(&graphics::DrawEllipse) DrawEllipse;
    Graphics():library(dlopen("/System/Libraries/Interface/Graphics.so",RTLD_NOW|RTLD_LOCAL)) {
        if(!library) throw std::runtime_error("Cannot load Graphics.so");
        try {
            RectFill=bind<decltype(RectFill)>(library,"RectFill");
            Move=bind<decltype(Move)>(library,"Move");
            Draw=bind<decltype(Draw)>(library,"Draw");
            DrawEllipse=bind<decltype(DrawEllipse)>(library,"DrawEllipse");
        } catch(...) {
            dlclose(library);
            throw;
        }
    }
    Graphics(const Graphics &)=delete;
    ~Graphics() {dlclose(library);}
};
const Graphics &raster() {
    static const Graphics module;
    return module;
}
graphics::RastPort port(Canvas &c,Colour colour,double width=1.6) {
    auto clip=Box{0,0,c.w,c.h}.cut(c.clip);
    return {c.pixels.data(),c.pixels.size(),c.w,c.h,
            clip.x,clip.y,clip.right(),clip.bottom(),colour,width};
}
}

Canvas::Canvas(int width,int height):w(width),h(height),clip{0,0,w,h} {
    if(w<=0 || h<=0 || size_t(w)*h>67108864) throw std::runtime_error("Window is too large.");
    pixels.resize(size_t(w)*h);
}
void Surface::fill(Box b,Colour colour) {
    if(b.w<=0 || b.h<=0) return;
    auto rp=port(*this,colour);
    raster().RectFill(rp,b.x,b.y,b.right()-1,b.bottom()-1);
}
void DrawBorder(Canvas &canvas,Box b,Colour c) {
    canvas.fill({b.x,b.y,b.w,1},c); canvas.fill({b.x,b.bottom()-1,b.w,1},c);
    canvas.fill({b.x,b.y,1,b.h},c); canvas.fill({b.right()-1,b.y,1,b.h},c);
}
void fillRounded(graphics::RastPort rp,int x,int y,int width,int height,int radius) {
    if(width<=0 || height<=0) return;
    const int r=std::clamp(radius,0,std::min(width,height)/2);
    const int right=x+width-1,bottom=y+height-1;
    auto fill=raster().RectFill;
    if(height>2*r) fill(rp,x,y+r,right,bottom-r);
    for(int i=0;i<r;++i) {
        const double d=r-i-.5;
        const int inset=r-int(std::sqrt(double(r)*r-d*d)+.5);
        fill(rp,x+inset,y+i,right-inset,y+i);
        fill(rp,x+inset,bottom-i,right-inset,bottom-i);
    }
}
void Surface::round(Box b,int r,Colour c) {
    fillRounded(port(*this,c),b.x,b.y,b.w,b.h,r);
}
void Surface::line(double x,double y,double xx,double yy,Colour c,double t) {
    auto rp=port(*this,c,t);
    auto &api=raster();
    api.Move(rp,x,y);
    api.Draw(rp,xx,yy);
}
void Surface::circle(int x,int y,int r,Colour c,double t) {
    auto rp=port(*this,c,t);
    raster().DrawEllipse(rp,x,y,r,r);
}
void DrawImage(Canvas &canvas,Box box,const Raster &im,double zoom,double dx,double dy,bool smooth,int alpha,Colour matte) {
    if(im.cols<=0 || im.rows<=0 || size_t(im.cols)*im.rows>im.pixels.size() || !(zoom>0)) return;
    int sw=std::max(1,int(std::lround(zoom*im.cols))),sh=std::max(1,int(std::lround(zoom*im.rows)));
    int l=box.x+int(std::lround((box.w-sw)*.5+dx)),t=box.y+int(std::lround((box.h-sh)*.5+dy));
    Box area=canvas.clip.cut(box).cut({l,t,sw,sh});
    if(!area.w || !area.h) return;
    struct Tap { int p,q; unsigned weight; };
    auto sample=[&](int u,int extent,int count) {
        double pos=(u+.5)*count/extent;
        if(!smooth || zoom>4) { int i=std::min(int(pos),count-1); return Tap{i,i,0}; }
        pos=std::clamp(pos-.5,0.,double(count-1));
        return Tap{int(pos),std::min(int(pos)+1,count-1),unsigned((pos-int(pos))*256+.5)};
    };
    std::vector<Tap> samples;
    samples.reserve(area.w);
    for(int x=area.x;x<area.right();++x) samples.push_back(sample(x-l,sw,im.cols));
    for(int y=area.y;y<area.bottom();++y) {
        auto row=sample(y-t,sh,im.rows);
        auto *a=im.pixels.data()+size_t(row.p)*im.cols;
        auto *b=im.pixels.data()+size_t(row.q)*im.cols;
        for(int x=area.x;x<area.right();++x) {
            auto col=samples[x-area.x];
            Colour bg=alpha==1?(((x/12+y/12)&1)?0x9a9ea4u:0x777b82u):alpha==2?matte:canvas.at(x,y);
            auto opaque=[&](Colour p){return im.alpha?blend(bg,p,p>>24):p&0xffffff;};
            auto mix=[&](const Colour *p){
                Colour c=opaque(p[col.p]);
                if(!col.weight) return c;
                return blend(c,opaque(p[col.q]),col.weight);
            };
            auto p=mix(a);
            canvas.at(x,y)=row.weight?blend(p,mix(b),row.weight):p;
        }
    }
}
void Surface::icon(Box b,const Text &id,Colour c) {
    int x=b.x+b.w/2,y=b.y+b.h/2;
    auto l=[&](int a,int d,int u,int v){line(x+a,y+d,x+u,y+v,c);};
    if(id=="open" || id=="folder") {
        l(-8,5,-8,-6); l(-8,-6,-2,-6); l(-2,-6,0,-4); l(0,-4,6,-4); l(6,-4,6,-2);
        l(-8,5,-5,-1); l(-5,-1,9,-1); l(9,-1,6,5); l(6,5,-8,5);
    } else if(id=="home") {
        l(-8,0,0,-7);l(0,-7,8,0);l(-6,-1,-6,7);l(-6,7,6,7);l(6,7,6,-1);l(-1,7,-1,2);l(-1,2,2,2);l(2,2,2,7);
    } else if(id=="up") {
        l(-6,-1,0,-7);l(0,-7,6,-1);l(0,-7,0,7);
    } else if(id=="refresh") {
        for(int i=0;i<23;++i) {
            auto a=(i+1)*.23, d=a+.23;
            line(x+7*std::cos(a),y+7*std::sin(a),x+7*std::cos(d),y+7*std::sin(d),c);
        }
        l(1,-3,7,-4);l(7,-4,6,-10);
    } else if(id=="file") {
        DrawBorder(*this,{x-6,y-8,12,17},c);l(-3,-3,2,-3);l(-3,0,2,0);l(-3,3,1,3);
    } else if(id=="previous" || id=="next") {
        int dir=id=="next"?1:-1; l(-3*dir,-6,3*dir,0); l(3*dir,0,-3*dir,6);
    } else if(id=="out" || id=="in") {
        circle(x-2,y-2,5,c); l(2,2,7,7); l(-4,-2,0,-2);
        if(id=="in") l(-2,-4,-2,0);
    } else if(id=="gallery") {
        for(int i:{-7,1}) for(int j:{-7,1}) DrawBorder(*this,{x+i,y+j,6,6},c);
    } else if(id=="sidebar") {
        DrawBorder(*this,{x-8,y-6,16,13},c); l(2,-5,2,5);
    } else if(id=="left" || id=="right") {
        int dir=id=="right"?1:-1;
        for(int i=0;i<22;i++) {
            double a=(i-2)*.227,d=a+.227;
            line(x+dir*6*std::cos(a),y+6*std::sin(a),x+dir*6*std::cos(d),y+6*std::sin(d),c);
        }
        l(1,-6,5*dir,-6); l(5*dir,-6,2*dir,-9); l(5*dir,-6,2*dir,-3);
    } else if(id=="normal") {
        DrawBorder(*this,{x-7,y-7,15,15},c); l(-2,-2,0,-4); l(0,-4,0,4); l(-2,4,2,4);
    } else if(id=="fit" || id=="fullscreen") {
        for(int i:{-1,1}) for(int j:{-1,1}) {
            l(i*4,j*7,i*7,j*7); l(i*7,j*4,i*7,j*7);
            if(id=="fullscreen") l(i*2,j*2,i*6,j*6);
        }
        if(id=="fit") DrawBorder(*this,{x-3,y-2,7,5},c);
    } else if(id=="slides") {
        DrawBorder(*this,{x-8,y-6,17,12},c);
        l(-1,-3,2,0); l(2,0,-1,3); l(-1,-3,-1,3); l(0,5,0,8); l(-4,8,4,8);
    } else if(id=="check") { l(-5,0,-1,4); l(-1,4,6,-4); }
    else if(id=="close") {l(-5,-5,5,5);l(-5,5,5,-5);}
    else PrintIText(*this,b,id,c,13,0);
}
