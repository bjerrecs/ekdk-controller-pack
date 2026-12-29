#include "Plugin.h"
#include "Panel.h"
#include "common/Approaches.h"
#include "common/Http.h"
#include <fstream>
#include <shellapi.h>
#include <shlobj.h>
#include <stdexcept>

namespace ekdk {
std::wstring Wide(const std::string& s) {
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0);
    std::wstring out(n,0); if(n) MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),out.data(),n); return out;
}
static std::string Convert(const std::string& value,UINT from,UINT to) {
    int count=MultiByteToWideChar(from,0,value.data(),static_cast<int>(value.size()),nullptr,0);
    std::wstring wide(count,0);if(count)MultiByteToWideChar(from,0,value.data(),static_cast<int>(value.size()),wide.data(),count);
    int size=WideCharToMultiByte(to,0,wide.data(),count,nullptr,0,nullptr,nullptr);
    std::string out(size,0);if(size)WideCharToMultiByte(to,0,wide.data(),count,out.data(),size,nullptr,nullptr);return out;
}
// EuroScope exchanges edit box text in the Windows code page; files are UTF-8.
std::string FromAnsi(const std::string& value){return Convert(value,CP_ACP,CP_UTF8);}
std::string ToAnsi(const std::string& value){return Convert(value,CP_UTF8,CP_ACP);}
static std::string Resource(HMODULE module,int id) {
    auto resource=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
    if(!resource) throw std::runtime_error("Airport reference resource missing");
    return {static_cast<const char*>(LockResource(LoadResource(module,resource))),SizeofResource(module,resource)};
}
static std::string ReadText(const std::filesystem::path& path) {
    std::error_code error;auto size=std::filesystem::file_size(path,error);
    if(error || size>notes::limit)throw std::runtime_error("File unreadable");
    std::ifstream input(path,std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    if(!input && !input.eof())throw std::runtime_error("File unreadable");
    // Accept a file saved in the older Windows encoding.
    if(!text.empty() && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0))text=FromAnsi(text);
    return text;
}
Plugin::Plugin(std::filesystem::path settings):CPlugIn(EuroScopePlugIn::COMPATIBILITY_CODE,PluginName,EKDK_VERSION,PluginAuthor,"VATSIM reference only") {
    HMODULE module=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&Wide),&module);
    data=Json::parse(Resource(module,101));
    packagedProcedures=Resource(module,102);
    if(data.value("schema",0)!=1 || data.at("airports").empty()) throw std::runtime_error("Unsupported airport reference data");
    wchar_t file[32768]{};
    auto length=GetModuleFileNameW(module,file,32768);
    if(length && length<32768){
        auto folder=std::filesystem::path(file).parent_path();
        if(folder.parent_path().filename()==L"versions"){
            auto shipped=folder.parent_path().parent_path()/"data";
            approaches::Load(data,shipped);
            proceduresPath=shipped/"procedures.local.txt";
        }
    }
    statePath=std::move(settings);
    if(statePath.empty()){PWSTR local=nullptr;
    if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) {statePath=std::filesystem::path(local)/L"EKDKReference"/L"state.json"; CoTaskMemFree(local);}}
    state=Json::object();
    try { if(!statePath.empty()) {std::ifstream in(statePath); if(in) {auto saved=Json::parse(in); if(saved.is_object()) state=std::move(saved);} }} catch(...) { saveError="Saved preferences unreadable; defaults restored"; }
    for(const auto* obsolete:{"pins","selected","expanded"})state.erase(obsolete);
    if(!statePath.empty())notesPath=statePath.parent_path()/L"notes.txt";
    ReloadNotes();
}
const Json& Plugin::Airport(const std::string& id) const { for(const auto& a:data.at("airports")) if(a.at("id")==id)return a; return data.at("airports").front(); }
void Plugin::Save() {
    try {
        if(statePath.empty()) throw std::runtime_error("Preferences folder unavailable");
        std::filesystem::create_directories(statePath.parent_path());
        auto temporary=statePath; temporary+=L".tmp";
        {std::ofstream out(temporary); out<<state.dump(2); if(!out)throw std::runtime_error("Preferences could not be written");}
        if(!MoveFileExW(temporary.c_str(),statePath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("Preferences could not be saved");
        saveError.clear();
    }catch(const std::exception& e){saveError=e.what();}
}
static std::filesystem::file_time_type Changed(const std::filesystem::path& path) {
    std::error_code error;auto time=path.empty()?std::filesystem::file_time_type{}:std::filesystem::last_write_time(path,error);
    return error?std::filesystem::file_time_type{}:time;
}
std::string Plugin::ReadNotes() const {
    if(notesPath.empty())throw std::runtime_error("Notes folder unavailable");
    std::error_code error;
    return std::filesystem::exists(notesPath,error)?ReadText(notesPath):"";
}
void Plugin::ReloadNotes() {
    notesTime=Changed(notesPath);proceduresTime=Changed(proceduresPath);
    auto procedures=packagedProcedures;
    try{if(proceduresTime!=std::filesystem::file_time_type{})procedures=ReadText(proceduresPath);}catch(const std::exception&){}
    notes=notes::Parse(procedures,false);
    try{auto own=notes::Parse(ReadNotes(),true);notes.insert(notes.end(),own.begin(),own.end());}
    catch(const std::exception&){saveError="Your notes could not be read";}
}
bool Plugin::WriteNotes(const std::string& content) {
    bool written=false;
    try {
        std::filesystem::create_directories(notesPath.parent_path());
        auto temporary=notesPath;temporary+=L".tmp";
        {std::ofstream out(temporary,std::ios::binary);out<<content;if(!out)throw std::runtime_error("write");}
        written=MoveFileExW(temporary.c_str(),notesPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    }catch(const std::exception&){}
    saveError=written?"":"Your note could not be saved";
    ReloadNotes();
    return written;
}
static constexpr char NotesHelp[]="# Your own notes for the EKDK Controller Pack. Changes show up within a few seconds.\r\n"
    "#\r\n# Start with the airport, then any runways and approach types it applies to:\r\n"
    "#   [EKCH]            whole airport\r\n#   [EKCH 22L 22R]    these runways\r\n#   [EKCH 22L ILS]    this approach\r\n"
    "# Then one note per line. A title before | is shown in bold.\r\n#   Title | The text below it\r\n";
bool Plugin::AddNote(const std::string& airport,const std::string& runway,const std::string& typed) {
    try{auto content=ReadNotes();if(content.empty())content=NotesHelp;return WriteNotes(notes::Add(content,airport,runway,typed));}
    catch(const std::exception&){saveError="Your notes could not be read";return false;}
}
bool Plugin::ChangeNote(const notes::Note& note,const std::string& typed) {
    try {
        auto content=ReadNotes();auto lines=notes::Lines(content);
        auto original=note.line<lines.size()?notes::Parse("["+note.airport+"]\n"+lines[note.line],true):std::vector<notes::Note>{};
        if(original.size()!=1 || original[0].title!=note.title || original[0].text!=note.text || !notes::Replace(content,note.line,notes::Trim(lines[note.line]),typed)) {
            ReloadNotes();saveError="That note changed in the file; try again";return false;
        }
        return WriteNotes(content);
    }catch(const std::exception&){saveError="Your notes could not be read";return false;}
}
void Plugin::EditNotes() {
    std::error_code error;
    if(notesPath.empty() || (!std::filesystem::exists(notesPath,error) && !WriteNotes(NotesHelp)))return;
    ShellExecuteW(nullptr,L"open",L"notepad.exe",(L"\""+notesPath.wstring()+L"\"").c_str(),nullptr,SW_SHOWNORMAL);
}
// Sector files may pad names, or follow the airport code with its full name.
static std::string FirstWord(const char* value) {
    std::string text=value?value:"";
    auto start=text.find_first_not_of(" \t\r\n");
    if(start==std::string::npos)return {};
    text=text.substr(start,text.find_first_of(" \t\r\n",start)-start);
    std::transform(text.begin(),text.end(),text.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
    return text;
}
Plugin::RunwayActivity Plugin::ReadActivity() {
    RunwayActivity active;
    constexpr int kind=EuroScopePlugIn::SECTOR_ELEMENT_RUNWAY;
    // EuroScope only returns sector elements from a sector file selected first.
    SelectActiveSectorfile();
    for(auto element=SectorFileElementSelectFirst(kind);element.IsValid();element=SectorFileElementSelectNext(element,kind)){
        for(int end=0;end<2;++end){
            bool arrivals=element.IsElementActive(false,end), departures=element.IsElementActive(true,end);
            if(!arrivals&&!departures)continue;
            auto name=FirstWord(element.GetRunwayName(end));
            if(name.size()==1 || (name.size()==2 && !std::isdigit(static_cast<unsigned char>(name.back()))))name="0"+name;
            active[{FirstWord(element.GetAirportName()),name}]=arrivals?(departures?"ARR/DEP":"ARR"):"DEP";
        }
    }
    return active;
}
std::string Plugin::Activity(const std::string& airport,const std::string& runway) {
    if(activityDirty){activity=ReadActivity();activityDirty=false;}
    auto found=activity.find({airport,runway});
    return found==activity.end()?"":found->second;
}
// Runway activity also changes without the dialog callback, such as when a sector file loads later.
Plugin::~Plugin() {if(download.joinable())download.join();}
void Plugin::StoreMetar(const std::string& line) {
    auto text=Upper(notes::Trim(line));
    for(const auto* prefix:{"METAR ","SPECI "})if(text.starts_with(prefix))text=notes::Trim(text.substr(6));
    if(text.size()<5 || text[4]!=' ')return;
    const auto id=text.substr(0,4);
    if(Airport(id).at("id")!=id)return;
    auto wind=ParseWind(text);
    if(wind.time.empty())return;
    // Both sources can lag, so an older report never replaces a newer one.
    auto& known=winds[id];
    if(!known.time.empty()) {
        const int before=std::stoi(known.time.substr(0,6)),now=std::stoi(wind.time.substr(0,6));
        if(now<before && before-now<150000)return;
    }
    known=wind;
}
void Plugin::OnNewMetarReceived(const char* station,const char* metar) {
    if(!metar)return;
    std::string text=metar;const std::string id=station?station:"";
    if(id.size()==4 && Upper(text).find(Upper(id))==std::string::npos)text=id+" "+text;
    StoreMetar(text);
    for(auto* p:panels)p->RequestRefresh();
}
Wind Plugin::WindAt(const std::string& airport) const {auto found=winds.find(airport);return found==winds.end()?Wind{}:found->second;}
// Collects a finished download and starts the next one, at most once a minute
// for the whole FIR. The request never blocks the scope.
void Plugin::RefreshWind() {
    if(downloaded) {
        download.join();downloaded=false;
        std::istringstream lines(downloadedText);
        for(std::string line;std::getline(lines,line);)StoreMetar(line);
        for(auto* p:panels)p->RequestRefresh();
    }
    if(download.joinable() || GetTickCount64()<nextDownload || std::none_of(panels.begin(),panels.end(),[](const Panel* p){return p->WantsWind();}))return;
    nextDownload=GetTickCount64()+60000;
    std::wstring url=L"https://metar.vatsim.net/";
    for(const auto& airport:data.at("airports"))url+=(url.back()==L'/'?L"":L",")+Wide(airport.at("id").get<std::string>());
    downloadedText.clear();
    try {
        download=std::thread([this,url,get=fetch]{
            try{downloadedText=get?get(url):HttpGet(url,64*1024,L"METAR client/1.0");}catch(...){}
            downloaded=true;
        });
    }catch(const std::exception&){}
}
void Plugin::OnTimer(int counter) {
    RefreshWind();
    if(counter%5)return;
    auto latest=ReadActivity();
    bool edited=Changed(notesPath)!=notesTime || Changed(proceduresPath)!=proceduresTime;
    if(edited)ReloadNotes();
    if(!edited && !activityDirty && latest==activity)return;
    activity=std::move(latest);activityDirty=false;
    for(auto* p:panels)p->RequestRefresh();
}
void Plugin::Open(const std::string& url) {
    if(!SafeChartUrl(url))return;
    auto result=reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",Wide(url).c_str(),nullptr,nullptr,SW_SHOWNORMAL));
    if(result<=32) DisplayUserMessage(PluginName,"Reference","Could not open the external viewer.",true,true,false,false,false);
}
EuroScopePlugIn::CRadarScreen* Plugin::OnRadarScreenCreated(const char*,bool,bool,bool,bool) {return new Panel(*this);}
void Plugin::OnAirportRunwayActivityChanged() {activityDirty=true;for(auto* p:panels)p->RequestRefresh();}
bool Plugin::OnCompileCommand(const char* line) {if(!line)return false; bool handled=false;for(auto* p:panels)handled=p->Command(line)||handled;return handled;}
}
static ekdk::Plugin* instance=nullptr;
__declspec(dllexport) void EuroScopePlugInInit(EuroScopePlugIn::CPlugIn** out) {
    if(!out)return;
    *out=nullptr;
    try {instance=new ekdk::Plugin();*out=instance;}catch(const std::exception& e){MessageBoxA(nullptr,e.what(),ekdk::PluginName,MB_OK|MB_ICONERROR);}
}
__declspec(dllexport) void EuroScopePlugInExit() {delete instance;instance=nullptr;}
