#include "core/storage.h"
#include "core/json.h"
#include "core/wav.h"
#include <cstdlib>
#include <fstream>
#include <set>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

namespace drumbuddy {
namespace {
std::filesystem::path knownFolder(
#ifdef _WIN32
    REFKNOWNFOLDERID id
#else
    int
#endif
) {
#ifdef _WIN32
    PWSTR value=nullptr; if(SHGetKnownFolderPath(id,KF_FLAG_DEFAULT,nullptr,&value)==S_OK && value) {std::filesystem::path p(value);CoTaskMemFree(value);return p;}
    std::vector<wchar_t> environment(32768);if(GetEnvironmentVariableW(L"APPDATA",environment.data(),static_cast<DWORD>(environment.size())))return std::filesystem::path(environment.data());
#else
    if(const char* p=std::getenv("HOME"))return std::filesystem::u8path(p);
#endif
    return std::filesystem::current_path();
}
std::string textFile(const std::filesystem::path& path) {
    auto bytes=readFile(path,4*1024*1024);return {reinterpret_cast<const char*>(bytes.data()),bytes.size()};
}
void atomicWrite(const std::filesystem::path& path,const std::string& data,bool backup) {
    std::filesystem::create_directories(path.parent_path());
    auto temp=path;temp+=L".tmp-"+std::to_wstring(
#ifdef _WIN32
        GetCurrentProcessId()
#else
        1
#endif
    )+L"-"+std::to_wstring(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    {std::ofstream out(temp,std::ios::binary|std::ios::trunc);if(!out)throw std::runtime_error("Temporäre Einstellungsdatei kann nicht geschrieben werden");out.write(data.data(),static_cast<std::streamsize>(data.size()));out.flush();if(!out)throw std::runtime_error("Einstellungsdatei konnte nicht vollständig geschrieben werden");}
    if(backup && std::filesystem::is_regular_file(path)) {auto copy=path;copy+=L".bak";std::error_code ec;std::filesystem::copy_file(path,copy,std::filesystem::copy_options::overwrite_existing,ec);}
#ifdef _WIN32
    if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {std::error_code ec;std::filesystem::remove(temp,ec);throw std::runtime_error("Einstellungsdatei konnte nicht atomar ersetzt werden");}
#else
    std::error_code ec;std::filesystem::rename(temp,path,ec);if(ec){std::filesystem::remove(temp);throw std::runtime_error("Einstellungsdatei konnte nicht atomar ersetzt werden");}
#endif
}
std::filesystem::path basePath(const std::string& kitId,bool backup) {
    if(kitId.empty()||kitId.size()>64||kitId.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)throw std::runtime_error("Ungültige Kit-ID für Grundmix");
    auto p=userDataDirectory()/"base-mixes"/std::filesystem::u8path(kitId+".json");if(backup)p+=L".bak";return p;
}
}
std::filesystem::path userDataDirectory() {
#ifdef _WIN32
    return knownFolder(FOLDERID_RoamingAppData)/"DrumBuddy";
#else
    return knownFolder(0)/".config"/"DrumBuddy";
#endif
}
std::filesystem::path defaultLibraryDirectory() {
#ifdef _WIN32
    return knownFolder(FOLDERID_Documents)/"DrumBuddy"/"Library";
#else
    return knownFolder(0)/"Music"/"DrumBuddy"/"Library";
#endif
}
LibrarySettings loadLibrarySettings() {
    LibrarySettings result;const auto path=userDataDirectory()/"settings.json";
    try {auto json=parseJson(textFile(path));if(json.at("settings_version").integer(1,1)!=1)throw std::runtime_error("version");for(const auto& item:json.at("library_roots").items()) {auto s=item.text();if(!s.empty()&&s.size()<=32768)result.roots.push_back(std::filesystem::u8path(s));}}
    catch(...) {}
    if(result.roots.empty()){
        result.roots.push_back(defaultLibraryDirectory());
#ifdef _WIN32
        result.roots.push_back(knownFolder(FOLDERID_Documents)/"DrumBuddy"/"Kits");
#endif
    }return result;
}
void saveLibrarySettings(const LibrarySettings& settings) {
    std::string json="{\"settings_version\":1,\"library_roots\":[";std::set<std::string> unique;bool first=true;
    for(const auto& root:settings.roots){auto s=std::filesystem::absolute(root).lexically_normal().u8string();if(s.empty()||s.size()>32768||!unique.insert(s).second)continue;if(!first)json+=',';first=false;json+=quoteJson(s);}json+="]}";atomicWrite(userDataDirectory()/"settings.json",json,true);
}
std::optional<std::filesystem::path> findKitById(const std::string& kitId,const LibrarySettings& settings,std::vector<std::string>* duplicates) {
    std::optional<std::filesystem::path> found;std::size_t visited=0;
    for(const auto& root:settings.roots) {std::error_code ec;if(!std::filesystem::is_directory(root,ec))continue;
        std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;
        for(;it!=end&&visited<100000;it.increment(ec),++visited){if(ec){ec.clear();continue;}if(it.depth()>8){it.disable_recursion_pending();continue;}if(!it->is_regular_file(ec)||it->path().filename()!=L"kit.json")continue;
            try {auto j=parseJson(textFile(it->path()));if(j.at("format").text()!="drumbuddy-kit"||j.at("format_version").integer(1,1)!=1||j.at("kit_id").text()!=kitId)continue;auto canonical=std::filesystem::canonical(it->path());if(!found)found=canonical;else if(duplicates)duplicates->push_back(canonical.u8string());}catch(...){}
        }
    }return found;
}
std::optional<PlayerState> loadBaseMix(const std::string& kitId,bool backup) {try {auto p=basePath(kitId,backup);if(!std::filesystem::is_regular_file(p))return std::nullopt;auto s=parsePlayerState(textFile(p));if(s.kitId!=kitId)throw std::runtime_error("Grundmix gehört zu anderem Kit");return s;}catch(...){return std::nullopt;}}
void saveBaseMix(const PlayerState& state) {if(state.kitId.empty())throw std::runtime_error("Ohne Kit kann kein Grundmix gespeichert werden");atomicWrite(basePath(state.kitId,false),serializePlayerState(state),true);}
}
