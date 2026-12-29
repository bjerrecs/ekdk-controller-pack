#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
namespace ekdk {
using Json = nlohmann::json;
inline std::string Lower(std::string value) { std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); }); return value; }
inline std::string Upper(std::string value) { std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c){ return static_cast<char>(std::toupper(c)); }); return value; }
inline bool SafeChartUrl(const std::string& url) { return url.starts_with("https://aim.naviair.dk/") && url.find_first_of("\r\n\"<>") == std::string::npos && Lower(url).ends_with(".pdf"); }

struct Point { double lat=0, lon=0; };
// North/east offset in nautical miles; accurate enough around one aerodrome.
inline Point Offset(Point from, Point to) { return {(to.lat-from.lat)*60, (to.lon-from.lon)*60*std::cos(from.lat*3.141592653589793/180)}; }
inline Point Along(Point from, double course, double miles) {
    constexpr double rad=3.141592653589793/180;
    return {from.lat+std::cos(course*rad)*miles/60, from.lon+std::sin(course*rad)*miles/60/std::cos(from.lat*rad)};
}
inline double Miles(Point a, Point b) { auto d=Offset(a,b); return std::hypot(d.lat,d.lon); }

inline const Json* Runway(const Json& airport, const std::string& id) {
    for(const auto& runway:airport.at("runways"))if(runway.at("id")==id)return &runway;
    return nullptr;
}
inline std::string Reciprocal(const std::string& id) {
    if(id.size()<2)return {};
    int number=std::stoi(id.substr(0,2));
    number=number>18?number-18:number+18;
    auto side=id.size()>2?id[2]:' ';
    return (number<10?"0":"")+std::to_string(number)+(side=='L'?"R":side=='R'?"L":side=='C'?"C":"");
}
inline Point Position(const Json& value) { return {value.at("lat").get<double>(), value.at("lon").get<double>()}; }
// True final course from the two published thresholds.
inline double FinalCourse(const Json& airport, const std::string& id) {
    const auto* here=Runway(airport,id); const auto* there=Runway(airport,Reciprocal(id));
    if(!here)return 0;
    if(!there)return here->value("magneticBearing",0.0);
    auto d=Offset(Position(*here),Position(*there));
    auto course=std::atan2(d.lon,d.lat)*180/3.141592653589793;
    return course<0?course+360:course;
}

inline const std::vector<std::string>& KindOrder() { static const std::vector<std::string> order{"ILS","LOC","RNP","VOR","NDB"}; return order; }
// One chart stands for each approach type: numbered sheets and Y/Z variants of
// a type share their fixes, so take the first with the most published detail.
inline const Json* Approach(const Json& airport, const std::string& runway, const std::string& kind) {
    const Json* best=nullptr; size_t most=0;
    for(const auto& chart:airport.at("charts")) {
        if(chart.at("runway")!=runway || chart.at("type")!=kind || runway.empty())continue;
        size_t detail=(chart.contains("starts")?chart.at("starts").size():0)+(chart.contains("legs")?1:0);
        if(!best || detail>most){best=&chart;most=detail;}
    }
    return best;
}
// Published types, then a visual approach, which every runway has.
inline std::vector<std::string> Kinds(const Json& airport, const std::string& runway) {
    std::vector<std::string> kinds;
    for(const auto& kind:KindOrder())if(Approach(airport,runway,kind))kinds.push_back(kind);
    kinds.push_back("VIS");
    return kinds;
}
inline std::vector<std::string> AirportKinds(const Json& airport) {
    std::vector<std::string> kinds;
    for(const auto& kind:KindOrder())for(const auto& runway:airport.at("runways"))if(Approach(airport,runway.at("id"),kind)){kinds.push_back(kind);break;}
    kinds.push_back("VIS");
    return kinds;
}

struct Fix { std::string role, name; int alt=0; Point at; };
struct Procedure {
    std::string fix, frequency, reference;   // straight-in point, localizer, "OXS 216°"
    int alt=0;
    std::vector<Fix> fixes;                  // every other published fix: IAF, IF, FAF
    std::vector<std::vector<Fix>> legs;      // published path from each initial fix
    Fix straight, faf;                       // empty name when not published
};
inline Fix ReadFix(const Json& value, const std::string& role) { return {role,value.at("name").get<std::string>(),value.value("alt",0),Position(value)}; }
inline Procedure Describe(const Json& airport, const std::string& runway, const std::string& kind) {
    Procedure out;
    const auto* chart=Approach(airport,runway,kind);
    const auto* threshold=Runway(airport,runway);
    if(!chart || !threshold)return out;
    if(chart->contains("ils")) {
        const auto& ils=chart->at("ils");
        out.frequency=ils.value("frequency","");
        out.reference=ils.value("identifier","")+" "+ils.value("course","")+"\xC2\xB0";
    }
    std::vector<Fix> starts;
    if(chart->contains("starts"))for(const auto& fix:chart->at("starts"))starts.push_back(ReadFix(fix,fix.value("role","IAF")));
    // The straight-in fix is the intermediate fix closest to the extended centreline.
    const double course=FinalCourse(airport,runway)*3.141592653589793/180;
    double closest=1e9;
    for(const auto& fix:starts) {
        if(fix.role=="IAF")continue;
        auto d=Offset(Position(*threshold),fix.at);
        double across=std::abs(d.lon*std::cos(course)-d.lat*std::sin(course));
        if(across<closest-0.05){closest=across;out.straight=fix;}
    }
    if(!out.straight.name.empty()){out.fix=out.straight.name;out.alt=out.straight.alt;}
    else {
        out.fix=chart->value("startNote",chart->value("iafNote",""));
        out.alt=chart->value("startAlt",0);
    }
    for(auto fix:starts)if(fix.name!=out.straight.name){fix.role=fix.role=="IF"?"IF":"IAF";out.fixes.push_back(fix);}
    std::stable_sort(out.fixes.begin(),out.fixes.end(),[](const Fix& a,const Fix& b){return a.role=="IAF" && b.role!="IAF";});
    if(chart->contains("faf")){out.faf=ReadFix(chart->at("faf"),"FAF");out.fixes.push_back(out.faf);}
    if(chart->contains("legs"))for(const auto& leg:chart->at("legs")){std::vector<Fix> path;for(const auto& fix:leg)path.push_back(ReadFix(fix,""));out.legs.push_back(path);}
    // Without a coding sheet, join each initial fix straight to the intermediate fix.
    else if(!out.straight.name.empty())for(const auto& fix:out.fixes)if(fix.role=="IAF")out.legs.push_back({fix,out.straight});
    return out;
}
// From one initial fix through every following leg to the runway.
inline std::vector<Point> Route(const Procedure& procedure, const std::string& initial, Point threshold) {
    std::vector<Point> route;
    std::string at=initial;
    for(size_t guard=0;guard<=procedure.legs.size();++guard) {
        const std::vector<Fix>* next=nullptr;
        for(const auto& leg:procedure.legs)if(leg.size()>1 && leg.front().name==at){next=&leg;break;}
        if(!next)break;
        for(const auto& fix:*next)if(route.empty() || Miles(route.back(),fix.at)>0.01)route.push_back(fix.at);
        at=next->back().name;
        if(at==procedure.faf.name)break;
    }
    if(!route.empty()) {
        if(!procedure.faf.name.empty() && at!=procedure.faf.name)route.push_back(procedure.faf.at);
        route.push_back(threshold);
    }
    return route;
}
}
