#define NOMINMAX
#include "SettingsStore.h"
#include <fstream>
#include <cstdlib>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif
namespace icarus::movie {
std::filesystem::path SettingsStore::defaultPath(){
    if(const char* overridePath=std::getenv("ICARUS_SETTINGS_FILE"))return std::filesystem::u8path(overridePath);
#ifdef _WIN32
    if(const wchar_t* local=_wgetenv(L"LOCALAPPDATA"))return std::filesystem::path(local)/L"Icarus"/L"settings.cfg";
#else
    if(const char* xdg=std::getenv("XDG_CONFIG_HOME"))return std::filesystem::path(xdg)/"icarus/settings.cfg";
    if(const char* home=std::getenv("HOME"))return std::filesystem::path(home)/".config/icarus/settings.cfg";
#endif
    return {}; // no writable profile was supplied
}
bool SettingsStore::load(const std::filesystem::path& path){
    file=path;error.clear();std::error_code ec;preserveInvalid=false;
    auto done=[&](bool success){saved=observed=values.revision();quiet=0;return success;};
    if(file.empty()){error="settings profile directory unavailable";return done(false);}
    bool exists=std::filesystem::exists(file,ec);if(!exists&&!ec)return done(true);
    auto size=std::filesystem::file_size(file,ec);
    if(ec||size>16384){error="settings file is unreadable or over budget";preserveInvalid=true;return done(false);}
    std::ifstream input(file,std::ios::binary);std::string bytes(size,'\0');
    if(!input.read(bytes.data(),bytes.size())||!values.decode(bytes,error)){if(error.empty())error="settings read failed";preserveInvalid=true;return done(false);}
    return done(true);
}
bool SettingsStore::flush(){
    if(values.revision()==saved)return error.empty();
    if(file.empty()){error="settings profile directory unavailable";return false;}
    std::error_code ec;if(!file.parent_path().empty())std::filesystem::create_directories(file.parent_path(),ec);
    if(ec){error="cannot create settings directory: "+ec.message();return false;}
    if(preserveInvalid){
        bool copied=false;for(unsigned i=0;i<100&&!copied;++i){auto backup=file;backup+=i?".invalid."+std::to_string(i):".invalid";
            if(std::filesystem::exists(backup,ec))continue;
            copied=std::filesystem::copy_file(file,backup,std::filesystem::copy_options::none,ec);if(ec){error="cannot preserve invalid settings: "+ec.message();return false;}}
        if(!copied){error="invalid settings backup limit";return false;}preserveInvalid=false;
    }
    auto temporary=file;temporary+=".tmp."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::string bytes=values.encode();std::ofstream output(temporary,std::ios::binary|std::ios::trunc);output.write(bytes.data(),bytes.size());output.flush();bool written=bool(output);output.close();written=written&&bool(output);
    if(!written){std::filesystem::remove(temporary,ec);error="settings temporary write failed";return false;}
#ifdef _WIN32
    if(!MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::filesystem::remove(temporary,ec);error="settings replacement failed";return false;}
#else
    std::filesystem::rename(temporary,file,ec);if(ec){std::filesystem::remove(temporary,ec);error="settings replacement failed";return false;}
#endif
    saved=observed=values.revision();quiet=0;error.clear();return true;
}
void SettingsStore::tick(double seconds){
    if(values.revision()==saved)return;
    if(values.revision()!=observed){observed=values.revision();quiet=0;}else if(std::isfinite(seconds)&&seconds>0)quiet+=std::min(seconds,1.);
    if(quiet>=.3&&!flush())quiet=-5;
}
}
