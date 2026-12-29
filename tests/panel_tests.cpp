// Headless SDK host: exercises the production panel and real Windows GDI drawing.
// This does not substitute for testing the actual EuroScope host lifecycle.
#include "core/Panel.h"
#include <objidl.h>
#include <gdiplus.h>
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <vector>
#include "core/Objects.h"
struct Hit{int type;std::string id;RECT rect;};
static std::string popup,opened;static int popups=0;static std::map<std::string,std::string> asr;static RECT radar{0,0,800,760};
static std::vector<Hit> hits;
static bool arrivals=true;
static int projections=0;
static bool sectorSelected=false;
namespace EuroScopePlugIn {
// Like EuroScope, hand out sector elements only once a sector file is selected.
void CPlugIn::SelectActiveSectorfile(){sectorSelected=true;}
CSectorElement CPlugIn::SectorFileElementSelectFirst(int kind)const{
    CSectorElement element;
    if(sectorSelected && kind==SECTOR_ELEMENT_RUNWAY)element.m_Position=0;
    return element;
}
CSectorElement CPlugIn::SectorFileElementSelectNext(CSectorElement,int)const{return {};}
const char* CSectorElement::GetAirportName()const{return "EKCH Kastrup";}
const char* CSectorElement::GetRunwayName(int end)const{return end?"04R ":"22L ";}
bool CSectorElement::IsElementActive(bool departure,int end){return !end && (departure!=arrivals);}
POINT CRadarScreen::ConvertCoordFromPositionToPixel(CPosition position){
    ++projections;
    if(position.m_Longitude<9.0)return {static_cast<LONG>(300+(position.m_Longitude-8.70)*1100),static_cast<LONG>(710-(position.m_Latitude-56.20)*1800)};
    return {static_cast<LONG>((position.m_Longitude-12.5)*1100+150),static_cast<LONG>(700-(position.m_Latitude-55.6)*1350)};
}
CPlugIn::CPlugIn(int,const char*,const char*,const char*,const char*):m_pPluginData(nullptr){}
CPlugIn::~CPlugIn(){}
CRadarScreen::CRadarScreen():m_pRadarView(nullptr),m_pPlugIn(nullptr){}
RECT CRadarScreen::GetRadarArea(){return radar;}
void CRadarScreen::RequestRefresh(){}
void CRadarScreen::AddScreenObject(int type,const char* id,RECT r,bool,const char*){hits.push_back({type,id,r});}
void CPlugIn::OpenPopupEdit(RECT,int,const char* initial){++popups;popup=initial;}
void CRadarScreen::SaveDataToAsr(const char* name,const char*,const char* value){asr[name]=value;}
const char* CRadarScreen::GetDataFromAsr(const char* name){auto found=asr.find(name);return found==asr.end()?nullptr:found->second.c_str();}
void CPlugIn::DisplayUserMessage(const char*,const char*,const char*,bool,bool,bool,bool,bool){}
}
static void check(bool good,const char* name){if(!good)throw std::runtime_error(name);}
static void save(HBITMAP bitmap,const wchar_t* name){Gdiplus::Bitmap image(bitmap,nullptr);CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};check(image.Save(name,&png,nullptr)==Gdiplus::Ok,"screenshot save");}
int main(){try{
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token;Gdiplus::GdiplusStartup(&token,&input,nullptr);
    auto root=std::filesystem::temp_directory_path()/("ekdk-panel-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(root);
    {
    std::ofstream(root/"state.json")<<R"({"selected":"weather","pins":[{"airport":"EKCH","item":"weather","label":"Weather"}]})";
    ekdk::Plugin plugin(root/"state.json");
    check(!plugin.state.contains("pins"),"obsolete pins dropped");
    check(plugin.Activity("EKCH","22L")=="ARR" && plugin.Activity("EKBI","22L").empty(),"sector runway activity scoped to airport");
    arrivals=false;plugin.OnAirportRunwayActivityChanged();check(plugin.Activity("EKCH","22L")=="DEP","activity refresh");
    arrivals=true;plugin.OnTimer(4);check(plugin.Activity("EKCH","22L")=="DEP","timer waits for its interval");
    plugin.OnTimer(5);check(plugin.Activity("EKCH","22L")=="ARR","timer refreshes activity without the dialog callback");
    ekdk::Panel panel(plugin);
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);HBITMAP bitmap=CreateCompatibleBitmap(screen,800,760);auto old=SelectObject(dc,bitmap);
    auto draw=[&]{RECT canvas{0,0,800,760};auto ground=CreateSolidBrush(RGB(14,20,26));FillRect(dc,&canvas,ground);DeleteObject(ground);hits.clear();projections=0;
        panel.OnRefresh(dc,EuroScopePlugIn::REFRESH_PHASE_BEFORE_TAGS);check(hits.empty(),"the scope drawing never takes clicks");panel.OnRefresh(dc,EuroScopePlugIn::REFRESH_PHASE_AFTER_LISTS);
        for(const auto& hit:hits)check(hit.rect.left>=radar.left&&hit.rect.top>=radar.top&&hit.rect.right<=radar.right&&hit.rect.bottom<=radar.bottom&&hit.rect.right>hit.rect.left&&hit.rect.bottom>hit.rect.top,("control outside the radar area: "+hit.id).c_str());};
    auto count=[&](int type){return std::count_if(hits.begin(),hits.end(),[&](const Hit& hit){return hit.type==type;});};
    auto has=[&](const std::string& id){return std::any_of(hits.begin(),hits.end(),[&](const Hit& hit){return hit.id==id;});};
    auto rect=[&](const std::string& id){auto found=std::find_if(hits.rbegin(),hits.rend(),[&](const Hit& hit){return hit.id==id;});check(found!=hits.rend(),("missing "+id).c_str());return found->rect;};
    auto click=[&](const std::string& id,int mouse=EuroScopePlugIn::BUTTON_LEFT){auto found=std::find_if(hits.rbegin(),hits.rend(),[&](const Hit& hit){return hit.id==id;});check(found!=hits.rend(),("missing hit "+id).c_str());auto hit=*found;panel.OnClickScreenObject(hit.type,hit.id.c_str(),{},hit.rect,mouse);draw();};
    auto answer=[&](const std::string& text){panel.OnFunctionCall(ekdk::EditDone,text.c_str(),{},{});draw();};
    auto command=[&](const std::string& text){check(panel.Command(text),"command handled");draw();};

    // The bar: collapsed, then one step to the right at a time.
    draw();check(hits.size()==2 && has("ident") && has("menu"),"starts as the airport identifier only");save(bitmap,L"bar-1-closed.png");
    click("ident");check(count(ekdk::RunwayButton)==6 && !count(ekdk::KindButton),"runways expand");save(bitmap,L"bar-2-runways.png");
    click("22L");check(has("ILS") && has("RNP") && has("VIS") && !has("more"),"approach types expand");
    click("ILS");check(has("more") && projections>5,"ILS detail and scope drawing");save(bitmap,L"bar-3-ils.png");
    check(rect("ILS").left>=rect("30").right && rect("more").left>rect("ILS").right,"expands to the right");
    click("more");check(has("VOCXI") && has("ODLAQ") && has("EXTAR"),"other fixes");save(bitmap,L"bar-4-fixes.png");
    click("ODLAQ");save(bitmap,L"bar-5-route.png");
    click("22R");check(has("more"),"switching runway keeps the approach type");
    click("22R");check(!count(ekdk::KindButton),"clicking the runway again closes it");
    click("22L");click("ILS");
    click("notes");check(has("add") && !count(ekdk::NoteRow),"shipped procedures cannot be edited");save(bitmap,L"bar-6-notes.png");click("notes");

    // Airport list, its text field and the settings.
    click("menu");check(count(ekdk::AirportRow)==11,"all airports listed");save(bitmap,L"menu.png");
    click("field");check(popups==1,"text field opens an edit box");answer("bi 27 ils");
    check(!count(ekdk::AirportRow) && has("09") && plugin.state["view"]["airport"]=="EKBI" && has("more"),"typed airport, runway and type");
    answer("EKCH");check(has("09"),"a stray edit result is ignored");
    click("menu");click("field");answer("nowhere");check(plugin.state["view"]["airport"]=="EKBI","unknown text changes nothing");click("menu");
    click("menu");click("EKRN");check(has("29"),"picked from the list");save(bitmap,L"bar-ekrn.png");
    command(".ekref EKCH 22L ILS");check(has("more"),"dot command goes straight there");
    click("menu");click("only");check(!has("30") || count(ekdk::AirportRow),"menu stays open while choosing settings");click("menu");
    check(count(ekdk::RunwayButton)==1 && count(ekdk::KindButton)==1,"only the choice is shown");click("menu");click("only");click("ids");click("menu");save(bitmap,L"bar-7-ident.png");click("menu");click("ids");
    click("direct");click("menu");click("22L");click("04L");check(has("more"),"straight to the ILS");click("menu");click("direct");
    click("draw");check(!projections,"scope drawing off");click("draw");check(projections>0,"scope drawing on");click("menu");
    click("menu");click("ident");check(!count(ekdk::AirportRow),"clicking elsewhere closes the menu");

    // Dragging, and staying on the screen.
    command(".ekref reset");click("ident");
    auto area=rect("ident");OffsetRect(&area,200,300);panel.OnMoveScreenObject(ekdk::Ident,"ident",{},area,true);draw();
    check(rect("ident").left==230 && rect("ident").top==360,"moves");
    click("ident");check(count(ekdk::RunwayButton)==6,"the click that ends a drag is ignored");
    area=rect("ident");OffsetRect(&area,900,900);panel.OnMoveScreenObject(ekdk::Ident,"ident",{},area,true);draw();
    click("22L");click("ILS");click("more");click("menu");save(bitmap,L"corner.png");click("menu");click("notes");
    command(".ekref panel");
    Sleep(420);click("ident");check(count(ekdk::AirportRow)==11,"menu fits in the corner");click("ident");

    // The panel shows the same choice in a fixed space.
    command(".ekref reset");command(".ekref EKCH 22L ILS");click("menu");click("panel");
    check(count(ekdk::RunwayButton)==6 && has("shrink") && has("VOCXI") && has("add"),"panel content");
    auto fixed=rect("22L");save(bitmap,L"panel-1.png");
    click("VOCXI");save(bitmap,L"panel-2-route.png");click("RNP");save(bitmap,L"panel-3-rnp.png");
    check(rect("22L").top==fixed.top,"rows stay put between tabs");click("VIS");save(bitmap,L"panel-4-vis.png");click("ILS");
    click("ident");save(bitmap,L"panel-5-menu.png");click("ident");

    // Entering, changing and removing your own notes.
    if(!has("22L"))draw();
    click("add");check(popup.empty(),"empty edit box for a new note");answer("Tower handoff | \xD8resund early, 6 NM");
    check(count(ekdk::NoteRow)==1 || has("note-next"),"own note listed");
    check(std::filesystem::exists(root/"notes.txt"),"notes file written");
    {std::ifstream file(root/"notes.txt",std::ios::binary);std::string content{std::istreambuf_iterator<char>(file),{}};check(content.find("[EKCH 22L]\r\nTower handoff | ")!=std::string::npos && content.find("\xC3\x98resund")!=std::string::npos,"stored readably as UTF-8");}
    int pages=0;while(!count(ekdk::NoteRow)){check(has("note-next") && ++pages<9,"pager reaches every note");click("note-next");}
    save(bitmap,L"panel-6-own-note.png");
    {auto row=std::find_if(hits.begin(),hits.end(),[](const Hit& hit){return hit.type==ekdk::NoteRow;});auto id=row->id;click(id);}
    check(popup=="Tower handoff | \xD8resund early, 6 NM","edit starts from the current text");answer("Tower handoff | 8 NM");
    check(plugin.notes.back().text=="8 NM","note changed");
    {auto row=std::find_if(hits.begin(),hits.end(),[](const Hit& hit){return hit.type==ekdk::NoteRow;});auto id=row->id;click(id);}answer("");
    check(std::none_of(plugin.notes.begin(),plugin.notes.end(),[](const auto& note){return note.own;}),"cleared text removes the note");
    {std::ofstream file(root/"notes.txt",std::ios::binary|std::ios::app);file<<"[EKBI]\r\nFrom Notepad\r\n";}
    std::filesystem::last_write_time(root/"notes.txt",std::filesystem::file_time_type::clock::now()+std::chrono::seconds(3));
    plugin.OnTimer(10);command(".ekref EKBI");check(count(ekdk::NoteRow)==1,"edits made in Notepad appear");save(bitmap,L"panel-7-ekbi.png");

    // Every airport, runway and type in both modes.
    for(bool wide:{false,true}) {
        command(wide?".ekref panel":".ekref bar");
        for(const auto& airport:plugin.data.at("airports"))for(const auto& runway:airport.at("runways")) {
            auto id=runway.at("id").get<std::string>();
            for(const auto& kind:ekdk::Kinds(airport,id)) {
                command(".ekref "+airport.at("id").get<std::string>()+" "+id+" "+kind);check(has(id),"runway shown");
                for(const auto& fix:ekdk::Describe(airport,id,kind).fixes)if(fix.role=="IAF" && wide)check(has(fix.name),(airport.at("id").get<std::string>()+" "+id+" "+kind+" misses "+fix.name).c_str());
            }
        }
    }
    command(".ekref EKYT 26R ILS");save(bitmap,L"panel-8-ekyt.png");

    // Each display file keeps its own layout.
    command(".ekref EKRK 11 ILS");panel.OnAsrContentToBeSaved();check(asr.size()==1 && asr.begin()->second.find(':')==std::string::npos,"ASR value has no separator");
    command(".ekref reset");command(".ekref EKCH");panel.OnAsrContentLoaded(true);draw();check(has("shrink") && has("21"),"layout restored from the ASR");
    asr.begin()->second="{broken";panel.OnAsrContentLoaded(true);draw();check(has("shrink"),"damaged ASR value ignored");
    click("shrink");check(!has("shrink") && has("menu"),"shrinks to the bar");

    // Ground layout: a toggle, attached below the bar or panel.
    auto apart=[&](const RECT& a,const RECT& b){RECT overlap{};return !IntersectRect(&overlap,&a,&b);};
    command(".ekref reset");command(".ekref EKCH 22L ILS");check(!has("map"),"ground off at first");
    click("menu");click("ground");check(has("map") && count(ekdk::AirportRow)==11 && apart(rect("map"),rect("EKCH")) && apart(rect("map"),rect("hide")),"toggle shows it beside the open menu");save(bitmap,L"ground-menu.png");
    check(plugin.state["view"]["ground"]==true,"ground choice saved");
    click("menu");check(rect("map").left==rect("ident").left && rect("map").top==rect("ident").bottom+1,"attached below the bar");save(bitmap,L"ground.png");
    click("notes");check(apart(rect("map"),rect("add")),"notes beside the ground layout");save(bitmap,L"ground-notes.png");click("notes");
    {auto grip=rect("ground-size");OffsetRect(&grip,60,80);panel.OnMoveScreenObject(ekdk::GroundSize,"ground-size",{},grip,true);auto before=rect("map");draw();check(rect("map").right==before.right+60 && rect("map").bottom==before.bottom+80,"resizes");}
    {auto bar=rect("ident");auto map=rect("map");OffsetRect(&bar,40,50);panel.OnMoveScreenObject(ekdk::Ident,"ident",{},bar,true);draw();check(rect("map").left==map.left+40 && rect("map").top==map.top+50,"moves with the bar");}
    Sleep(420);click("ident");check(!has("map"),"closed bar stays minimal");click("ident");check(has("map"),"returns with the bar");
    for(const auto& airport:plugin.data.at("airports")){command(".ekref "+airport.at("id").get<std::string>());{auto map=std::find_if(hits.begin(),hits.end(),[](const Hit& hit){return hit.type==ekdk::GroundMap;});auto hit=*map;panel.OnClickScreenObject(hit.type,hit.id.c_str(),{hit.rect.left+50,hit.rect.top+50},hit.rect,EuroScopePlugIn::BUTTON_LEFT);}draw();
        click("notes");check(has("notes-area") || apart(rect("map"),rect("add")),"notes never tangle with the ground layout");click("notes");}
    command(".ekref EKCH 22L ILS");{auto bar=rect("ident");OffsetRect(&bar,0,900);panel.OnMoveScreenObject(ekdk::Ident,"ident",{},bar,true);draw();check(rect("map").bottom<=rect("ident").top,"opens upwards at the bottom edge");
        auto grip=rect("ground-size");auto map=rect("map");OffsetRect(&grip,0,-40);panel.OnMoveScreenObject(ekdk::GroundSize,"ground-size",{},grip,true);draw();check(rect("map").top==map.top-40 && rect("map").bottom==map.bottom,"resizes upwards");save(bitmap,L"ground-above.png");}
    command(".ekref reset");command(".ekref ground");command(".ekref panel");command(".ekref EKCH 22L ILS");
    check(rect("map").left==rect("ident").left && rect("map").right-rect("map").left==320 && rect("map").top>rect("add").bottom,"attached below the panel at its width");save(bitmap,L"ground-panel.png");
    Sleep(420);click("ident");check(has("map") && apart(rect("map"),rect("hide")) && apart(rect("map"),rect("EKKA")),"panel menu stays clear");save(bitmap,L"ground-panel-menu.png");click("ident");
    radar={0,0,800,520};draw();check(has("map") && rect("map").left>=rect("ident").right,"beside the panel when there is no room below");radar={0,0,800,760};draw();
    command(".ekref ground");check(!has("map"),"command turns it off");command(".ekref bar");
    // Wind rose: an icon after the runways.
    int requests=0;plugin.fetch=[&](const std::wstring& url){++requests;check(url.starts_with(L"https://metar.vatsim.net/EKCH,EKBI"),"one request for the FIR");return std::string("EKCH 281950Z AUTO 27017G28KT 240V300 9999 BKN026/// 07/03 Q1002 TEMPO 09040KT\nEKBI 281950Z VRB03KT CAVOK 07/03 Q1002\nEKYT 281950Z 00000KT CAVOK\nXXXX 281950Z 09010KT\n");};
    auto settle=[&]{for(int i=0;i<100 && !plugin.WindAt("EKCH").known;++i){Sleep(10);plugin.OnTimer(1);}draw();};
    command(".ekref reset");command(".ekref EKCH 22L ILS");plugin.OnTimer(1);check(!requests,"no request while the rose is closed");
    check(rect("rose").left==rect("30").right && rect("rose").right==rect("ILS").left,"icon sits after the runways");
    click("rose");check(has("wind-rose") && rect("wind-rose").top==rect("ident").bottom+1,"rose attached below the bar");save(bitmap,L"rose-waiting.png");
    settle();check(requests==1 && plugin.WindAt("EKCH").gust==28 && !plugin.WindAt("XXXX").known,"METAR downloaded");save(bitmap,L"rose.png");
    for(int i=0;i<20;++i)plugin.OnTimer(1);check(requests==1,"at most one request a minute");
    plugin.OnNewMetarReceived("EKCH","EKCH 281920Z 09010KT CAVOK");check(plugin.WindAt("EKCH").direction==270,"older report ignored");
    plugin.OnNewMetarReceived("EKCH","METAR EKCH 282020Z 26014KT CAVOK");draw();check(plugin.WindAt("EKCH").speed==14,"report received by EuroScope used");
    click("notes");check(apart(rect("wind-rose"),rect("add")) || has("notes-area"),"notes clear of the rose");click("notes");
    click("menu");check(apart(rect("wind-rose"),rect("EKKA")),"menu clear of the rose");click("ground");check(apart(rect("wind-rose"),rect("map")) && apart(rect("map"),rect("EKKA")),"all apart");save(bitmap,L"rose-menu.png");click("menu");
    check(rect("wind-rose").top==rect("map").top && apart(rect("wind-rose"),rect("map")),"beside the ground layout");save(bitmap,L"rose-ground.png");
    command(".ekref EKCH 04R");save(bitmap,L"rose-tail.png");command(".ekref EKBI 27");save(bitmap,L"rose-variable.png");command(".ekref EKYT");save(bitmap,L"rose-calm.png");
    command(".ekref ground");command(".ekref panel");command(".ekref EKCH 22L ILS");check(rect("wind-rose").left==rect("ident").left && rect("wind-rose").top>rect("add").bottom,"rose below the panel");save(bitmap,L"rose-panel.png");
    command(".ekref ground");check(has("wind-rose") && has("map") && apart(rect("wind-rose"),rect("map")),"rose and ground with the panel");save(bitmap,L"rose-panel-ground.png");
    check(plugin.state["view"]["rose"]==true,"rose choice saved");command(".ekref wind");check(!has("wind-rose"),"command turns it off");command(".ekref reset");

    command(".ekref EKCH 22L ILS");click("more");click("notes");
    auto before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);for(int i=0;i<100;++i)draw();check(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=before+2,"GDI objects leaked");
auto time=[&](const char* name){LARGE_INTEGER rate,start,end;QueryPerformanceFrequency(&rate);QueryPerformanceCounter(&start);for(int i=0;i<100;++i)panel.OnRefresh(dc,EuroScopePlugIn::REFRESH_PHASE_AFTER_LISTS);QueryPerformanceCounter(&end);std::cout<<name<<": "<<(end.QuadPart-start.QuadPart)*10.0/rate.QuadPart<<" ms\n";};
    time("bar, fixes and notes open");click("notes");time("bar, fixes open");click("ident");time("bar closed");command(".ekref panel");time("panel");command(".ekref bar");
    radar={0,0,420,520};draw();click("menu");click("menu");command(".ekref panel");radar={0,0,800,760};draw();
    command(".ekref hide");check(hits.empty()&&!projections,"hide clears everything");command(".ekref");check(!hits.empty(),"command shows it again");
    check(!panel.Command(".ekrefx") && !panel.Command(".other"),"other commands pass through");
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
    }
    std::filesystem::remove_all(root);Gdiplus::GdiplusShutdown(token);
    std::cout<<"Native panel interactions, persistence, rendering and GDI lifetime passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
