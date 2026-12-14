#include "hd_finish.h"
#include "gpu/texturedumper.h"
#include "../../third_party/rexliveless/src/image.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace crackdown {
namespace {
using gpu::texturedumper::Level;
constexpr uint8_t ribbon[] = {
#include "hd_ribbon.inc"
};
constexpr uint8_t panel[] = {
#include "hd_panel.inc"
};
constexpr uint8_t insignia[] = {
#include "hd_insignia.inc"
};
constexpr uint8_t enamel[] = {
#include "hd_enamel.inc"
};
constexpr uint8_t atlas[] = {
#include "hd_atlas.inc"
};
constexpr uint8_t print[] = {
#include "hd_print.inc"
};

uint8_t Byte(float f) { return uint8_t(std::clamp(f+.5f,0.f,255.f)); }
struct Sheet {
    int w=0, h=0;
    std::vector<uint8_t> px;
    Sheet(std::span<const uint8_t> png, int width, int height) {
        px = rexglue_guide::image::Decode(png.data(),png.size(),&w,&h);
        if (w!=width || h!=height || px.size()!=size_t(width)*height*4) px.clear();
    }
    const uint8_t* at(int x,int y) const {
        return px.data()+4*(std::clamp(y,0,h-1)*w+std::clamp(x,0,w-1));
    }
};
const Sheet& Material(Face face) {
    switch (face) {
    case Face::Ribbon: { static const Sheet s(ribbon,1586,992); return s; }
    case Face::Panel:  { static const Sheet s(panel,1683,935); return s; }
    case Face::Print:  { static const Sheet s(print,1254,1254); return s; }
    case Face::Map:    { static const Sheet s(atlas,1419,1109); return s; }
    case Face::Sprite: { static const Sheet s(enamel,1774,887); return s; }
    default:           { static const Sheet s(insignia,1254,1254); return s; }
    }
}

// Fit the four fully redrawn emblems to their original visible boxes. A
// map marker's anchor includes its transparent padding. Keep it unchanged.
void Badge(Face face, Level& level, const Sheet& page, int w, int h, bool rgba) {
    struct Box { int x,y,w,h; };
    const Box box = face==Face::ShaiGen ? Box{704,96,447,433} :
                    face==Face::Muertos ? Box{154,679,348,518} :
                    face==Face::Volk ? Box{735,677,378,519} : Box{84,66,492,489};
    int left=w, right=-1, top=h, bottom=-1;
    for (int y=0; y<h; ++y) for (int x=0;x<w;++x) {
        if (level.px[4*(y*w+x)+3]<64) continue;
        left=std::min(left,x); right=std::max(right,x);
        top=std::min(top,y); bottom=std::max(bottom,y);
    }
    if (right<=left || bottom<=top) return;
    std::fill(level.px.begin(),level.px.end(),0);
    for (int y=top; y<=bottom; ++y) for (int x=left; x<=right; ++x) {
        auto* p = level.px.data()+4*(y*w+x);
        unsigned sum[4]{};
        for (int j=0;j<3;++j) for (int i=0;i<3;++i) {
            auto a = page.at(box.x+((x-left)*6+2*i+1)*box.w/(6*(right-left+1)),
                             box.y+((y-top)*6+2*j+1)*box.h/(6*(bottom-top+1)));
            for(int c=0;c<3;++c) sum[c]+=a[c]*a[3];
            sum[3]+=a[3];
        }
        if (sum[3]<9) continue;
        p[3]=uint8_t((sum[3]+4)/9);
        for (int c=0;c<3;++c) {
            unsigned v=sum[c]/sum[3];
            if (face==Face::Locked) v=(sum[0]+2*sum[1]+sum[2])/(4*sum[3]);
            if (face==Face::OutOfReach) v=c==0 ? sum[0]/sum[3] : sum[c]/(6*sum[3]);
            p[rgba ? c : 2-c]=uint8_t(v);
        }
    }
}

// Project the generated pearl finish into each native shape. The local
// coverage slope places its highlight along edges, including inside atlases.
float Pearl(const Sheet& ink,int dx,int dy) {
    return ink.at(887+dx*3,196+dy*9/10)[1]/255.f;
}
}

