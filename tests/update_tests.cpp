#include "../src/loader/Update.h"
#include "../src/common/Approaches.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cstring>
#include <nlohmann/json.hpp>

static void Require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
int main(int argc,char** argv) {
    using namespace ekdk::update;
    try {
        Require(ParseVersion("1.10.0") > ParseVersion("1.2.9"), "numeric ordering");
        for (const auto* invalid : {"", "1.2", "1.2.3.4", "01.2.3", "../1.2.3", "1.2.3-beta", "-1.2.3", "999999999999.0.0"})
            Require(!ParseVersion(invalid), "invalid version accepted");
        Require(Sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA256 vector");
        Require(!IsX86Dll("MZ"), "truncated DLL accepted");
        std::string pe(256, '\0');
        auto word = [&](size_t offset, unsigned short value) { std::memcpy(pe.data() + offset, &value, 2); };
        word(0, IMAGE_DOS_SIGNATURE); pe[0x3c] = 64;
        std::memcpy(pe.data() + 64, "PE\0\0", 4);
        word(68, IMAGE_FILE_MACHINE_I386); word(86, IMAGE_FILE_DLL); word(88, IMAGE_NT_OPTIONAL_HDR32_MAGIC);
        Require(IsX86Dll(pe), "x86 DLL rejected");
        word(68, IMAGE_FILE_MACHINE_AMD64); Require(!IsX86Dll(pe), "x64 DLL accepted"); word(68, IMAGE_FILE_MACHINE_I386);
        auto root = std::filesystem::temp_directory_path() / ("ekdk-update-test-" + std::to_string(GetCurrentProcessId()));
        struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code ec; std::filesystem::remove_all(p, ec); } } cleanup{root};
        for (const auto* version : {"1.0.0", "1.9.0", "1.10.0", ".staging-1", "2.0.0"}) {
            auto directory = root / "versions" / version; std::filesystem::create_directories(directory);
            std::ofstream out(directory / "EKDKReferenceCore.dll", std::ios::binary);
            auto bytes = std::string(version) == "2.0.0" ? std::string("corrupt") : pe;
            out.write(bytes.data(), bytes.size());
        }
        Require(SelectPayload(root).parent_path().filename() == "1.10.0", "selection/failure preservation");
        std::string asked;bool accept=true;
        auto update = [&](const std::string& version, bool validHash, bool offline=false) {
            asked.clear();
            return Check(root, [&](const std::wstring& url, size_t) -> std::string {
                if (offline) throw std::runtime_error("Offline test");
                using J = nlohmann::json;
                if (url.find(L"api.github.com") != url.npos) return J::array({
                    {{"draft",false},{"prerelease",false},{"tag_name","website-v99.0.0"}},
                    {{"draft",false},{"prerelease",true},{"tag_name","v99.0.0"}},
                    {{"draft",false},{"prerelease",false},{"tag_name","v"+version}}
                }).dump();
                if (url.ends_with(L"manifest.json")) return J({{"version",version},{"architecture","x86"},
                    {"sha256",validHash?Sha256(pe):std::string(64,'0')}}).dump();
                return pe;
            },[&](const std::string& installed,const std::string& latest){asked=installed+">"+latest;return accept;});
        };
        // The version this test is built as is the lowest one the loader will offer.
        accept=false;Require(update("9.11.0",true)==Result::Declined && asked=="1.10.0>9.11.0","declining not reported");
        Require(!std::filesystem::exists(root/"versions"/"9.11.0"),"declined update installed");
        accept=true;Require(update("9.11.0",true)==Result::Updated,"accepted update not installed");
        Require(SelectPayload(root).parent_path().filename()=="9.11.0","verified update promoted despite unrelated latest release");
        Require(update("9.12.0",false)==Result::Failed,"bad hash not reported");
        Require(!std::filesystem::exists(root/"versions"/"9.12.0"),"bad hash promoted");
        Require(update("9.10.0",true)==Result::Current && asked.empty(),"asked about an older version");
        Require(SelectPayload(root).parent_path().filename()=="9.11.0","downgrade permitted");
        Require(update("9.12.0",true,true)==Result::Unavailable && asked.empty(),"asked while offline");
        Require(SelectPayload(root).parent_path().filename()=="9.11.0","offline startup lost installed payload");
        std::filesystem::create_directories(root/"versions"/"9.12.0");std::ofstream(root/"versions"/"9.12.0"/"EKDKReferenceCore.dll")<<"damaged";
        Require(update("9.12.0",true)==Result::Updated && SelectPayload(root).parent_path().filename()=="9.12.0","damaged copy not repaired");
        std::filesystem::remove_all(root/"versions");
        Require(update("9.12.0",true)==Result::Updated && asked==">9.12.0" && !SelectPayload(root).empty(),"first install from the loader alone");
        Require(argc==2,"expected package data path");
        auto real=ekdk::approaches::Read(std::filesystem::path(argv[1])/"reference.json");
        auto shipped=ekdk::approaches::Read(std::filesystem::path(argv[1])/"approaches.json");
        ekdk::approaches::Validate(shipped);
        auto builtIn=real;for(auto& airport:builtIn["airports"])airport["charts"]=nlohmann::json::array();
        builtIn["generatedAt"]="2098-01-01T00:00:00.000Z";ekdk::approaches::Load(builtIn,argv[1]);
        Require(builtIn["airports"][0]["charts"].empty() && builtIn["approachSource"]=="Data 2098-01-01","older data on disk hid the built-in list");
        real.erase("generatedAt");
        if(shipped.at("effective").get<std::string>()<=ekdk::approaches::Now()){
            ekdk::approaches::Load(real,argv[1]);
            Require(real.contains("approachSource"),"shipped approach catalogue failed to load");
        }
        using J=nlohmann::json;
        auto reference=J::parse(R"({"airports":[{"id":"EKCH","runways":[{"id":"22L"}],"charts":[]}]})");
        auto package=J::parse(R"({"schema":1,"effective":"20250101000000","airports":{"EKCH":[{"title":"Test","name":"test.pdf","type":"ILS","runway":"22L","url":"https://aim.naviair.dk/test.pdf","starts":[{"name":"VOCXI","lat":55.79,"lon":12.76}]}]}})");
        auto dataUpdate=[&](bool good){
            Check(root,[&](const std::wstring& url,size_t)->std::string{
                if(url.find(L"api.github.com")!=url.npos)return J::array({
                    {{"draft",false},{"prerelease",false},{"tag_name","airac-20990101000000"}},
                    {{"draft",false},{"prerelease",false},{"tag_name","airac-"+package.at("effective").get<std::string>()}}
                }).dump();
                if(url.ends_with(L".sha256"))return good?Sha256(package.dump()):"bad";
                return package.dump();
            });
        };
        auto folder=root/"data";
        dataUpdate(false);Require(!std::filesystem::exists(folder/"airac"/"20250101000000.json"),"bad approach hash promoted");
        dataUpdate(true);ekdk::approaches::Load(reference,folder);
        Require(reference["airports"][0]["charts"].size()==1,"independent approach release not loaded");
        for(bool same:{true,false}){
            auto embedded=reference;auto& chart=embedded["airports"][0]["charts"][0];
            chart["ils"]={{"frequency","109.50"}};if(!same)chart["url"]="https://aim.naviair.dk/older.pdf";
            ekdk::approaches::Load(embedded,folder);
            const auto& loaded=embedded["airports"][0]["charts"];
            Require(loaded.size()==1 && loaded[0].contains("ils")==same,"localizer kept only for the same published chart");
        }
        auto accepts=[&](const J& alt){
            auto candidate=package;candidate["airports"]["EKCH"][0]["starts"][0]["alt"]=alt;
            try{ekdk::approaches::Validate(candidate);return true;}catch(const std::exception&){return false;}
        };
        Require(accepts(3000) && !accepts("3000") && !accepts(-1) && !accepts(60000),"start altitude validation");
        for(const auto& [good,extra]:std::vector<std::pair<bool,const char*>>{
            {true,R"({"faf":{"name":"CH4LF","lat":55.5,"lon":12.5,"alt":2000},"legs":[[{"name":"A","lat":55,"lon":12},{"name":"B","lat":55,"lon":12}]],"ils":{"frequency":"109.50","identifier":"OXS","course":"216"}})"},
            {false,R"({"faf":{"name":"bad name","lat":55.5,"lon":12.5}})"},
            {false,R"({"legs":[[{"name":"A","lat":55,"lon":12}]]})"},
            {false,R"({"legs":[[{"name":"A","lat":55,"lon":12},{"name":"B","lat":155,"lon":12}]]})"},
            {false,R"({"ils":{"frequency":"209.50"}})"},
            {false,R"({"ils":{"frequency":"109.50","course":"216 deg"}})"}}){
            auto candidate=package;candidate["airports"]["EKCH"][0].update(J::parse(extra));
            bool accepted=true;try{ekdk::approaches::Validate(candidate);}catch(const std::exception&){accepted=false;}
            Require(accepted==good,"route and localizer validation");
        }
        package["effective"]="20250201000000";package["airports"]["EKCH"][0]["starts"][0]["lat"]=91;
        dataUpdate(true);Require(!std::filesystem::exists(folder/"airac"/"20250201000000.json"),"invalid fix promoted");
        package["airports"]={{"EKBI",J::array()}};dataUpdate(true);
        reference["airports"][0]["charts"]=J::array();ekdk::approaches::Load(reference,folder);
        Require(reference["airports"][0]["charts"].size()==1,"incomplete update displaced valid version");
        package["airports"]={{"EKCH",J::array()}};std::ofstream(folder/"approaches.local.json")<<package;
        ekdk::approaches::Load(reference,folder);Require(reference["airports"][0]["charts"].empty(),"local override ignored");
        std::cout << "Updater tests passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
