#include "core/Notes.h"
#include "core/Wind.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace ekdk;
void check(bool good,const std::string& name){if(!good)throw std::runtime_error(name);}
int main(int count,char** arguments){try{
    check(SafeChartUrl("https://aim.naviair.dk/media/test.pdf"),"allow source");
    check(!SafeChartUrl("https://aim.naviair.dk.evil.example/test.pdf")&&!SafeChartUrl("file:///tmp/test.pdf"),"reject external source");
    check(Reciprocal("22L")=="04R" && Reciprocal("36")=="18" && Reciprocal("09")=="27","reciprocal runways");
    check(count>1,"reference data path");
    std::ifstream input(std::string(arguments[1])+"/reference.json",std::ios::binary);
    const auto data=Json::parse(input);
    const Json* ekch=nullptr;
    size_t described=0,routed=0;
    for(const auto& airport:data.at("airports")) {
        if(airport.at("id")=="EKCH")ekch=&airport;
        check(AirportKinds(airport).size()<=6 && AirportKinds(airport).back()=="VIS","tabs end in VIS");
        for(const auto& entry:airport.at("runways")) {
            auto runway=entry.at("id").get<std::string>();
            auto name=airport.at("id").get<std::string>()+" "+runway;
            check(std::abs(std::remainder(FinalCourse(airport,runway)-entry.at("magneticBearing").get<double>(),360.0))<8,name+" course");
            for(const auto& kind:Kinds(airport,runway)) {
                if(kind=="VIS")continue;
                auto procedure=Describe(airport,runway,kind);++described;
                check(!procedure.fix.empty(),name+" "+kind+" has a start");
                check((kind=="ILS")==!procedure.frequency.empty() || kind=="LOC",name+" "+kind+" frequency");
                for(const auto& fix:procedure.fixes) {
                    check(fix.name!=procedure.fix,name+" does not repeat the straight-in fix");
                    if(fix.role!="IAF" || procedure.legs.empty())continue;
                    auto route=Route(procedure,fix.name,Position(entry));
                    check(route.size()>=2 && Miles(route.front(),fix.at)<0.1 && Miles(route.back(),Position(entry))<0.1,name+" "+kind+" route from "+fix.name);
                    double length=0;for(size_t i=1;i<route.size();++i)length+=Miles(route[i-1],route[i]);
                    check(length<60,name+" "+kind+" route length");++routed;
                }
            }
        }
    }
    check(described>40 && routed>80,"procedures covered");
    check(ekch,"EKCH present");
    auto ils=Describe(*ekch,"22L","ILS");
    check(ils.fix=="CH610" && ils.alt==2500 && ils.frequency=="109.50" && ils.reference=="OXS 216\xC2\xB0" && ils.fixes.size()==4 && ils.fixes.back().role=="FAF","EKCH ILS 22L");
    check((Kinds(*ekch,"22L")==std::vector<std::string>{"ILS","RNP","VIS"}) || Kinds(*ekch,"22L").front()=="ILS","ILS first");
    check(Describe(*ekch,"22L","VIS").fix.empty(),"no invented visual fix");

    auto wind=ParseWind("EKRK 281950Z AUTO 27017G28KT 240V300 9999 BKN022/// 06/03 Q1002 TEMPO 09040KT");
    check(wind.known && wind.direction==270 && wind.speed==17 && wind.gust==28 && wind.from==240 && wind.to==300 && wind.time=="281950Z","METAR wind");
    check(ParseWind("EKCH 281950Z VRB03KT CAVOK").variable && ParseWind("EKCH 281950Z 00000KT CAVOK").Calm() && ParseWind("EKCH 281950Z 27010MPS").speed==19,"variable, calm and metric wind");
    check(!ParseWind("EKCH 281950Z /////KT 9999 TEMPO 27018G28KT").known && !ParseWind("").known && !ParseWind("EKCH 281950Z 99910KT").known,"missing wind is not taken from the forecast");
    auto parts=Split(260,14,270);check(parts.head==14 && parts.right==-2,"runway 27 with 260/14: head 14, left 2");
    parts=Split(260,14,90);check(parts.head==-14 && parts.right==2,"tailwind on the other end");
    check(Age("281950Z",28,20,10)==20 && Age("282350Z",29,0,10)==20 && Age("312350Z",1,0,10)==20,"observation age across days and months");

    const std::string text="# intro\r\n[EKCH]\r\nplain\r\n\r\n[ekch 22l 22R]\r\nT | both\r\n[EKCH 22L ILS]\r\nM | missed | more\r\n[EKBI]\r\nother\r\n";
    auto parsed=notes::Parse(text,true);
    check(parsed.size()==4 && parsed[0].title.empty() && parsed[1].runways.size()==2 && parsed[2].kinds.contains("ILS") && parsed[2].text=="missed | more","parse headings and entries");
    auto match=notes::Match(parsed,"EKCH","22L","ILS");
    check(match.size()==3 && match[0].title=="M" && match[2].text=="plain","most specific first");
    check(notes::Match(parsed,"EKCH","","").size()==1 && notes::Match(parsed,"EKCH","22L","RNP").size()==2,"entries stay in their scope");
    check(notes::Parse("lost\n[EKCH]\n",true).empty(),"text before a heading ignored");
    auto added=notes::Add(text,"EKCH","22R","new");
    check(notes::Match(notes::Parse(added,true),"EKCH","22R","").size()==3 && added.starts_with("# intro\r\n"),"add keeps the rest");
    added=notes::Add(added,"EKCH","22R","second");
    check(notes::Parse(added,true).size()==6 && added.find("[EKCH 22R]")==added.rfind("[EKCH 22R]"),"second note reuses the heading");
    check(notes::Add(text,"EKCH",""," \t ")==text,"empty note ignored");
    check(notes::Clean("[EKBI] #\r\nx")=="EKBI] #  x" && notes::Clean(std::string(599,'a')+"\xC3\xB8").size()==599,"typed text stays one valid line");
    auto changed=added;
    check(notes::Replace(changed,2,"plain","better") && changed.find("better")!=std::string::npos,"replace");
    check(!notes::Replace(changed,2,"plain","worse") && changed.find("worse")==std::string::npos,"never overwrite a line that changed");
    check(notes::Replace(changed,2,"better","") && notes::Parse(changed,true).size()==5,"clearing removes");
    std::cout<<"Reference model tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
