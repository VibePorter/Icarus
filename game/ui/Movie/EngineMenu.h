#pragma once
#include "Player.h"
#include "PauseSession.h"
#include <d3d11.h>
#include "config.h"
namespace icarus::movie {
class Dx11MovieRenderer;
class EngineMenu {
    MoviePlayer player;
    std::unique_ptr<PauseSession> pauseSession;
    ID3D11DeviceContext* context=nullptr;
    ID3D11Texture2D* texture=nullptr;
    ID3D11ShaderResourceView* view=nullptr;
#if defined(_WIN32) && ENABLE_D3DCOMPILER
    std::unique_ptr<Dx11MovieRenderer> gpu;
#endif
    std::string error;
    bool ready=false,overlay=false,modal=false;
    std::set<std::string> reported; // missing services, functions and movies already named
    double pointerX=0,pointerY=0;
public:
    EngineMenu();
    ~EngineMenu();
    bool initialize(ID3D11DeviceContext*,bool pause=false,uint32_t overlayMovie=0,MenuSettings* settings=nullptr);
    bool resumeRequested=false;
    bool active()const{return ready;}
    unsigned soundsStarted=0;
    bool confirmationShowing()const{return pauseSession&&pauseSession->showing();}
    void message(uint32_t,uintptr_t,intptr_t);
    void draw(double seconds);
private:
    bool pumpPause();
    void playSound(const std::vector<MovieValue>& request);
};
}
