#include "Panel.h"
#include "Draw.h"
#include <array>

namespace ekdk {
// The chosen approach at its true position, drawn under EuroScope's tags.
void Panel::DrawApproach(HDC dc,RECT radar) {
    if(!view.draw || view.runway.empty() || view.kind.empty() || !(view.panel || view.open))return;
    const auto& airport=plugin.Airport(view.airport);
    const auto* runway=Runway(airport,view.runway);
    if(!runway)return;
    auto pixel=[&](Point at){EuroScopePlugIn::CPosition position;position.m_Latitude=at.lat;position.m_Longitude=at.lon;return ConvertCoordFromPositionToPixel(position);};
    auto path=[&](const std::vector<Point>& points,COLORREF color,int width=1,int style=PS_SOLID){
        for(size_t i=1;i<points.size();++i){auto a=pixel(points[i-1]),b=pixel(points[i]);Stroke(dc,a.x,a.y,b.x,b.y,color,width,style);}
    };
    int saved=SaveDC(dc);IntersectClipRect(dc,radar.left,radar.top,radar.right,radar.bottom);SetBkMode(dc,TRANSPARENT);SetROP2(dc,R2_COPYPEN);
    const auto threshold=Position(*runway);
    const double outbound=FinalCourse(airport,view.runway)+180;
    const auto procedure=Describe(airport,view.runway,view.kind);
    if(view.kind=="VIS" || (procedure.legs.empty() && view.kind!="ILS" && view.kind!="LOC"))path({threshold,Along(threshold,outbound,8)},blue,1,PS_DASH);
    else {
        const auto& end=procedure.faf.name.empty()?procedure.straight:procedure.faf;
        double reach=end.name.empty()?8:std::min(9.0,Miles(threshold,end.at)+0.8);
        if(view.kind=="ILS" || view.kind=="LOC")for(int side:{-3,3})path({threshold,Along(threshold,outbound+side,reach)},blue);
        for(const auto& leg:procedure.legs){std::vector<Point> points;for(const auto& fix:leg)points.push_back(fix.at);path(points,blue);}
        if(!procedure.straight.name.empty() && !procedure.faf.name.empty())path({procedure.straight.at,procedure.faf.at},blue,2);
        if(!end.name.empty())path({end.at,threshold},blue,2);
        if(!pinned.empty())path(Route(procedure,pinned,threshold),white,2);
        std::vector<Fix> marks=procedure.fixes;
        if(!procedure.straight.name.empty())marks.insert(marks.begin(),procedure.straight);
        Canvas c(dc);
        std::vector<RECT> taken;
        for(const auto& fix:marks){auto p=pixel(fix.at);taken.push_back({p.x-6,p.y-6,p.x+6,p.y+6});}
        for(const auto& fix:marks) {
            auto p=pixel(fix.at);
            if(!PtInRect(&radar,p))continue;
            const bool initial=fix.role=="IAF";
            const auto color=initial&&fix.name==pinned?white:blue;
            // Triangle for an initial fix, square for intermediate, diamond for final.
            std::vector<POINT> shape=initial?std::vector<POINT>{{p.x,p.y-5},{p.x+5,p.y+4},{p.x-5,p.y+4}}:fix.role=="FAF"?std::vector<POINT>{{p.x,p.y-5},{p.x+5,p.y},{p.x,p.y+5},{p.x-5,p.y}}:std::vector<POINT>{{p.x-3,p.y-3},{p.x+3,p.y-3},{p.x+3,p.y+3},{p.x-3,p.y+3}};
            for(size_t i=0;i<shape.size();++i){auto a=shape[i],b=shape[(i+1)%shape.size()];Stroke(dc,a.x,a.y,b.x,b.y,color);}
            auto label=fix.name+(fix.alt?" "+std::to_string(fix.alt):"");
            int w=c.Width(label)+2;
            const std::array<RECT,4> places{{{p.x+8,p.y-8,p.x+8+w,p.y+8},{p.x-8-w,p.y-8,p.x-8,p.y+8},{p.x-w/2,p.y-24,p.x-w/2+w,p.y-8},{p.x-w/2,p.y+8,p.x-w/2+w,p.y+24}}};
            for(auto place:places) {
                RECT overlap{};
                if(place.left<radar.left || place.top<radar.top || place.right>radar.right || place.bottom>radar.bottom)continue;
                if(std::any_of(taken.begin(),taken.end(),[&](RECT other){return IntersectRect(&overlap,&place,&other);}))continue;
                taken.push_back(place);c.Text(label,place,initial?white:blue);break;
            }
        }
    }
    RestoreDC(dc,saved);
}
}
