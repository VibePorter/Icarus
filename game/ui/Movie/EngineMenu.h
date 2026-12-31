#pragma once
#include "Player.h"
#include "PauseSession.h"
#include <d3d11.h>
#include <array>
#include <string>
#include "config.h"
#if (defined(_WIN32) && ENABLE_D3DCOMPILER) || defined(__APPLE__)
#define ICARUS_GPU_MENU 1 // otherwise the software renderer of the movie player
#else
#define ICARUS_GPU_MENU 0
#endif
namespace icarus::movie {
class Dx11MovieRenderer;
}
class ObjectiveManager;
namespace icarus::movie {
class EngineMenu {
    MoviePlayer player;
    std::unique_ptr<PauseSession> pauseSession;
    ID3D11DeviceContext* context=nullptr;
    ID3D11Texture2D* texture=nullptr;
    ID3D11ShaderResourceView* view=nullptr;
#if ICARUS_GPU_MENU
    std::unique_ptr<Dx11MovieRenderer> gpu;
#endif
    std::string error;
    bool ready=false,overlay=false,modal=false,healthHud=false,healthInitialized=false;
    std::array<double,3> lastHealth{};
    std::set<std::string> reported; // missing services, functions and movies already named
    double pointerX=0,pointerY=0;
public:
    EngineMenu();
    ~EngineMenu();
    bool initialize(ID3D11DeviceContext*,bool pause=false,uint32_t overlayMovie=0,MenuSettings* settings=nullptr,const ObjectiveManager* objectives=nullptr);
    const std::string& failureReason()const{return error;}
    bool resumeRequested=false;
    bool active()const{return ready;}
    unsigned soundsStarted=0;
    bool confirmationShowing()const{return pauseSession&&pauseSession->showing();}
    bool capturePreview(const std::string& path,std::string& error);
    bool setHealth(double base,double extra,double maxExtra);
    // Read-only diagnostics for the opt-in two-mission input smoke check.
    std::string missionDetailText();
    std::vector<std::string> missionRowTitles(); // top to bottom
    void message(uint32_t,uintptr_t,intptr_t);
    void draw(double seconds);
private:
    bool pumpPause();
    void playSound(const std::vector<MovieValue>& request);
};
}
