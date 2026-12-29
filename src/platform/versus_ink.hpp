#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace bb::versus {
using Color = uint32_t;
constexpr Color Outline = 0x08080d;
struct Point {
    double x = 0, y = 0;
    Point operator+(Point b) const { return {x+b.x,y+b.y}; }
    Point operator-(Point b) const { return {x-b.x,y-b.y}; }
    Point operator*(double k) const { return {x*k,y*k}; }
    double length() const { return std::sqrt(x*x+y*y); }
    Point unit() const { double n=length(); return n<1.e-6?Point{0,1}:*this*(1/n); }
    Point side() const { return {y,-x}; }
};
inline Point mix(Point a,Point b,double f) { return a+(b-a)*f; }
inline Color tint(Color a,Color b,int w) {
    w=std::clamp(w,0,256);
    Color q=0;
    for (int shift : {16,8,0}) {
        int d=(a>>shift)&255, s=(b>>shift)&255;
        q|=Color((d*(256-w)+s*w)>>8)<<shift;
    }
    return q;
}

// Small, allocation-free vector brush for joint-local costume details and
// HUD art. Fight sprites are drawn once at 4x, then sampled at both sizes.
class Ink {
    Color* to_;
    int width_,height_;
    Point origin_,x_,y_;
    bool soft_=false;
    Point map(Point p) const { return origin_+x_*p.x+y_*p.y; }

    void fill(Point* p,int n, Color col) const {
        double top=height_,bottom=0;
        for (int i=0;i<n;++i) {
            p[i]=map(p[i]);
            top=std::min(top,p[i].y);
            bottom=std::max(bottom,p[i].y);
        }
        if (soft_) { blend(p,n,col,top,bottom); return; }
        const int last=std::min(height_,int(std::ceil(bottom-.5)));
        for(int y=std::max(0,int(std::ceil(top-.5))); y<last; ++y) {
            double cuts[256], row=y+.5;
            int count=0;
            for(int i=0,j=n-1;i<n;j=i++) {
                auto a=p[j], b=p[i];
                if ((a.y>row)==(b.y>row)) continue;
                cuts[count++]=a.x+(row-a.y)*(b.x-a.x)/(b.y-a.y);
            }
            for (int i=1;i<count;++i)
                for (int j=i; j>0 && cuts[j]<cuts[j-1]; --j) std::swap(cuts[j],cuts[j-1]);
            Color* line=to_+size_t(y)*width_;
            for (int k=1;k<count;k+=2) {
                int a=std::max(0,int(std::ceil(cuts[k-1]-.5)));
                int b=std::min(width_,int(std::ceil(cuts[k]-.5)));
                if (b>a) std::fill(line+a,line+b,col|0xff000000u);
            }
        }
    }

