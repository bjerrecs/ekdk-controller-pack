#include "Panel.h"
#include "Draw.h"
#include "Objects.h"

namespace ekdk {
namespace {
constexpr double rad=3.141592653589793/180;
POINT Polar(POINT centre,double radius,double degrees){return {centre.x+std::lround(std::sin(degrees*rad)*radius),centre.y-std::lround(std::cos(degrees*rad)*radius)};}
void Disc(HDC dc,POINT centre,int radius,COLORREF color){
    auto brush=CreateSolidBrush(color);auto oldBrush=SelectObject(dc,brush);auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
    Ellipse(dc,centre.x-radius,centre.y-radius,centre.x+radius+2,centre.y+radius+2);
    SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(brush);
}
// A piece of the ring, clockwise between two bearings.
void Sector(HDC dc,POINT centre,double inner,double outer,double from,double to,COLORREF color){
    std::vector<POINT> points;
    const int steps=std::max(1,static_cast<int>((to-from)/6));
    for(int i=0;i<=steps;++i)points.push_back(Polar(centre,outer,from+(to-from)*i/steps));
    for(int i=steps;i>=0;--i)points.push_back(Polar(centre,inner,from+(to-from)*i/steps));
    auto brush=CreateSolidBrush(color);auto pen=CreatePen(PS_SOLID,1,color);auto oldBrush=SelectObject(dc,brush),oldPen=SelectObject(dc,pen);
    Polygon(dc,points.data(),static_cast<int>(points.size()));
    SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(pen);DeleteObject(brush);
}
}
void Panel::DrawRoseIcon(HDC dc,RECT area) const {
    POINT centre{(area.left+area.right)/2,(area.top+area.bottom)/2};
    for(int bearing=0;bearing<360;bearing+=45)Sector(dc,centre,6,7,bearing-13,bearing+13,muted);
    const auto wind=plugin.WindAt(view.airport);
    const int from=wind.known&&!wind.variable&&wind.speed?wind.direction:315;
    const POINT needle[]{centre,Polar(centre,6,from-22),Polar(centre,6,from+22)};
    auto brush=CreateSolidBrush(red);auto oldBrush=SelectObject(dc,brush);auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
    Polygon(dc,needle,3);SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(brush);
}
// The chosen runway, otherwise the active arrival runway, otherwise the active departure runway.
std::string Panel::RoseRunway() const {
    if(!view.runway.empty())return view.runway;
    for(const auto* wanted:{"ARR","DEP"})for(const auto& runway:plugin.Airport(view.airport).at("runways")) {
        auto id=runway.at("id").get<std::string>();
        if(plugin.Activity(view.airport,id).find(wanted)!=std::string::npos)return id;
    }
    return {};
}
void Panel::DrawRose(Canvas& c,RECT area) {
    auto dc=c.dc;
    constexpr int radius=74;
    const auto wind=plugin.WindAt(view.airport);
    const auto runway=RoseRunway();
    const double course=runway.empty()?0:FinalCourse(plugin.Airport(view.airport),runway);
    Fill(dc,area,bg);Add(Shield,"wind-rose",area,wind.known?"Wind from the latest METAR, true degrees":"Waiting for a METAR");
    int saved=SaveDC(dc);IntersectClipRect(dc,area.left,area.top,area.right,area.bottom);
    const POINT centre{area.left+(view.panel?radius+14:(area.right-area.left)/2),area.top+radius+(view.panel?10:18)};
    if(!runway.empty()) {
        auto from=Polar(centre,radius+8,course),to=Polar(centre,radius+8,course+180);
        Stroke(dc,from.x,from.y,to.x,to.y,line,9);
    }
    for(int bearing=0;bearing<360;bearing+=10)Sector(dc,centre,radius-3,radius,bearing+1.8,bearing+8.2,white);
    if(wind.known && wind.from!=wind.to)Sector(dc,centre,radius-4,radius+1,wind.from,wind.to>wind.from?wind.to:wind.to+360,orange);
    const bool steady=wind.known && !wind.variable && wind.speed;
    if(steady)Sector(dc,centre,40,radius-5,wind.direction-5,wind.direction+5,red);
    for(int bearing=30;bearing<=360;bearing+=30){auto at=Polar(centre,radius-17,bearing);c.Text(std::to_string(bearing),{at.x-14,at.y-8,at.x+14,at.y+8},white,Canvas::Small,DT_CENTER);}
    Disc(dc,centre,36,line);
    auto middle=[&](const std::string& text,int from,int to,COLORREF color,Canvas::Style style){c.Text(text,{centre.x-36,centre.y+from,centre.x+37,centre.y+to},color,style,DT_CENTER);};
    if(!wind.known)middle("No METAR",-10,10,white,Canvas::Small);
    else if(wind.Calm())middle("Calm",-12,12,white,Canvas::Large);
    else {
        std::string direction=wind.variable?"VRB":std::to_string(wind.direction);
        if(!wind.variable){while(direction.size()<3)direction="0"+direction;direction+="\xC2\xB0";}
        middle(direction,-25,-1,white,Canvas::Large);
        middle(std::to_string(wind.speed)+(wind.gust?" G"+std::to_string(wind.gust):"")+" kt",0,18,white,Canvas::Strong);
    }
    // Components for the runway, with the gust value after them.
    std::string along,across;
    if(steady && !runway.empty()) {
        const auto mean=Split(wind.direction,wind.speed,course),peak=Split(wind.direction,wind.gust,course);
        auto value=[&](int now,int gust){return std::to_string(std::abs(now))+(wind.gust?" G"+std::to_string(std::abs(gust)):" kt");};
        along=(mean.head<0?"Tail ":"Head ")+value(mean.head,peak.head);
        across=mean.right||peak.right?(mean.right<0||peak.right<0?"Left ":"Right ")+value(mean.right,peak.right):"No crosswind";
    }else if(wind.variable && wind.speed && !runway.empty())along="Any direction";
    const COLORREF alongColor=along.starts_with("Tail")&&along.find("Tail 0")!=0?orange:white;
    SYSTEMTIME now;GetSystemTime(&now);
    const bool old=!wind.time.empty() && Age(wind.time,now.wDay,now.wHour,now.wMinute)>75;
    const std::string time=wind.time.size()==7?wind.time.substr(2):"";
    if(view.panel) {
        const int left=centre.x+radius+22,right=area.right-10;int top=area.top+22;
        auto next=[&](const std::string& text,COLORREF color,Canvas::Style style=Canvas::Normal){c.Text(text,{left,top,right,top+row},color,style);top+=row;};
        next(runway.empty()?"No runway":"Runway "+runway,white,Canvas::Strong);next(along,alongColor);next(across,white);next(time.empty()?"":"METAR "+time,old?orange:muted,Canvas::Small);
    }else {
        c.Text(runway,{area.left+8,area.top+3,area.left+50,area.top+21},white,Canvas::Strong);
        c.Text(time,{area.right-60,area.top+3,area.right-8,area.top+21},old?orange:muted,Canvas::Small,DT_RIGHT);
        const int top=area.bottom-row;
        c.Text(along,{area.left+8,top,area.left+106,area.bottom},alongColor);
        c.Text(across,{area.left+100,top,area.right-8,area.bottom},white,Canvas::Normal,DT_RIGHT);
    }
    RestoreDC(dc,saved);
}
}