void PaintInterface(Face face, Level& level, bool rgba) {
    const auto& ink=Material(face);
    if (ink.px.empty()) return;
    const int w=level.pitch/4, h=int(level.px.size()/level.pitch);
    if (face>=Face::Agency) return Badge(face,level,ink,w,h,rgba);
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
        auto* p=level.px.data()+4*(y*w+x);
        if (!p[3]) continue;
        const float u=(x+.5f)/w, v=(y+.5f)/h;
        const auto r=p[rgba ? 0 : 2], g=p[1], b=p[rgba ? 2 : 0];
        const int tone=(r+2*g+b)/4;
        if (face==Face::Print) {
            // Ink density follows each source tone, preserving faces, lettering
            // and landmarks. Avoid a tiled overlay across dark and light areas.
            const auto* a=ink.at(std::clamp(5*tone+(x%32)-16,0,1253),y%1254);
            for (int c=0;c<3;++c) p[c]=Byte(p[c]+.095f*(a[rgba ? c : 2-c]-tone));
        } else if (face==Face::Map) {
            // Use only like-coloured detail from the new illustration. In
            // particular, never paint a generated road across water or land.
            const auto* a=ink.at(int(u*ink.w),int(v*ink.h));
            int error=std::max({std::abs(r-a[0]),std::abs(g-a[1]),std::abs(b-a[2])});
            const float mix=(a[3]/255.f)*.68f*std::clamp((52-error)/26.f,0.f,1.f);
            for(int c=0;c<3;++c) p[c]=Byte(p[c]+mix*(a[rgba ? c : 2-c]-p[c]));
        } else if (face==Face::Ribbon) {
            // The generated recess is almost black. Let it contribute only
            // reflected light, leaving the original blue and scanlines intact.
            // Reduce coverage on this backing alone, below the tabs and type.
            const auto* a=ink.at(int(u*ink.w),448+int(v*101));
            const float reflection=(a[3]/255.f)*.26f;
            for (int c=0;c<3;++c) {
                const int light=std::clamp(a[rgba ? c : 2-c]-p[c],0,96);
                p[c]=Byte(p[c]*1.08f+light*reflection);
            }
            p[3]=Byte(p[3]*.84f);
        } else if (face==Face::Panel) {
            const auto* a=ink.at(54+int(u*1600),25+int(v*885));
            const float mix=(a[3]/255.f)*(b>=r && b>g && tone<130 ? .72f : .12f);
            for (int c=0;c<3;++c) p[c]=Byte(p[c]+mix*(a[rgba ? c : 2-c]-p[c]));
        } else {
            const int dx=(x+1<w?p[7]:p[3])-(x?p[-1]:p[3]);
            const int dy=(y+1<h?p[level.pitch+3]:p[3])-(y?p[3-int(level.pitch)]:p[3]);
            const auto* a=ink.at(int(u*ink.w),446+int(v*440));
            const float shine=Pearl(ink,dx,dy);
            const float glass=b>r+32 && b>g && tone<190 ? .32f : 0.f;
            for(int c=0;c<3;++c) {
                const float color=p[c]+glass*(a[rgba ? c : 2-c]-p[c]);
                p[c]=Byte(color*(.50f+.52f*shine)+(shine-.80f)*22);
            }
        }
    }
}

void PaintHud(gpu::texturedumper::Image& image) {
    // Dedicated compass and reticle already have their own generated levels.
    if (image.levels.size()!=2) return;
    const auto& ink=Material(Face::Sprite);
    if (ink.px.empty()) return;
    auto& dst=image.levels.front();
    const auto& native=image.levels.back();
    const bool mask=image.format==DXGI_FORMAT_R8_UNORM;
    const int channels=mask ? 1 : 4;
    const int w=image.width/2,h=image.height/2;
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
        auto coverage=[&](int i,int j){
            const auto* p=native.px.data()+(std::clamp(j,0,h-1)*w+std::clamp(i,0,w-1))*channels;
            return mask ? int(*p) : (p[0]+2*p[1]+p[2])*p[3]/1020;
        };
        if (!coverage(x,y)) continue;
        const int dx=coverage(x+1,y)-coverage(x-1,y);
        const int dy=coverage(x,y+1)-coverage(x,y-1);
        for(int j=0;j<2;++j) for(int i=0;i<2;++i) {
            auto* p=dst.px.data()+((2*y+j)*2*w+2*x+i)*channels;
            const float shine=Pearl(ink,dx+2*i-1,dy+4*j-2);
            const float weight=mask ? .77f+.23f*shine : .52f+.51f*shine;
            for(int c=0;c<(mask?1:3);++c) p[c]=Byte(p[c]*weight);
        }
    }
}
}
