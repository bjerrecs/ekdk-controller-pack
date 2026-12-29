#pragma once
#include "../core/Model.h"
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <ctime>

namespace ekdk::approaches {
namespace fs=std::filesystem;
constexpr size_t limit=2*1024*1024;
inline std::string Now(){
    auto time=std::time(nullptr);std::tm utc{};gmtime_s(&utc,&time);
    char stamp[16]{};std::strftime(stamp,sizeof(stamp),"%Y%m%d%H%M%S",&utc);return stamp;
}
inline bool ValidStamp(const std::string& stamp){
    if(stamp.size()!=14 || stamp.find_first_not_of("0123456789")!=std::string::npos)return false;
    std::tm date{};date.tm_year=std::stoi(stamp.substr(0,4))-1900;date.tm_mon=std::stoi(stamp.substr(4,2))-1;
    date.tm_mday=std::stoi(stamp.substr(6,2));date.tm_hour=std::stoi(stamp.substr(8,2));
    date.tm_min=std::stoi(stamp.substr(10,2));date.tm_sec=std::stoi(stamp.substr(12,2));
    if(_mkgmtime(&date)<0)return false;
    char normalized[16]{};std::strftime(normalized,sizeof(normalized),"%Y%m%d%H%M%S",&date);
    return stamp==normalized;
}
inline Json Read(const fs::path& path){
    if(fs::file_size(path)>limit)throw std::runtime_error("Approach data too large");
    std::ifstream input(path,std::ios::binary);return Json::parse(input);
}
inline void Validate(const Json& package){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Invalid approach catalogue");};
    require(package.at("schema")==1 && ValidStamp(package.at("effective").get<std::string>()));
    const auto& airports=package.at("airports");require(airports.is_object()&&!airports.empty());
    auto altitude=[&](const Json& item,const char* key){
        if(!item.contains(key))return;
        const auto& feet=item.at(key);
        require(feet.is_number_integer() && feet.get<int>()>=500 && feet.get<int>()<=10000);
    };
    auto point=[&](const Json& fix){
        const auto& id=fix.at("name").get_ref<const std::string&>();
        require(!id.empty() && id.size()<=6 && id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos);
        require(fix.at("lat").is_number() && fix.at("lon").is_number() && std::abs(fix.at("lat").get<double>())<=90 && std::abs(fix.at("lon").get<double>())<=180);
    };
    static const std::set<std::string> types{"ILS","LOC","RNP","VOR","NDB"};
    for(const auto& charts:airports){
        require(charts.is_array() && charts.size()<=256);
        std::set<std::string> names;
        for(const auto& chart:charts){
            auto name=chart.at("name").get<std::string>();
            require(!name.empty() && name.size()<256 && names.insert(name).second);
            require(chart.at("title").is_string() && !chart.at("title").get_ref<const std::string&>().empty());
            require(chart.at("runway").is_string() && types.contains(chart.at("type").get<std::string>()));
            require(SafeChartUrl(chart.at("url").get<std::string>()));
            for(const auto* note:{"iafNote","startNote"})if(chart.contains(note))require(chart.at(note).is_string() && chart.at(note).get_ref<const std::string&>().size()<=64);
            altitude(chart,"startAlt");
            // Optional since 1.1: final approach fix, coded legs and localizer details.
            if(chart.contains("faf")){point(chart.at("faf"));altitude(chart.at("faf"),"alt");}
            if(chart.contains("legs")){
                const auto& legs=chart.at("legs");require(legs.is_array() && legs.size()<=32);
                for(const auto& leg:legs){require(leg.is_array() && leg.size()>1 && leg.size()<=32);for(const auto& fix:leg)point(fix);}
            }
            if(chart.contains("ils")){
                static const std::regex frequency("1[01][0-9]\\.[0-9]{2}"),identifier("[A-Z]{2,4}"),course("[0-3][0-9]{2}");
                const auto& ils=chart.at("ils");
                require(std::regex_match(ils.at("frequency").get_ref<const std::string&>(),frequency));
                if(ils.contains("identifier"))require(std::regex_match(ils.at("identifier").get_ref<const std::string&>(),identifier));
                if(ils.contains("course"))require(std::regex_match(ils.at("course").get_ref<const std::string&>(),course));
            }
            if(!chart.contains("starts"))continue;
            const auto& starts=chart.at("starts");require(starts.is_array() && starts.size()<=32);
            for(const auto& fix:starts){
                auto role=fix.value("role","IAF");
                require(role=="IAF" || role=="IF" || role=="IAF/IF");
                altitude(fix,"alt");point(fix);
            }
        }
    }
}
inline void Load(Json& reference,const fs::path& folder){
    auto now=Now();
    // Files on disk only replace the built-in list when they are newer, so data
    // left behind by an earlier install cannot hide what an update brings.
    std::string best;
    auto describe=[&](bool local){reference["approachSource"]=std::string(local?"Local ":"Data ")+best.substr(0,4)+"-"+best.substr(4,2)+"-"+best.substr(6,2);};
    for(char digit:reference.value("generatedAt",""))if(digit>='0' && digit<='9' && best.size()<14)best+=digit;
    if(ValidStamp(best))describe(false);else best.clear();
    auto consider=[&](const fs::path& path,bool local,const std::string& expected){
        try{
            auto package=Read(path);Validate(package);
            auto stamp=package.at("effective").get<std::string>();
            if(stamp>now || (!local && stamp<=best) || (!expected.empty() && expected!=stamp))return;
            const auto& airports=package.at("airports");
            for(const auto& airport:reference.at("airports")){
                const auto& charts=airports.at(airport.at("id").get<std::string>());
                const auto& runways=airport.at("runways");
                for(const auto& chart:charts)if(std::none_of(runways.begin(),runways.end(),[&](const Json& runway){return runway.at("id")==chart.at("runway");}))return;
            }
            for(auto& airport:reference.at("airports")){
                auto& charts=airport.at("charts");
                // Packages from before 1.1 have no routes or localizers; the same
                // published document still has the ones shipped with this core.
                const auto shipped=charts;
                charts.erase(std::remove_if(charts.begin(),charts.end(),[](const Json& chart){return chart.at("runway")!="";}),charts.end());
                const auto& updated=airports.at(airport.at("id").get<std::string>());
                for(auto chart:updated){
                    for(const auto& known:shipped){
                        if(!(known.at("url")==chart.at("url")) || !(known.at("runway")==chart.at("runway")))continue;
                        for(const auto* key:{"faf","legs","ils"})if(!chart.contains(key) && known.contains(key))chart[key]=known.at(key);
                    }
                    charts.push_back(chart);
                }
            }
            best=stamp;
            describe(local);
        }catch(const std::exception&){}
    };
    consider(folder/"approaches.json",false,"");
    std::error_code error;
    for(fs::directory_iterator entry(folder/"airac",error),end;!error && entry!=end;entry.increment(error)){
        auto path=entry->path();auto stem=path.stem().wstring();
        if(path.extension()!=L".json" || stem.size()!=14 || stem.find_first_not_of(L"0123456789")!=std::wstring::npos)continue;
        auto stamp=path.stem().string();
        if(stamp>best && stamp<=now)consider(path,false,stamp);
    }
    consider(folder/"approaches.local.json",true,"");
}
}
