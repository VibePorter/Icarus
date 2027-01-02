#pragma once
#include "Player.h"
#include "PauseSession.h"
#include "ComputerScreens.h"
#include "SelectionBox.h"
#include <d3d11.h>
#include <array>
#include <functional>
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
namespace cdc { class MultiplexStream; }
class ObjectiveManager;
struct ObjectScreen;
namespace icarus::movie {
class EngineMenu {
    MoviePlayer player;
    std::unique_ptr<PauseSession> pauseSession;
    std::unique_ptr<cdc::MultiplexStream> backgroundStream;
    ID3D11DeviceContext* context=nullptr;
    ID3D11Texture2D* texture=nullptr;
    ID3D11ShaderResourceView* view=nullptr;
#if ICARUS_GPU_MENU
    std::unique_ptr<Dx11MovieRenderer> gpu;
#endif
    std::string error;
    bool ready=false,overlay=false,modal=false,healthHud=false,healthInitialized=false,subtitleHud=false,keypad=false,newspaper=false,ebook=false,login=false,computer=false,mailbox=false;
    TypedPassword password;
    std::unique_ptr<SelectionBox> selection;
    std::string subtitle;
    double subtitleQuiet=1; // seconds since the last one was taken away
    std::array<double,3> lastHealth{};
    std::array<double,4> lastEnergy{};
    bool energyInitialized=false,energyFailed=false;
    std::set<std::string> reported; // missing services, functions and movies already named
    double pointerX=0,pointerY=0;
    std::function<bool(float,float,float*)> worldPointer;
    ID3D11ShaderResourceView* shown=nullptr;
public:
    EngineMenu();
    ~EngineMenu();
    bool initialize(ID3D11DeviceContext*,bool pause=false,uint32_t overlayMovie=0,MenuSettings* settings=nullptr,const ObjectiveManager* objectives=nullptr,const ObjectScreen* screen=nullptr);
    // Of an in-world screen: the trigger for its object once the player is done with it, see UberObjectState::ScreenTrigger. Else 0
    uint32_t screenTrigger=0;
    const std::string& failureReason()const{return error;}
    bool resumeRequested=false;
    bool active()const{return ready;}
    unsigned soundsStarted=0;
    bool confirmationShowing()const{return pauseSession&&pauseSession->showing();}
    bool capturePreview(const std::string& path,std::string& error);
    bool setHealth(double base,double extra,double maxExtra);
    bool setEnergy(unsigned fullCells,double inCell,unsigned cells,double perCell); // 0x7E6960
    bool setSubtitle(const std::string&); // empty for none. The movie fades and sizes them
    // The box at what the player can use, `right` and `top` are its edges in the window from 0 to 1. Draw it only then
    bool setSelection(const std::string& name,const std::string& key,const std::string& action,double right,double top);
    // Read-only diagnostics for the opt-in two-mission input smoke check.
    std::string missionDetailText();
    std::vector<std::string> missionRowTitles(); // top to bottom
    void message(uint32_t,uintptr_t,intptr_t);
    // Shows the movie on something in the world. `pointer` gets a place of the window from 0,0 to 1,1, and returns
    // where that is on the movie. Without it the movie is shown in the middle of the window
    using Pointer=std::function<bool(float x,float y,float uv[2])>;
    void showInWorld(Pointer pointer){worldPointer=std::move(pointer);}
    ID3D11ShaderResourceView* image()const; // null before the first draw
    void draw(double seconds);
    std::function<bool(const std::string&,const std::vector<MovieValue>&,MovieValue&)> service; // set before initialize, for movies of others
    static std::string nameOfKey(unsigned key); // a virtual key
    MoviePlayer& movie(){return player;}
    void setVideo(ID3D11ShaderResourceView*); // for the videos of the movie, before each draw
    void stopBackgroundSound();
private:
    bool startKeypad();
    std::vector<std::string> newsPictures,newsAds;
    void addNewsPictures(const ObjectScreen&);
    bool startNewspaper(const ObjectScreen&);
    bool startEBook(const ObjectScreen&);
    void prepareComputer(const ObjectScreen&); // before the movie starts
    bool startComputer(const ObjectScreen&);
    // Where the picture is in the window, and how large the stage is
    struct Placement{double x,y,width,height,stageWidth,stageHeight;};
    Placement placement(double width,double height)const;
    bool pumpPause();
    void playSound(const std::vector<MovieValue>& request);
};
}
