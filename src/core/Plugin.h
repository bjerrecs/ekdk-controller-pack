#pragma once
#include <windows.h>
#define EuroScopePlugInInit EuroScopeSdkUnusedInit
#define EuroScopePlugInExit EuroScopeSdkUnusedExit
#include <EuroScopePlugIn.h>
#undef EuroScopePlugInInit
#undef EuroScopePlugInExit
#include <atomic>
#include <filesystem>
#include <functional>
#include <thread>
#include <map>
#include <set>
#include "Model.h"
#include "Notes.h"
#include "Wind.h"


namespace ekdk {
inline constexpr char PluginName[]="EKDK Controller Pack";
inline constexpr char PluginAuthor[]="VATSIM Scandinavia - Copenhagen FIR";
class Panel;
class Plugin final : public EuroScopePlugIn::CPlugIn {
public:
    explicit Plugin(std::filesystem::path settings = {});

    ~Plugin();
    // METARs EuroScope receives, plus VATSIM's own service while a wind rose is open.
    void OnNewMetarReceived(const char*,const char*) override;
    Wind WindAt(const std::string& airport) const;
    void RefreshWind();
    std::function<std::string(const std::wstring&)> fetch;

    EuroScopePlugIn::CRadarScreen* OnRadarScreenCreated(const char*,bool,bool,bool,bool) override;
    void OnAirportRunwayActivityChanged() override;
    void OnTimer(int) override;
    std::string Activity(const std::string& airport,const std::string& runway);
    bool OnCompileCommand(const char*) override;
    const Json& Airport(const std::string&) const;
    void Save();
    void Open(const std::string&);
    // Local procedures built into this version (or data/procedures.local.txt), then the controller's own notes.
    std::vector<notes::Note> notes;
    bool AddNote(const std::string& airport,const std::string& runway,const std::string& typed);
    bool ChangeNote(const notes::Note&,const std::string& typed);
    void EditNotes();
    void ReloadNotes();
    std::filesystem::path notesPath;
    Json data, state;
    std::set<Panel*> panels;
    std::string saveError;
private:
    void StoreMetar(const std::string&);
    std::map<std::string,Wind> winds;
    std::thread download;
    std::atomic<bool> downloaded{false};
    std::string downloadedText;
    unsigned long long nextDownload=0;
    std::filesystem::path statePath, proceduresPath;
    std::string packagedProcedures;
    std::filesystem::file_time_type notesTime{}, proceduresTime{};
    std::string ReadNotes() const;
    bool WriteNotes(const std::string&);
    using RunwayActivity=std::map<std::pair<std::string,std::string>,std::string>;
    bool activityDirty=true;
    RunwayActivity activity;
    RunwayActivity ReadActivity();
};
std::wstring Wide(const std::string&);
std::string FromAnsi(const std::string&);
std::string ToAnsi(const std::string&);
}
