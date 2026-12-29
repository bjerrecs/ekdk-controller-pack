#include "Panel.h"
#include "Draw.h"
#include "Objects.h"

namespace ekdk {
RECT Panel::DrawGround(Canvas& c,RECT anchor,RECT menuArea,RECT radar) {
    auto& g=ground;
    constexpr int least=180;
    // The panel keeps its fixed width.
    const int width=view.panel?panelWidth:std::clamp<int>(g.width,260,std::max<int>(260,radar.right-radar.left));
    const int height=std::clamp<int>(g.height,least,std::max<int>(least,radar.bottom-radar.top));
    const int below=std::min<int>(height,radar.bottom-anchor.bottom-1),above=std::min<int>(height,anchor.top-1-radar.top);
    const int start=std::clamp<int>(anchor.left,radar.left,std::max<int>(radar.left,radar.right-width));
    const int side=std::max<int>(radar.top,std::min<int>(anchor.top,radar.bottom-height));
    // Below first, shortened if needed, then beside an open menu or the panel, then above.
    std::vector<RECT> places;
    if(below>=least)for(int left:{start,static_cast<int>(menuArea.right)+1})places.push_back({left,anchor.bottom+1,left+width,anchor.bottom+1+below});
    if(view.panel)for(int left:{static_cast<int>(anchor.right)+1,static_cast<int>(anchor.left)-1-width})places.push_back({left,side,left+width,side+height});
    if(above>=least)for(int left:{start,static_cast<int>(menuArea.right)+1})places.push_back({left,anchor.top-1-above,left+width,anchor.top-1});
    auto place=std::find_if(places.begin(),places.end(),[&](const RECT& area){RECT overlap{};return area.left>=radar.left && area.right<=radar.right && !IntersectRect(&overlap,&area,&menuArea);});
    if(place==places.end())return {};
    const RECT area=groundArea=*place;
    groundAbove=area.bottom<=anchor.top;
    auto dc=c.dc;
    const int right=area.right,bottom=area.bottom;
    Fill(dc,area,bg);
    const auto& data=plugin.Airport(view.airport).at("ground");
    const int left=area.left,top=area.top,w=width,h=bottom-top-20;
    double gw=data.at("width"),gh=data.at("height");
    const bool rotate=(gh>gw)!=(h>w);
    if(rotate)std::swap(gw,gh);
    double scale=g.zoom*std::min((w-26)/gw,(h-16)/gh);
    g.mapWidth=gw*scale;g.mapHeight=gh*scale;
    auto origin=[](double& center,double size,int extent){
        double edge=std::min(0.5,(extent/2.0-14)/size);
        center=std::clamp(center,edge,1-edge);
        return extent/2.0-center*size;
    };
    double ox=left+origin(g.centerX,g.mapWidth,w),oy=top+origin(g.centerY,g.mapHeight,h);
    auto project=[&](double east,double down){return POINT{std::lround(ox+(rotate?gw-down:east)*scale),std::lround(oy+(rotate?east:down)*scale)};};
    auto point=[&](const Json& coords){return project(coords[0],coords[1]);};
    RECT viewport{left,top,left+w,top+h};
    Add(GroundMap,"map",viewport,"Click to zoom in, right-click to fit");
    int saved=SaveDC(dc);IntersectClipRect(dc,left,top,left+w,top+h);
    for(const auto& taxi:data.at("taxiways")) {
        const auto& points=taxi.at("points");
        for(size_t index=1;index<points.size();++index){auto from=point(points[index-1]),to=point(points[index]);Stroke(dc,from.x,from.y,to.x,to.y,dimmed);}
    }
    for(const auto& runway:data.at("runways")){auto from=point(runway.at("ends")[0]),to=point(runway.at("ends")[1]);Stroke(dc,from.x,from.y,to.x,to.y,white,4);}
    std::vector<RECT> occupied{{left+w-48,top,left+w,top+49}};
    for(bool runway:{true,false})for(const auto& label:data.at("labels")) {
        if(label.value("kind","")!=(runway?"runway":"taxiway"))continue;
        auto pixel=project(label.at("x"),label.at("y"));
        auto value=label.value("text","");
        if(!runway && g.zoom==1 && value.find_first_of("0123456789")!=std::string::npos)continue;
        int half=c.Width(value,runway?Canvas::Strong:Canvas::Small)/2+2;
        RECT box{pixel.x-half,pixel.y-8,pixel.x+half,pixel.y+8},overlap{};
        if(box.left<left||box.top<top||box.right>left+w||box.bottom>top+h)continue;
        if(!runway&&std::any_of(occupied.begin(),occupied.end(),[&](RECT other){return IntersectRect(&overlap,&box,&other);}))continue;
        occupied.push_back(box);Fill(dc,box,value==view.runway?line:bg);
        c.Text(value,box,runway?(plugin.Activity(view.airport,value).empty()?white:green):orange,runway?Canvas::Strong:Canvas::Small,DT_CENTER);
    }
    double angle=(data.at("north").value("angle",0.0)+(rotate?90:0))*3.141592653589793/180.0;
    int nx=left+w-25,ny=top+25;
    Stroke(dc,nx,ny,nx+std::lround(std::sin(angle)*13),ny-std::lround(std::cos(angle)*13),white);
    int ex=nx+std::lround(std::sin(angle)*19),ey=ny-std::lround(std::cos(angle)*19);
    c.Text("N",{ex-8,ey-8,ex+8,ey+8},muted,Canvas::Small,DT_CENTER);
    RestoreDC(dc,saved);
    c.Text("Restrictions not shown  /  \xC2\xA9 OpenStreetMap, ODbL",{left+10,bottom-20,right-18,bottom},muted,Canvas::Small);
    // The grip sits on the corner away from the bar.
    if(groundAbove){Add(GroundSize,"ground-size",{right-16,top,right,top+16},"Drag to resize",true);for(int inset:{5,9,13})Stroke(dc,right-inset,top+1,right-2,top+inset-1,muted);}
    else{Add(GroundSize,"ground-size",{right-16,bottom-16,right,bottom},"Drag to resize",true);for(int inset:{5,9,13})Stroke(dc,right-inset,bottom-2,right-2,bottom-inset,muted);}
    return area;
}
}