    // Four sample rows per pixel with exact overlap along each row, so a
    // streak can thin out to nothing without breaking into dots.
    void blend(const Point* p,int n,Color col,double top,double bottom) const {
        std::array<float,4096> cover;
        const int limit=std::min(width_,int(cover.size()));
        const int last=std::min(height_,int(std::ceil(bottom)));
        for (int y=std::max(0,int(std::floor(top))); y<last; ++y) {
            int from=limit,to=0;
            for (int sample=0; sample<4; ++sample) {
                double cuts[256], row=y+(sample+.5)*.25;
                int count=0;
                for (int i=0,j=n-1;i<n && count<256;j=i++) {
                    auto a=p[j], b=p[i];
                    if ((a.y>row)==(b.y>row)) continue;
                    cuts[count++]=a.x+(row-a.y)*(b.x-a.x)/(b.y-a.y);
                }
                std::sort(cuts,cuts+count);
                for (int k=1;k<count;k+=2) {
                    const double left=std::clamp(cuts[k-1],0.,double(limit));
                    const double right=std::clamp(cuts[k],0.,double(limit));
                    if (right<=left) continue;
                    const int a=int(left), b=std::min(limit,int(std::ceil(right)));
                    if (from>to) { from=a; to=b; std::fill(cover.begin()+a,cover.begin()+b,0.f); }
                    if (a<from) { std::fill(cover.begin()+a,cover.begin()+from,0.f); from=a; }
                    if (b>to) { std::fill(cover.begin()+to,cover.begin()+b,0.f); to=b; }
                    for (int x=a;x<b;++x)
                        cover[x]+=float(std::min(right,x+1.)-std::max(left,double(x)));
                }
            }
            Color* line=to_+size_t(y)*width_;
            for (int x=from;x<to;++x)
                if (const int amount=int(cover[x]*64+.5f); amount>0)
                    line[x]=tint(line[x],col,amount)|0xff000000u;
        }
    }

public:
    Ink(Color* out,int w,int h,double zoom=1,Point origin={})
        : to_(out),width_(w),height_(h),origin_(origin),x_{zoom,0},y_{0,zoom} {}
    Ink local(Point origin,Point down={0,1},double scale=1,double skew=1) const {
        Ink result=*this;
        Point d=down.unit()*scale, r=d.side()*skew;
        result.origin_=map(origin);
        result.x_=x_*r.x+y_*r.y;
        result.y_=x_*d.x+y_*d.y;
        return result;
    }
    Ink stretch(Point origin,double across,double down) const {
        Ink result=*this;
        result.origin_=map(origin);
        result.x_=x_*across;
        result.y_=y_*down;
        return result;
    }
    // Moving effects blend their edges. Fight sprites already sample from 4x.
    Ink soft() const { Ink result=*this; result.soft_=true; return result; }
    void path(Color col,const Point* pts,int n) const {
        if (n<3 || n>256) return;
        Point p[256];
        std::copy_n(pts,n,p);
        fill(p,n,col);
    }
    // A two-coordinate knot is a corner. With four coordinates, the
    // control point precedes the end of a quadratic curve.
    struct Knot {
        Point p,c;
        bool curve;
        Knot(double x,double y):p{x,y},c{},curve(false) {}
        Knot(double a,double b,double x,double y):p{x,y},c{a,b},curve(true) {}
    };
    void cel(Color col,std::initializer_list<Knot> path,double weight=0,Color line=Outline) const {
        Point pts[256];
        int n=0;
        for (auto& knot:path) {
            if (n && knot.curve) {
                Point start=pts[n-1];
                int steps=std::clamp(int(((knot.c-start).length()+(knot.p-knot.c).length())*.33),4,14);
                if (n+steps>256) return;
                for (int j=1;j<steps;++j) {
                    double t=double(j)/steps;
                    pts[n++]=mix(mix(start,knot.c,t),mix(knot.c,knot.p,t),t);
                }
            }
            if (n>=256) return;
            pts[n++]=knot.p;
        }
        if (n<3) return;
        Point q[256];
        std::copy_n(pts,n,q);
        fill(q,n,col);
        if (weight>0) for (int i=0,j=n-1;i<n;j=i++) {
            taper(line,pts[j],pts[i],.5*weight,.5*weight);
            dot(line,pts[i],.5*weight);
        }
    }
    Ink italic(Point origin,double slant) const {
        Ink result=local(origin);
        result.y_=result.y_-result.x_*slant;
        return result;
    }
    Ink tilt(Point origin,double angle,double scale=1) const {
        double a=angle*.017453292519943295;
        return local(origin,{-std::sin(a),std::cos(a)},scale);
    }
    void poly(Color col,std::initializer_list<Point> pts) const {
        if (pts.size()<3 || pts.size()>96) return;
        Point p[96];
        std::copy(pts.begin(),pts.end(),p);
        fill(p,int(pts.size()),col);
    }
    void box(Color col,double x,double y,double w,double h) const {
        poly(col,{{x,y},{x+w,y},{x+w,y+h},{x,y+h}});
    }
    void oval(Color col,Point a,double rx,double ry) const {
        static const auto circle=[]{
            std::array<Point,28> result{};
            for (size_t i=0;i<result.size();++i) {
                double angle=i*6.283185307179586/result.size();
                result[i]={std::cos(angle),std::sin(angle)};
            }
            return result;
        }();
        Point p[28];
        for (size_t i=0;i<circle.size();++i)
            p[i]={a.x+circle[i].x*rx,a.y+circle[i].y*ry};
        fill(p,28,col);
    }
    void dot(Color c,Point a,double r) const { oval(c,a,r,r); }
    void taper(Color c,Point a,Point b,double start,double end) const {
        Point n=(b-a).unit().side();
        poly(c,{a-n*start,a+n*start,b+n*end,b-n*end});
    }
    void stroke(Color c,double width,std::initializer_list<Point> pts,bool closed=false) const {
        if (pts.size()<2 || width<=0) return;
        Point prev=closed?*(pts.end()-1):*pts.begin();
        for (Point p:pts) {
            if ((p-prev).length()>.01) taper(c,prev,p,width*.5,width*.5);
            dot(c,p,width*.5);
            prev=p;
        }
    }
    void shape(Color col,std::initializer_list<Point> pts,double weight=1.05,Color line=Outline) const {
        poly(col,pts);
        stroke(line,weight,pts,true);
    }
};

} // namespace bb::versus
