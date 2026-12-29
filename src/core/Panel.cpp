#include "Panel.h"
#include "Draw.h"
#include "Objects.h"
#include <sstream>
#include <utility>

namespace ekdk {
namespace {
const std::string asrKey="EKDKReference";
struct Part { std::string text; COLORREF color=white; Canvas::Style style=Canvas::Normal; };
struct Cell { int type=0; std::string id; std::vector<Part> parts; COLORREF fill=bg; bool divider=false; std::string tip; int width=0; bool chevron=false; };
constexpr int cellPad=9,partGap=9,chevronWidth=14;
// A small arrow: 0 down, 1 right, -1 left.
void Chevron(HDC dc,int x,int y,int way){
    if(!way){Stroke(dc,x-3,y-1,x,y+2,muted);Stroke(dc,x,y+2,x+4,y-2,muted);}
    else{Stroke(dc,x-way,y-3,x+2*way,y,muted);Stroke(dc,x+2*way,y,x-way*2,y+4,muted);}
}
std::string Feet(int alt){return alt?std::to_string(alt):"";}
bool Has(const std::vector<std::string>& list,const std::string& value){return std::find(list.begin(),list.end(),value)!=list.end();}
}
Panel::Panel(Plugin& owner):plugin(owner) {
    plugin.panels.insert(this);
    // Position and airport carry over from the 1.0 window.
    try{view.airport=plugin.state.value("airport",view.airport);view.x=plugin.state.value("x",view.x);view.y=plugin.state.value("y",view.y);}catch(const std::exception&){}
    if(plugin.state.contains("view"))Load(plugin.state["view"]);
    view.airport=plugin.Airport(view.airport).at("id");
}
Panel::~Panel(){plugin.panels.erase(this);}
Json Panel::Save() const {
    return {{"airport",view.airport},{"x",view.x},{"y",view.y},{"panel",view.panel},{"draw",view.draw},{"ground",view.ground},{"rose",view.rose},{"only",view.only},{"ids",view.ids},{"direct",view.direct},{"notes",view.notes},
        {"gw",ground.width},{"gh",ground.height}};
}
void Panel::Load(const Json& saved) {
    if(!saved.is_object())return;
    auto next=view;auto map=ground;
    try {
        next.airport=plugin.Airport(saved.value("airport",next.airport)).at("id");
        next.x=saved.value("x",next.x);next.y=saved.value("y",next.y);
        next.panel=saved.value("panel",next.panel);next.draw=saved.value("draw",next.draw);next.ground=saved.value("ground",next.ground);next.rose=saved.value("rose",next.rose);next.only=saved.value("only",next.only);
        next.ids=saved.value("ids",next.ids);next.direct=saved.value("direct",next.direct);next.notes=saved.value("notes",next.notes);
        map.width=saved.value("gw",map.width);map.height=saved.value("gh",map.height);
    }catch(const std::exception&){return;}
    view=next;ground=map;
}
void Panel::Persist(){plugin.state["view"]=Save();plugin.Save();}
// Each radar display keeps its own layout. ASR values may not contain a colon.
void Panel::OnAsrContentLoaded(bool) {
    const char* stored=GetDataFromAsr(asrKey.c_str());
    if(!stored)return;
    std::string text=stored;std::replace(text.begin(),text.end(),'=',':');
    auto saved=Json::parse(text,nullptr,false);
    if(!saved.is_discarded())Load(saved);
}
void Panel::OnAsrContentToBeSaved() {
    auto text=Save().dump();std::replace(text.begin(),text.end(),':','=');
    SaveDataToAsr(asrKey.c_str(),"EKDK Controller Pack layout",text.c_str());
}
void Panel::Add(int type,const std::string& id,RECT area,const std::string& tip,bool moves){AddScreenObject(type,id.c_str(),area,moves,ToAnsi(tip).c_str());}

void Panel::ClearChoice(){pinned.clear();firstNote=0;earlierNotes.clear();}
void Panel::ChooseAirport(const std::string& id) {
    if(id!=view.airport){view.runway.clear();view.kind.clear();ground.zoom=1;ground.centerX=ground.centerY=0.5;}
    view.airport=id;view.open=true;menu=false;ClearChoice();
}
std::string Panel::Tab() const {return view.kind.empty()?AirportKinds(plugin.Airport(view.airport)).front():view.kind;}
void Panel::ChooseRunway(const std::string& id) {
    ClearChoice();
    if(id==view.runway){view.runway.clear();return;}
    const auto kinds=Kinds(plugin.Airport(view.airport),id);
    const auto wanted=view.panel?Tab():view.kind;
    view.runway=id;
    view.kind=Has(kinds,wanted)?wanted:view.panel||view.direct?kinds.front():"";
}
void Panel::ChooseKind(const std::string& kind) {
    ClearChoice();
    if(!view.panel && kind==view.kind){view.kind.clear();return;}
    view.kind=kind;
    if(!view.runway.empty() && !Has(Kinds(plugin.Airport(view.airport),view.runway),kind))view.runway.clear();
}
std::vector<notes::Note> Panel::CurrentNotes() const {return notes::Match(plugin.notes,view.airport,view.runway,view.runway.empty()?"":view.kind);}
// "EKBI", "bill", "ekch 22l rnp" or just "30 ils"; false when nothing fits.
bool Panel::Lookup(const std::string& typed) {
    std::istringstream words(Upper(typed));
    bool found=false;
    for(std::string word;words>>word;) {
        const auto& airport=plugin.Airport(view.airport);
        if(word=="VIS" || Has(KindOrder(),word)){if(view.runway.empty() || Has(Kinds(airport,view.runway),word)){if(view.kind!=word)ChooseKind(word);found=true;}continue;}
        if(std::isdigit(static_cast<unsigned char>(word[0]))) {
            if(word.size()==1 || !std::isdigit(static_cast<unsigned char>(word[1])))word="0"+word;
            std::string match;
            for(const auto& runway:airport.at("runways")) {
                auto id=runway.at("id").get<std::string>();
                if(id==word){match=id;break;}
                // "22" means the active one of a parallel pair.
                if(id.starts_with(word) && (match.empty() || (!plugin.Activity(view.airport,id).empty() && plugin.Activity(view.airport,match).empty())))match=id;
            }
            if(!match.empty()){if(match!=view.runway)ChooseRunway(match);found=true;}
            continue;
        }
        std::string match;
        for(const auto& entry:plugin.data.at("airports")) {
            auto id=entry.at("id").get<std::string>();
            if(id==word){match=id;break;}
            if(match.empty() && word.size()>1 && (id.ends_with(word) || Upper(entry.value("name","")).starts_with(word)))match=id;
        }
        if(!match.empty()){ChooseAirport(match);found=true;}
    }
    if(found){view.open=true;menu=false;}
    return found;
}
bool Panel::Command(const std::string& command) {
    if(command!=".ekref" && !command.starts_with(".ekref "))return false;
    auto argument=notes::Trim(Lower(command.substr(6)));
    menu=barNotes=false;
    if(argument=="hide")visible=false;
    else {
        visible=true;
        if(argument=="reset"){auto airport=view.airport;view={};view.airport=airport;ground={};ClearChoice();}
        else if(argument=="panel")view.panel=true;
        else if(argument=="bar")view.panel=false;
        else if(argument=="ground"){view.ground=!view.ground;view.open=true;}
        else if(argument=="wind"){view.rose=!view.rose;view.open=true;}
        else Lookup(argument);
    }
    plugin.RefreshWind();
    Persist();RequestRefresh();return true;
}
void Panel::OpenEdit(Edit purpose,RECT area,const std::string& initial) {
    editing=purpose;editedView=view;
    plugin.OpenPopupEdit(area,EditDone,ToAnsi(initial).c_str());
}
void Panel::OnFunctionCall(int id,const char* text,POINT,RECT) {
    const auto purpose=std::exchange(editing,Edit::None);
    if(id!=EditDone || purpose==Edit::None)return;
    const auto typed=FromAnsi(text?text:"");
    if(purpose==Edit::Airport){if(Lookup(typed))Persist();}
    else if(purpose==Edit::AddNote){if(!notes::Clean(typed).empty())plugin.AddNote(editedView.airport,editedView.runway,typed);}
    else plugin.ChangeNote(edited,typed);
    RequestRefresh();
}

void Panel::OnRefresh(HDC dc,int phase) {
    if(!visible)return;
    auto radar=GetRadarArea();
    if(phase==EuroScopePlugIn::REFRESH_PHASE_BEFORE_TAGS){DrawApproach(dc,radar);return;}
    if(phase!=EuroScopePlugIn::REFRESH_PHASE_AFTER_LISTS)return;
    int saved=SaveDC(dc);
    IntersectClipRect(dc,radar.left,radar.top,radar.right,radar.bottom);
    {
        Canvas c(dc);
        if(view.panel)DrawPanel(c,radar);else DrawBar(c,radar);
    }
    RestoreDC(dc,saved);
}
// A box under the anchor, or above it when there is no room below.
RECT Panel::Beside(RECT anchor,int width,int height,RECT radar) const {
    int left=std::clamp<int>(anchor.left,radar.left,std::max<int>(radar.left,radar.right-width));
    int top=anchor.bottom+1;
    if(top+height>radar.bottom)top=anchor.top-1-height>=radar.top?anchor.top-1-height:std::max<int>(radar.top,radar.bottom-height);
    return {left,top,left+width,top+height};
}
RECT Panel::Attach(RECT anchor,int left,int width,int height,RECT radar,const std::vector<RECT>& taken) const {
    left=std::clamp<int>(left,radar.left,std::max<int>(radar.left,radar.right-width));
    std::vector<RECT> used;
    for(const auto& area:taken)if(!IsRectEmpty(&area))used.push_back(area);
    std::vector<POINT> places;
    std::vector<int> below{anchor.bottom+1},above{anchor.top-1-height};
    for(const auto& area:used){below.push_back(area.bottom+1);above.push_back(area.top-1-height);}
    if(view.panel) {
        // Stacked under the panel, otherwise beside it.
        for(int top:below)places.push_back({left,top});
        const int side=std::max<int>(radar.top,std::min<int>(anchor.top,radar.bottom-height));
        for(int at:{static_cast<int>(anchor.right)+1,static_cast<int>(anchor.left)-1-width}){places.push_back({at,side});for(int top:below)places.push_back({at,top});}
        for(int top:above)places.push_back({left,top});
    }else for(const auto* tops:{&below,&above})for(int top:*tops) {
        places.push_back({left,top});
        for(const auto& area:used)places.push_back({area.right+1,top});
        for(const auto& area:used)places.push_back({area.left-1-width,top});
    }
    for(const auto& place:places) {
        const RECT area{place.x,place.y,place.x+width,place.y+height};RECT overlap{};
        if(area.left<radar.left || area.top<radar.top || area.right>radar.right || area.bottom>radar.bottom || IntersectRect(&overlap,&area,&anchor))continue;
        if(std::none_of(used.begin(),used.end(),[&](const RECT& other){return IntersectRect(&overlap,&area,&other);}))return area;
    }
    return {};
}
RECT Panel::AttachRose(Canvas& c,RECT anchor,int left,RECT radar,const std::vector<RECT>& taken) {
    auto area=Attach(anchor,left,view.panel?panelWidth:200,view.panel?168:200,radar,taken);
    if(!IsRectEmpty(&area))DrawRose(c,area);
    return area;
}
void Panel::DrawBar(Canvas& c,RECT radar) {
    const auto& airport=plugin.Airport(view.airport);
    std::vector<Cell> cells;
    auto fill=[](bool on){return on?line:bg;};
    cells.push_back({Ident,"ident",{{view.airport,white,Canvas::Strong}},head,false,airport.value("name","")+": click to open or close, drag to move"});
    cells.push_back({MenuButton,"menu",{},menu?line:head,false,"Choose airport",22});
    if(view.open) {
        for(const auto& entry:airport.at("runways")) {
            auto id=entry.at("id").get<std::string>();
            if(view.only && !view.runway.empty() && id!=view.runway)continue;
            auto activity=plugin.Activity(view.airport,id);
            cells.push_back({RunwayButton,id,{{id,activity.empty()?white:green,Canvas::Strong}},fill(id==view.runway),false,activity.empty()?"Runway "+id:"Runway "+id+" active: "+activity});
        }
        cells.push_back({RoseButton,"rose",{},fill(view.rose),false,view.rose?"Hide the wind rose":"Show the wind rose",26});
        if(!view.runway.empty()) {
            bool divider=true;
            for(const auto& kind:Kinds(airport,view.runway)) {
                if(view.only && !view.kind.empty() && kind!=view.kind)continue;
                cells.push_back({KindButton,kind,{{kind}},fill(kind==view.kind),std::exchange(divider,false),kind=="VIS"?"Visual approach":kind+" approach"});
            }
        }
        if(!view.runway.empty() && !view.kind.empty()) {
            Cell detail;detail.divider=true;
            auto procedure=Describe(airport,view.runway,view.kind);
            if(view.kind=="VIS") {
                std::string title;
                for(const auto& note:CurrentNotes())if(note.kinds.contains("VIS")){title=note.title.empty()?note.text:note.title;break;}
                detail.parts.push_back(title.empty()?Part{"No published fix",muted}:Part{title});
            }else {
                detail.parts.push_back({procedure.fix,white,Canvas::Strong});
                if(procedure.alt)detail.parts.push_back({Feet(procedure.alt)});
                if(!procedure.frequency.empty())detail.parts.push_back({procedure.frequency});
                if(view.ids && !procedure.reference.empty())detail.parts.push_back({procedure.reference,muted});
            }
            cells.push_back(detail);
            if(!procedure.fixes.empty()) {
                Cell more{MoreButton,"more",{{"IAF",muted}},bg,true,view.more?"Hide the other fixes":"Show every IAF and FAF altitude"};more.chevron=true;
                cells.push_back(more);
                if(view.more)for(const auto& fix:procedure.fixes) {
                    Cell cell{fix.role=="IAF"?FixButton:0,fix.name,{},fill(fix.name==pinned),false,"Highlight the route from "+fix.name};
                    if(fix.role!="IAF")cell.parts.push_back({fix.role,muted});
                    cell.parts.push_back({fix.name,white,Canvas::Strong});
                    if(fix.alt)cell.parts.push_back({Feet(fix.alt)});
                    cells.push_back(cell);
                }
            }
        }
        const auto count=CurrentNotes().size();
        cells.push_back({NotesButton,"notes",{{"Notes",muted},{std::to_string(count),count?white:muted}},fill(barNotes),true,"Local procedures and notes"});
    }
    int total=0;
    for(auto& cell:cells) {
        if(!cell.width){cell.width=cellPad*2+(cell.chevron?chevronWidth:0)+(cell.parts.empty()?0:static_cast<int>(cell.parts.size()-1)*partGap/(cell.type==FixButton||cell.type==0&&cell.id!=""?2:1));for(const auto& part:cell.parts)cell.width+=c.Width(part.text,part.style);}
        total+=cell.width;
    }
    // Slides left near the edge; on a narrow display it continues on a second line.
    int x=std::clamp<int>(view.x,radar.left,std::max<int>(radar.left,radar.right-total));
    const int left=x;int lines=1;
    for(int at=x;const auto& cell:cells){if(at>left && at+cell.width>radar.right){at=left;++lines;}at+=cell.width;}
    int y=std::clamp<int>(view.y,radar.top,std::max<int>(radar.top,radar.bottom-header*lines));
    RECT ident{x,y,x+cells[0].width+cells[1].width,y+header},notesAnchor=ident,roseAnchor=ident;
    const RECT whole{x,y,std::min<int>(x+total,radar.right),y+header*lines};
    for(const auto& cell:cells) {
        if(x>left && x+cell.width>radar.right){x=left;y+=header;}
        RECT area{x,y,x+cell.width,y+header};
        Fill(c.dc,area,cell.fill);
        if(cell.divider)Stroke(c.dc,x,y,x,y+header,cell.fill==line?head:line);
        int at=x+cellPad;const int gap=cell.type==FixButton||(cell.type==0&&!cell.id.empty())?partGap/2:partGap;
        for(const auto& part:cell.parts){int w=c.Width(part.text,part.style);c.Text(part.text,{at,y,at+w+2,y+header},part.color,part.style);at+=w+gap;}
        if(cell.type==MenuButton)Chevron(c.dc,x+cell.width/2-1,y+header/2,0);
        if(cell.chevron)Chevron(c.dc,x+cell.width-cellPad-3,y+header/2-1,view.more?-1:1);
        if(cell.type==NotesButton)notesAnchor=area;
        if(cell.type==RoseButton){roseAnchor=area;DrawRoseIcon(c.dc,area);}
        if(cell.type)Add(cell.type,cell.id,area,cell.tip,cell.type==Ident);
        x+=cell.width;
    }
    RECT menuArea{},map{},rose{};
    if(menu)menuArea=DrawMenu(c,ident);
    if(view.ground && view.open)map=DrawGround(c,whole,menuArea,radar);
    if(view.rose && view.open)rose=AttachRose(c,whole,roseAnchor.left,radar,{menuArea,map});
    if(menu || !barNotes || !view.open)return;
    int height=row+std::clamp(NotesNeed(c,panelWidth),42,240);
    auto notes=Attach(whole,notesAnchor.left,panelWidth,height,radar,{map,rose});
    // Over the rest when there is no free space at all.
    if(IsRectEmpty(&notes)){notes=Beside(notesAnchor,panelWidth,height,radar);Add(Shield,"notes-area",notes);}
    DrawNotes(c,notes);
}
void Panel::DrawPanel(Canvas& c,RECT radar) {
    const auto& airport=plugin.Airport(view.airport);
    const int height=panelHeight+(view.notes?notesHeight:0);
    int x=std::clamp<int>(view.x,radar.left,std::max<int>(radar.left,radar.right-panelWidth));
    int y=std::clamp<int>(view.y,radar.top,std::max<int>(radar.top,radar.bottom-height));
    const int right=x+panelWidth;
    auto dc=c.dc;
    Fill(dc,{x,y,right,y+height},bg);Fill(dc,{x,y,right,y+header},head);
    RECT ident{x,y,right-56,y+header};
    if(menu)Fill(dc,ident,line);
    int at=x+10+c.Width(view.airport,Canvas::Strong);
    c.Text(view.airport,{x+10,y,at+2,y+header},white,Canvas::Strong);
    auto name=airport.value("name","");int nameWidth=c.Width(name);
    c.Text(name,{at+8,y,at+10+nameWidth,y+header},muted);Chevron(dc,at+20+nameWidth,y+header/2,0);
    Add(Ident,"ident",ident,"Choose airport, or drag to move",true);
    RECT shrink{right-28,y,right,y+header};Stroke(dc,right-18,y+header/2,right-9,y+header/2,muted);Add(Shrink,"shrink",shrink,"Shrink to the bar");
    RECT icon{right-56,y,right-28,y+header};if(view.rose)Fill(dc,icon,line);DrawRoseIcon(dc,icon);Add(RoseButton,"rose",icon,view.rose?"Hide the wind rose":"Show the wind rose");
    // The menu covers the content, so nothing under it stays clickable.
    const RECT whole{x,y,right,y+height};
    if(menu){auto area=DrawMenu(c,{x,y,right,y+header});RECT map{};if(view.ground)map=DrawGround(c,whole,area,radar);if(view.rose)AttachRose(c,whole,x,radar,{area,map});return;}

    const auto kinds=AirportKinds(airport);const auto tab=Tab();
    int top=y+header;
    for(size_t i=0;i<kinds.size();++i) {
        RECT area{x+static_cast<int>(i)*panelWidth/static_cast<int>(kinds.size()),top,x+static_cast<int>(i+1)*panelWidth/static_cast<int>(kinds.size()),top+header};
        if(kinds[i]==tab)Fill(dc,area,line);
        c.Text(kinds[i],area,white,Canvas::Normal,DT_CENTER);Add(KindButton,kinds[i],area,kinds[i]=="VIS"?"Visual approach":kinds[i]+" approaches");
    }
    top+=header;Stroke(dc,x,top,right,top,line);++top;
    const bool frequency=tab=="ILS"||tab=="LOC",reference=frequency&&view.ids;
    const int idAt=right-(reference?74:0),frequencyRight=reference?idAt-8:right-10,altRight=frequency?frequencyRight-56:right-10;
    for(const auto& entry:airport.at("runways")) {
        auto id=entry.at("id").get<std::string>();
        RECT area{x,top,right,top+row};
        auto activity=plugin.Activity(view.airport,id);
        if(id==view.runway)Fill(dc,area,line);
        c.Text(id,{x+10,top,x+50,top+row},activity.empty()?white:green,Canvas::Strong);
        std::string tip="Runway "+id+(activity.empty()?"":" active: "+activity);
        if(tab=="VIS") {
            std::string title;
            for(const auto& note:notes::Match(plugin.notes,view.airport,id,"VIS"))if(note.kinds.contains("VIS")){title=note.title.empty()?note.text:note.title;break;}
            c.Text(title.empty()?"No published fix":title,{x+52,top,right-10,top+row},title.empty()?dimmed:white);
        }else if(Approach(airport,id,tab)) {
            auto procedure=Describe(airport,id,tab);
            c.Text(procedure.fix,{x+52,top,altRight-34,top+row});
            c.Text(Feet(procedure.alt),{altRight-40,top,altRight,top+row},white,Canvas::Normal,DT_RIGHT);
            if(frequency)c.Text(procedure.frequency,{frequencyRight-50,top,frequencyRight,top+row},white,Canvas::Normal,DT_RIGHT);
            if(reference)c.Text(procedure.reference,{idAt,top,right-4,top+row},muted);
            tip+=", "+procedure.fix;
        }else c.Text("No "+tab,{x+52,top,right-10,top+row},dimmed);
        Add(RunwayButton,id,area,tip);top+=row;
    }
    Stroke(dc,x,top,right,top,line);++top;
    const int bottom=y+panelHeight;
    if(!view.runway.empty() && !view.kind.empty())for(const auto& fix:Describe(airport,view.runway,view.kind).fixes) {
        if(top+row>bottom)break;
        RECT area{x,top,right,top+row};
        if(fix.name==pinned)Fill(dc,area,line);
        c.Text(fix.role,{x+10,top,x+50,top+row},muted);c.Text(fix.name,{x+52,top,altRight-42,top+row},white,Canvas::Strong);
        c.Text(Feet(fix.alt),{altRight-40,top,altRight,top+row},white,Canvas::Normal,DT_RIGHT);
        if(fix.role=="IAF")Add(FixButton,fix.name,area,"Highlight the route from "+fix.name);
        top+=row;
    }
    if(view.notes)DrawNotes(c,{x,bottom,right,bottom+notesHeight});
    RECT map{};if(view.ground)map=DrawGround(c,whole,{},radar);
    if(view.rose)AttachRose(c,whole,x,radar,{map});
}
RECT Panel::DrawMenu(Canvas& c,RECT anchor) {
    struct Choice { std::string id,label; bool on; };
    std::vector<Choice> options{{"panel","Expanded panel",view.panel},{"draw","Draw on the scope",view.draw},{"ground","Ground layout",view.ground},{"ids","ILS identifier and course",view.ids}};
    if(view.panel)options.push_back({"notes","Procedures and notes",view.notes});
    else {options.push_back({"only","Show only what is chosen",view.only});options.push_back({"direct","Go straight to the ILS",view.direct});}
    std::vector<std::pair<std::string,std::string>> actions{{"chart","Open aerodrome chart"},{"edit","Edit my notes in Notepad"},{"hide","Hide (.ekref to show)"}};
    if(!view.runway.empty() && Approach(plugin.Airport(view.airport),view.runway,view.kind))actions[0].second="Open "+view.kind+" "+view.runway+" chart";
    const auto& airports=plugin.data.at("airports");
    const int width=view.panel?panelWidth:248;
    const int height=30+row*static_cast<int>(airports.size()+options.size()+actions.size())+18+(plugin.saveError.empty()?0:row);
    auto box=Beside(anchor,width,height,GetRadarArea());
    auto dc=c.dc;
    Fill(dc,box,bg);
    int top=box.top+4;
    RECT field{box.left+4,top,box.right-4,top+row};
    Fill(dc,field,head);Frame(dc,field,dimmed);c.Text("Type an airport",{field.left+7,field.top,field.right-4,field.bottom},dimmed);
    Add(AirportField,"field",field,"Type a code or name, for example BI or EKCH 22L ILS");
    top+=row+4;
    auto entry=[&](int type,const std::string& id,const std::string& tip){RECT area{box.left,top,box.right,top+row};Add(type,id,area,tip);top+=row;return area;};
    for(const auto& airport:airports) {
        auto id=airport.at("id").get<std::string>();
        if(id==view.airport)Fill(dc,{box.left,top,box.right,top+row},line);
        std::string active;
        for(const auto& runway:airport.at("runways"))if(auto number=runway.at("id").get<std::string>();!plugin.Activity(id,number).empty())active+=(active.empty()?"":" ")+number;
        auto area=entry(AirportRow,id,airport.value("name",""));
        c.Text(id,{area.left+10,area.top,area.left+56,area.bottom},white,Canvas::Strong);
        c.Text(airport.value("name",""),{area.left+58,area.top,area.right-90,area.bottom},muted);
        c.Text(active,{area.right-90,area.top,area.right-10,area.bottom},green,Canvas::Normal,DT_RIGHT);
    }
    auto rule=[&]{top+=4;Stroke(dc,box.left,top,box.right,top,line);top+=5;};
    rule();
    for(const auto& option:options) {
        auto area=entry(Option,option.id,option.label);
        RECT mark{area.left+10,area.top+6,area.left+20,area.top+16};
        if(option.on)Fill(dc,mark,green);else Frame(dc,mark,muted);
        c.Text(option.label,{area.left+28,area.top,area.right-6,area.bottom});
    }
    rule();
    for(const auto& [id,label]:actions){auto area=entry(Action,id,label);c.Text(label,{area.left+10,area.top,area.right-6,area.bottom});}
    if(!plugin.saveError.empty())c.Text(plugin.saveError,{box.left+10,top,box.right-6,top+row},orange,Canvas::Small);
    return box;
}
namespace {
int NoteHeight(Canvas& c,const notes::Note& note,int width,int left=0,int top=0,bool draw=false) {
    int height=0;
    if(!note.title.empty())height+=c.Wrap(note.title,{left,top,left+width,top+200},white,Canvas::Strong,!draw);
    if(!note.text.empty())height+=c.Wrap(note.text,{left,top+height,left+width,top+height+400},note.title.empty()?white:muted,Canvas::Small,!draw);
    return height;
}
constexpr int noteGap=7,noteInset=10;
}
int Panel::NotesNeed(Canvas& c,int width) {
    int need=noteGap;
    for(const auto& note:CurrentNotes())need+=NoteHeight(c,note,width-noteInset*2)+noteGap;
    return need;
}
// Local procedures and the controller's own notes for the current choice.
void Panel::DrawNotes(Canvas& c,RECT area) {
    auto dc=c.dc;notesArea=area;
    const auto current=CurrentNotes();
    Fill(dc,area,bg);
    RECT title{area.left,area.top,area.right,area.top+row};Fill(dc,title,head);
    int at=area.left+10+c.Width("Notes",Canvas::Strong);
    c.Text("Notes",{area.left+10,title.top,at+2,title.bottom},white,Canvas::Strong);
    const auto scope=view.airport+(view.runway.empty()?"":" "+view.runway+(view.kind.empty()?"":" "+view.kind));
    c.Text(plugin.saveError.empty()?scope:plugin.saveError,{at+8,title.top,area.right-84,title.bottom},plugin.saveError.empty()?muted:orange);
    RECT add{area.right-28,title.top,area.right,title.bottom};
    int mx=(add.left+add.right)/2,my=(add.top+add.bottom)/2;
    Stroke(dc,mx-4,my,mx+5,my,white);Stroke(dc,mx,my-4,mx,my+5,white);
    Add(NoteAdd,"add",add,"Add your own note for "+view.airport+(view.runway.empty()?"":" "+view.runway));
    if(firstNote>=current.size()){firstNote=0;earlierNotes.clear();}
    int top=title.bottom+noteGap-1;
    const int left=area.left+noteInset,width=area.right-area.left-noteInset*2;
    nextNote=firstNote;
    if(current.empty())c.Wrap("Nothing entered for "+scope+". Click + to add a note.",{left,top,left+width,area.bottom},dimmed,Canvas::Small);
    int saved=SaveDC(dc);IntersectClipRect(dc,area.left,title.bottom,area.right,area.bottom);
    for(;nextNote<current.size();++nextNote) {
        const auto& note=current[nextNote];
        const int height=NoteHeight(c,note,width);
        if(nextNote>firstNote && top+height>area.bottom-2)break;
        NoteHeight(c,note,width,left,top,true);
        const int end=std::min<int>(top+height,area.bottom);
        if(note.own) {
            Fill(dc,{area.left+3,top+2,area.left+5,end},blue);
            Add(NoteRow,std::to_string(nextNote),{area.left,top-2,area.right,end},"Your note: click to change it, clear the text to remove it");
        }
        top+=height+noteGap;
    }
    RestoreDC(dc,saved);
    if(firstNote) {RECT back{area.right-76,title.top,area.right-52,title.bottom};Chevron(dc,(back.left+back.right)/2,my,-1);Add(NotePrevious,"note-back",back,"Previous notes");}
    if(nextNote<current.size()) {RECT next{area.right-52,title.top,area.right-28,title.bottom};Chevron(dc,(next.left+next.right)/2,my,1);Add(NoteNext,"note-next",next,"More notes");}
}
void Panel::Act(const std::string& id) {
    const auto& airport=plugin.Airport(view.airport);
    if(id=="edit")plugin.EditNotes();
    else if(id=="hide")visible=false;
    else {
        const auto* chart=id=="chart"&&!view.runway.empty()?Approach(airport,view.runway,view.kind):nullptr;
        plugin.Open(chart?chart->value("url",""):airport.at("source").value("url",""));
    }
}
void Panel::OnClickScreenObject(int type,const char* object,POINT click,RECT area,int mouse) {
    const std::string id=object?object:"";
    auto fit=[&]{ground.zoom=1;ground.centerX=ground.centerY=0.5;};
    if(mouse==EuroScopePlugIn::BUTTON_RIGHT && type==GroundMap){fit();RequestRefresh();return;}
    if(mouse!=EuroScopePlugIn::BUTTON_LEFT)return;
    // Letting go after a drag is not a click.
    if(type==Ident && std::exchange(dragged,0ull)+400>GetTickCount64())return;
    const bool wasOpen=type==Option?menu:std::exchange(menu,false);
    switch(type) {
    case Ident:if(view.panel)menu=!wasOpen;else{view.open=!view.open;barNotes=false;}break;
    case MenuButton:menu=!wasOpen;barNotes=false;break;
    case RunwayButton:ChooseRunway(id);break;
    case KindButton:ChooseKind(id);break;
    case RoseButton:view.rose=!view.rose;plugin.RefreshWind();Persist();break;
    case MoreButton:view.more=!view.more;pinned.clear();break;
    case FixButton:pinned=pinned==id?"":id;break;
    case AirportField:menu=true;OpenEdit(Edit::Airport,area,"");break;
    case AirportRow:ChooseAirport(id);Persist();break;
    case Option:
        for(auto [name,value]:std::initializer_list<std::pair<const char*,bool*>>{{"panel",&view.panel},{"draw",&view.draw},{"ground",&view.ground},{"only",&view.only},{"ids",&view.ids},{"direct",&view.direct},{"notes",&view.notes}})if(id==name)*value=!*value;
        if(id=="ground" && view.ground)view.open=true;
        if(id=="panel"){view.open=true;menu=barNotes=false;}
        Persist();break;
    case Action:Act(id);break;
    case NotesButton:barNotes=!barNotes;firstNote=0;earlierNotes.clear();break;
    case NoteAdd:plugin.saveError.clear();OpenEdit(Edit::AddNote,{notesArea.left,notesArea.top,notesArea.right,notesArea.top+row},"");break;
    case NoteRow: {
        const auto current=CurrentNotes();const auto index=static_cast<size_t>(std::atoi(id.c_str()));
        if(index>=current.size() || !current[index].own)break;
        edited=current[index];plugin.saveError.clear();
        OpenEdit(Edit::ChangeNote,{notesArea.left,area.top,notesArea.right,area.top+row},edited.title.empty()?edited.text:edited.title+" | "+edited.text);break;
    }
    case NoteNext:earlierNotes.push_back(firstNote);firstNote=nextNote;break;
    case NotePrevious:if(!earlierNotes.empty()){firstNote=earlierNotes.back();earlierNotes.pop_back();}break;
    case Shrink:view.panel=false;view.open=true;Persist();break;
    case GroundMap:
        ground.centerX+=(click.x-(area.left+area.right)/2.0)/ground.mapWidth;
        ground.centerY+=(click.y-(area.top+area.bottom)/2.0)/ground.mapHeight;
        ground.zoom=ground.zoom>=8?8:ground.zoom*2;break;
    default:break;
    }
    RequestRefresh();
}
void Panel::OnMoveScreenObject(int type,const char*,POINT,RECT area,bool released) {
    if(type==Ident) {
        if(area.left!=view.x || area.top!=view.y)dragged=GetTickCount64();
        view.x=area.left;view.y=area.top;
    }else if(type==GroundSize){
        if(!view.panel)ground.width=std::max<int>(260,area.right-groundArea.left);
        ground.height=std::max<int>(180,groundAbove?groundArea.bottom-area.top:area.bottom-groundArea.top);
    }
    else return;
    if(released)Persist();
    RequestRefresh();
}
}
