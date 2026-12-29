#pragma once
#include "Plugin.h"
namespace ekdk {
class Canvas;
// One reference on one radar screen: a bar that expands to the right, or a
// fixed-size panel with the same content, plus the approach drawn on the scope.
class Panel final : public EuroScopePlugIn::CRadarScreen {
public:
    explicit Panel(Plugin&);
    ~Panel();
    void OnAsrContentToBeClosed() override { delete this; }
    void OnAsrContentLoaded(bool) override;
    void OnAsrContentToBeSaved() override;
    void OnRefresh(HDC,int) override;
    void OnClickScreenObject(int,const char*,POINT,RECT,int) override;
    void OnMoveScreenObject(int,const char*,POINT,RECT,bool) override;
    void OnFunctionCall(int,const char*,POINT,RECT) override;
    bool Command(const std::string&);
    bool WantsWind() const {return visible && view.rose && (view.open || view.panel);}
    static constexpr int panelWidth=320,panelHeight=278,notesHeight=136;
private:
    // What the open edit box is for; other screens ignore its result.
    enum class Edit {None,Airport,AddNote,ChangeNote};
    struct View {
        std::string airport="EKCH",runway,kind;
        int x=30,y=60;
        bool panel=false,open=false,more=false;
        // Choices under the airport list.
        bool draw=true,ground=false,rose=false,only=false,ids=false,direct=false,notes=true;
    };
    struct GroundView { int width=320,height=224,zoom=1; double centerX=0.5,centerY=0.5,mapWidth=1,mapHeight=1; };
    Json Save() const;
    void Load(const Json&);
    void Persist();
    void ChooseAirport(const std::string&);
    void ChooseRunway(const std::string&);
    void ChooseKind(const std::string&);
    bool Lookup(const std::string&);
    void OpenEdit(Edit,RECT,const std::string&);
    void ClearChoice();
    void Add(int type,const std::string& id,RECT area,const std::string& tip={},bool moves=false);
    void DrawBar(Canvas&,RECT);
    void DrawPanel(Canvas&,RECT);
    RECT DrawMenu(Canvas&,RECT);
    void DrawNotes(Canvas&,RECT);
    RECT Beside(RECT,int,int,RECT) const;
    int NotesNeed(Canvas&,int);
    // Attached to the bar or panel, clear of an open menu; returns where it is.
    RECT DrawGround(Canvas&,RECT anchor,RECT menuArea,RECT radar);
    void DrawApproach(HDC,RECT);
    // Free space next to the bar or panel, starting at one position below it.
    RECT Attach(RECT anchor,int left,int width,int height,RECT radar,const std::vector<RECT>& taken) const;
    RECT AttachRose(Canvas&,RECT anchor,int left,RECT radar,const std::vector<RECT>& taken);
    void DrawRose(Canvas&,RECT);
    void DrawRoseIcon(HDC,RECT) const;
    std::string RoseRunway() const;
    void Act(const std::string&);
    std::string Tab() const;
    std::vector<notes::Note> CurrentNotes() const;
    Plugin& plugin;
    View view;
    GroundView ground;
    bool visible=true,menu=false,barNotes=false;
    std::string pinned;
    size_t firstNote=0,nextNote=0;
    std::vector<size_t> earlierNotes;
    RECT notesArea{},groundArea{};
    bool groundAbove=false;
    unsigned long long dragged=0;
    Edit editing=Edit::None;
    notes::Note edited;
    View editedView;
};
}
