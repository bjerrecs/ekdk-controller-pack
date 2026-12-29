#pragma once
#include <cmath>
#include <cstdlib>
#include <regex>
#include <string>
namespace ekdk {
// Surface wind from a METAR: true degrees, knots. Forecast groups are not read.
struct Wind {
    bool known=false, variable=false;
    int direction=0, speed=0, gust=0;
    int from=0, to=0;               // variable sector such as 240V300, equal when absent
    std::string time;               // "281950Z"
    bool Calm() const { return known && !speed; }
};
inline Wind ParseWind(std::string metar) {
    static const std::regex trend(R"(\s(TEMPO|BECMG|NOSIG|RMK)\b)"),group(R"(\s(\d{3}|VRB)(\d{2,3})(?:G(\d{2,3}))?(KT|MPS)\b)"),sector(R"(\s(\d{3})V(\d{3})\b)"),time(R"(\s(\d{6}Z)\b)");
    std::smatch found; Wind wind;
    if(metar.size()>4096)return wind;
    if(std::regex_search(metar,found,trend))metar=metar.substr(0,found.position());
    if(std::regex_search(metar,found,time))wind.time=found[1];
    if(!std::regex_search(metar,found,group))return wind;
    const double knots=found[4]=="MPS"?1.944:1;
    wind.variable=found[1]=="VRB";
    if(!wind.variable)wind.direction=std::stoi(found[1]);
    if(wind.direction>360)return wind;
    wind.speed=static_cast<int>(std::lround(std::stoi(found[2])*knots));
    if(found[3].matched)wind.gust=static_cast<int>(std::lround(std::stoi(found[3])*knots));
    wind.known=true;
    if(std::regex_search(metar,found,sector)){wind.from=std::stoi(found[1]);wind.to=std::stoi(found[2]);}
    return wind;
}
// Positive head is a headwind; positive right comes from the right.
struct Components { int head=0, right=0; };
inline Components Split(int direction, int speed, double course) {
    const double angle=(direction-course)*3.141592653589793/180;
    return {static_cast<int>(std::lround(speed*std::cos(angle))),static_cast<int>(std::lround(speed*std::sin(angle)))};
}
// Minutes since the observation, from "ddhhmmZ" and the current UTC day, hour and minute.
inline int Age(const std::string& time, int day, int hour, int minute) {
    if(time.size()!=7)return 0;
    const int stamp=std::stoi(time.substr(0,6)),seen=stamp/10000;
    int days=day-seen;
    if(days<-1)days=1;   // the month changed since
    return days*1440+(hour-stamp/100%100)*60+minute-stamp%100;
}
}
