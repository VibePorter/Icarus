#define NOMINMAX
#include "EngineMenu.h"
#include "NewsReader.h"
#if ICARUS_GPU_MENU
#include "Dx11MovieRenderer.h"
#endif
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileSystem.h"
#include "cdcObjects/ObjectScreen.h"
#include "cdcObjects/UberObjectState.h"
#include "cdcResource/DRMReader.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/RenderResourceSection.h"
#include "cdcLocale/localstr.h"
#include "cdcSound/SoundPlex.h"
#include "cdcSound/MultiplexStream.h"
#include "cdcSound/SoundStreamHandler.h"
#include "cdc/dtp/soundplex.h"
#include "game/Gameloop.h"
#include "game/ObjectiveManager.h"
#include "game/script/game/NtSmartScript.h"
#include "game/ui/FrameImages.h"
#include "game/ui/MissionsData.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#ifdef _WIN32
#include <windowsx.h>
#else
#include "input/MenuMessages.h"
#endif
namespace icarus::movie {
static std::string keyName(const std::vector<MovieValue>& args){
    std::string result;
#ifdef _WIN32
    if(!args.empty()&&args[0].type==MovieValue::Number&&args[0].number>0&&args[0].number<256){
        wchar_t wide[64];char text[192];
        const int length=GetKeyNameTextW(LONG(MapVirtualKeyW(UINT(args[0].number),MAPVK_VK_TO_VSC)<<16),wide,64);
        const int bytes=length>0?WideCharToMultiByte(CP_UTF8,0,wide,length,text,sizeof(text),nullptr,nullptr):0;
        result.assign(text,size_t(std::max(bytes,0)));
    }
#endif
    return result;
}
std::string EngineMenu::nameOfKey(unsigned key){
    const uint32_t text=key==1?13755:key==2?13756:key==4?13757:0; // mouse buttons
    const char* button=text?localstr_get(text):nullptr;
    return button?button:keyName({MovieValue(double(key))});
}
EngineMenu::EngineMenu()=default;
EngineMenu::~EngineMenu(){stopBackgroundSound();if(view)view->Release();if(texture)texture->Release();if(context)context->Release();}
void EngineMenu::stopBackgroundSound(){if(backgroundStream){backgroundStream->Stop();backgroundStream.reset();}}
bool EngineMenu::initialize(ID3D11DeviceContext* deviceContext,bool pause,uint32_t overlayMovie,MenuSettings* settings,const ObjectiveManager* objectives,const ObjectScreen* screen){
    keypad=screen&&screen->kind==ObjectScreen::Keypad;newspaper=screen&&screen->kind==ObjectScreen::Newspaper;ebook=screen&&screen->kind==ObjectScreen::EBook;
    computer=screen&&screen->IsComputer();login=screen&&screen->kind==ObjectScreen::Login;mailbox=screen&&screen->kind==ObjectScreen::Mailbox;if(screen)overlayMovie=screen->movie;
    overlay=overlayMovie!=0;modal=pause;healthHud=overlayMovie==87489;subtitleHud=overlayMovie==87504;
    context=deviceContext;if(!context)return false;context->AddRef();
    auto file=[&](const char* path){auto* fs=cdc::getDefaultFileSystem();uint32_t size=fs->getSize(path);if(!size||size==UINT32_MAX||size>256*1024*1024){error=std::string("UI archive file missing or over budget: ")+path;return std::vector<char>{};}std::unique_ptr<char[]> bytes(cdc::FSHelper_ReadFile(path));if(!bytes){error=std::string("UI archive read failed: ")+path;return std::vector<char>{};}std::vector<char> data(bytes.get(),bytes.get()+size);if(!cdc::drm::unpack(data)){error="UI archive decompression failed";return std::vector<char>{};}return data;};
    const std::string screenFile=screen?"pc-w\\"+screen->file+".drm":std::string();
    auto outer=file(screen?screenFile.c_str():(pause||overlay)?"pc-w\\globalscaleformdatabase.drm":"pc-w\\globaloutershell.drm"),database=file("pc-w\\globaldatabase.drm"),locals=file("pc-w\\local\\locals.bin");
    if(!error.empty()||!player.load(outer,database,locals,error,overlayMovie?overlayMovie:pause?87518:87220)){std::fprintf(stderr,"Movie menu load: %s\n",error.c_str());return false;}
    player.host.sharedSettings=settings;
    if(pause)pauseSession=std::make_unique<PauseSession>(player.runtime,player.file());
    player.host.service=[this,pause](const std::string& name,const std::vector<MovieValue>&,MovieValue& result,std::string&){if(pause){if(pauseSession->request(name))return true;if(name=="PauseMenu_ResumeGameloop"){resumeRequested=true;return true;}if(name=="PauseMenu_DisableGameloop"||name=="PauseMenu_ExitMenu")return true;if(name=="PauseMenu_IsLoadAllowed"||name=="PauseMenu_IsSaveAllowed"||name=="PauseMenu_IsOnliveDemo"||name=="PauseMenu_ShouldShowDebugMenu"){result=MovieValue(false);return true;}}if(name=="MainMenu_StartNewGame"){Gameloop::RequestMainMenuAction(Gameloop::MainMenuAction::StartNewGame);return true;}if(name=="MainMenu_ExitGame"){Gameloop::RequestMainMenuAction(Gameloop::MainMenuAction::ExitGame);return true;}return false;};
    if(overlayMovie==87479&&!objectives){error="missions movie requires the live ObjectiveManager";std::fprintf(stderr,"Movie missions: %s\n",error.c_str());return false;}
    if(keypad)player.host.service=[this,code=*screen](const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,std::string& failure){
        if(name=="GetVirtualKeyName"){result=MovieValue(keyName(args));return true;}
        if(name=="Keypad_ValidateCode"){ // answered during the request
            const bool valid=!args.empty()&&args[0].type==MovieValue::String&&SCREEN_Accepts(code,args[0].text);
            MovieValue ignored;StartupReport called;
            if(player.runtime.invokeMethod("_root.MainKeypad_mc.isCodeValid",{MovieValue(valid)},ignored,called))return true;
            failure=called.status;return false;
        }
        if(name=="Keypad_OnCodeValidationCompleted"){screenTrigger=UberObjectState::CodeValid;return true;}
        if(name=="Keypad_StopInteracting"){if(!screenTrigger)screenTrigger=UberObjectState::ScreenClosed;return true;}
        if(name=="Keypad_StartHacking"){ // TODO
            if(reported.insert(name).second)std::fprintf(stderr,"Keypad: hacking is not implemented and skipped\n");
            return true;
        }
        return false;
    };
    if(newspaper){
        player.host.service=[this](const std::string& name,const std::vector<MovieValue>&,MovieValue& result,std::string&){
            if(name=="IsWidescreen"){result=MovieValue(true);return true;} // the stage always is
            if(name=="NewsReader_StopInteracting"){screenTrigger=UberObjectState::ReaderClosed;return true;}
            return false;
        };
        addNewsPictures(*screen);
    }
    if(ebook)player.host.service=[this](const std::string& name,const std::vector<MovieValue>&,MovieValue&,std::string&){
        if(name=="IReader_StopInteracting"){screenTrigger=UberObjectState::ReaderClosed;return true;}
        return false;
    };
    if(computer)prepareComputer(*screen);
    if(service)player.host.service=[this](const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,std::string&){
        if(name=="GetVirtualKeyName"){result=MovieValue(keyName(args));return true;}
        return service(name,args,result);
    };
    if(!player.start(error)){std::fprintf(stderr,"Movie menu startup: %s\n",error.c_str());return false;}
    if(!pause&&!overlay){
        // The movie makes no PlaySound request for its background cue at idle.
        // Start the sound named by the authored main menu descriptor here.
        constexpr uint32_t backgroundId=87189; // scaleform/pausemenu/mainmenu.snd
        if(std::find(player.sounds.begin(),player.sounds.end(),backgroundId)!=player.sounds.end()){
            auto* sound=static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(backgroundId));
            // mainmenu.snd wraps its stream in assignment/envelope nodes. Both
            // have their child in the first field of the converted payload.
            for(unsigned depth=0;sound&&sound->m_data&&depth<8;++depth){
                if(sound->m_type!=dtp::SoundPlex::SoundPlexSelector_Assignment&&
                   sound->m_type!=dtp::SoundPlex::SoundPlexSelector_Envelope)break;
                auto* child=static_cast<dtp::SoundPlex::Assignment*>(sound->m_data)->m_sound;
                if(child==sound){sound=nullptr;break;}
                sound=child;
            }
            if(sound&&sound->m_type==dtp::SoundPlex::SoundPlexSelector_Stream&&sound->m_data){
                const auto* stream=static_cast<const dtp::SoundPlex::Stream*>(sound->m_data);
                if(stream->m_streamName&&*stream->m_streamName){
                    backgroundStream.reset(cdc::MultiplexStream::CreateSoundStream(stream->m_streamName,stream->m_priorityStream));
                    if(backgroundStream){
                        auto* handler=static_cast<cdc::MultiplexStreamImpl*>(backgroundStream.get())->GetSoundStreamHandler();
                        handler->bus=cdc::AudioBus::Music;
                        backgroundStream->Play();
                        if(handler->ChannelCount()>0&&handler->GetVoice(0))
                            std::fprintf(stderr,"Movie menu: started background stream %s\n",stream->m_streamName);
                        else stopBackgroundSound();
                    }
                }
            }
            if(!backgroundStream)std::fprintf(stderr,"Movie menu: authored background sound %u could not be played (type %d)\n",backgroundId,sound?sound->m_type:-1);
        }else std::fprintf(stderr,"Movie menu: authored background sound %u is absent from the descriptor\n",backgroundId);
    }
    if(keypad&&!startKeypad()){std::fprintf(stderr,"Keypad startup: %s\n",error.c_str());return false;}
    if(newspaper&&!startNewspaper(*screen)){std::fprintf(stderr,"Newspaper startup: %s\n",error.c_str());return false;}
    if(ebook&&!startEBook(*screen)){std::fprintf(stderr,"E-book startup: %s\n",error.c_str());return false;}
    if(computer&&!startComputer(*screen)){std::fprintf(stderr,"Computer startup: %s\n",error.c_str());return false;}
    if(healthHud&&!player.runtime.setVariable("_root.mainHealthBar_mc.energyBar_mc._visible",MovieValue(false),error)){
        std::fprintf(stderr,"Health HUD energy placeholder: %s\n",error.c_str());return false;
    }
    // It makes its list of lines in the first frame
    if(subtitleHud)for(unsigned frame=0;frame<2;++frame)if(!player.advance(1./30,error)){std::fprintf(stderr,"Subtitles startup: %s\n",error.c_str());return false;}
    if(overlayMovie==87501){
        selection=std::make_unique<SelectionBox>(player.runtime,player.report);
        if(!selection->open(error)){std::fprintf(stderr,"Selection box startup: %s\n",error.c_str());return false;}
    }
    if(overlayMovie==87479){
        // The movie attaches its list and details panel in the first frame and connects
        // them itself. Missions sent before that are lost.
        for(unsigned frame=0;frame<2;++frame)if(!player.advance(1./30,error)){std::fprintf(stderr,"Movie missions startup: %s\n",error.c_str());return false;}
        icarus::ui::MissionsData data;if(!icarus::ui::collectMissionsData(*objectives,data,error))return false;
        auto invoke=[&](const std::string& path,const std::vector<MovieValue>& args){MovieValue result;if(!player.runtime.invokeMethod(path,args,result,player.report)){error=player.report.status;return false;}return true;};
        for(const auto& mission:data.missions){
            const double id=mission.id;
            if(!invoke("_root.MainMissionsLog.addMission",{MovieValue(id),MovieValue(double(mission.index)),MovieValue(mission.title),MovieValue(mission.description),MovieValue(double(mission.category)),MovieValue(double(mission.contentState)),MovieValue(double(mission.state))}))return false;
            for(const auto& objective:mission.objectives)if(!invoke("_root.MainMissionsLog.addObjective",{MovieValue(double(objective.missionId)),MovieValue(double(objective.id)),MovieValue(objective.title),MovieValue(objective.description),MovieValue(double(objective.category)),MovieValue(double(objective.state)),MovieValue(objective.optional)}))return false;
        }
        if(!invoke("_root.MainMissionsLog.IScaleformInterface_onControllerReady",{}))return false;
    }
#if ICARUS_GPU_MENU
    gpu=std::make_unique<Dx11MovieRenderer>();if(!gpu->initialize(context,player.file(),player.boundAssets(),error)){std::fprintf(stderr,"Movie menu GPU initialization: %s\n",error.c_str());gpu.reset();return false;}ready=true;return true;
#endif
    ID3D11Device* device=nullptr;context->GetDevice(&device);D3D11_TEXTURE2D_DESC desc{};desc.Width=1280;desc.Height=720;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    HRESULT hr=device->CreateTexture2D(&desc,nullptr,&texture);if(SUCCEEDED(hr))hr=device->CreateShaderResourceView(texture,nullptr,&view);device->Release();if(FAILED(hr)){error="UI presentation texture allocation failed";std::fprintf(stderr,"%s\n",error.c_str());return false;}ready=true;return true;
}
bool EngineMenu::startKeypad(){
    MovieValue ignored;
    // It attaches its keys in the first frames and listens to them once a controller is there
    for(unsigned frame=0;frame<5;++frame)if(!player.advance(1./30,error))return false;
    if(player.runtime.invokeMethod("_root.MainKeypad_mc.IScaleformInterface_onControllerReady",{},ignored,player.report)&&
        player.runtime.invoke("Keypad_IScaleformInterface_onControllerStatusChanged",{},ignored,player.report))return true;
    error=player.report.status;return false;
}
void EngineMenu::prepareComputer(const ObjectScreen& screen){ // 0x7F1710
    player.host.service=[this,code=screen](const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,std::string& failure){
        auto notYet=[&](const char* text){if(reported.insert(text).second)std::fprintf(stderr,"Computer: %s\n",text);};
        if(name=="GetVirtualKeyName"){result=MovieValue(keyName(args));return true;}
        if(name=="ComputerAuthentication_ValidatePassword"){ // answered during the request
            password.answered=true;
            return ComputerScreens::answer(player,!args.empty()&&args[0].type==MovieValue::String&&SCREEN_Accepts(code,args[0].text),failure);
        }
        if(name=="ComputerAuthentication_OnLoginCompleted"){screenTrigger=UberObjectState::CodeValid;return true;}
        if(name=="ComputerAuthentication_StopInteracting"||name=="ComputerEmails_Disconnect"){if(!screenTrigger)screenTrigger=UberObjectState::ScreenClosed;return true;}
        if(name=="ComputerAuthentication_StartHacking"){if(code.canBeHacked)notYet("hacking is not implemented and skipped");return true;} // TODO
        if(name=="ComputerEmails_OnEmailRead"){ // 0x7E4E90
            const size_t index=args.empty()||args[0].type!=MovieValue::Number||!(args[0].number>=0)||args[0].number>=double(code.mails.size())?code.mails.size():size_t(args[0].number);
            if(index<code.mails.size()){
                SCREEN_MarkRead(code.mails[index].id);
                // Each time and not only the first, as the scripts look at the state of the missions themselves
                if(code.mails[index].hasReaction)ExecuteGameSmartScript(code.mails[index].reaction);
            }
            return true;
        }
        for(const char* ending:{"_SetCursorType","_PCBeginTextInput","_PCEndTextInput","_onASAPIReady"}) // the system's cursor and keys are used
            if(name.size()>std::strlen(ending)&&!name.compare(name.size()-std::strlen(ending),std::string::npos,ending))return true;
        return false;
    };
    // They stay loaded, as email_database.drm does
    auto* textures=static_cast<cdc::RenderResourceSection*>(cdc::g_resolveSections[5]);
    std::set<uint32_t> added;
    for(const auto& mail:screen.mails)if(mail.picture&&added.insert(mail.picture).second){
        TexturePixels pixels;std::string reason="not loaded";
        const void* data=textures->GetSize(mail.picture)?textures->GetResolveBasePointer(mail.picture):nullptr;
        if(!data||!decodeTexture(data,textures->GetSize(mail.picture),pixels,reason)||!player.addPicture(std::to_string(mail.picture),std::move(pixels),reason))
            std::fprintf(stderr,"Computer: picture %x of a sender is missing: %s\n",mail.picture,reason.c_str());
    }
}
bool EngineMenu::startComputer(const ObjectScreen& screen){
    auto text=[](uint16_t id){const char* value=id?localstr_get(id):nullptr;return std::string(value?value:"");};
    if(login)return ComputerScreens::openLogin(player,text(screen.username),error);
    if(!mailbox)return true; // the start-up screen runs by itself, and its object goes on after a time
    std::vector<ComputerScreens::Mail> mails;
    for(const auto& mail:screen.mails)mails.push_back({text(mail.from),text(mail.to),text(mail.subject),text(mail.text),mail.picture,mail.type,mail.read});
    return ComputerScreens::openMailbox(player,mails,error);
}
// They come with the level, whose textures keep their serialized data
void EngineMenu::addNewsPictures(const ObjectScreen& screen){
    auto* textures=static_cast<cdc::RenderResourceSection*>(cdc::g_resolveSections[5]);
    auto add=[&](const std::vector<NewsPage::Picture>& pictures,std::vector<std::string>& names){
        for(const auto& picture:pictures){
            TexturePixels pixels;std::string reason="not loaded";
            const void* data=textures->GetSize(picture.texture)?textures->GetResolveBasePointer(picture.texture):nullptr;
            if(data&&decodeTexture(data,textures->GetSize(picture.texture),pixels,reason)&&player.addPicture(picture.name,std::move(pixels),reason))names.push_back(picture.name);
            else std::fprintf(stderr,"Newspaper: picture %x is missing: %s\n",picture.texture,reason.c_str());
        }
    };
    add(screen.news.pictures,newsPictures);add(screen.news.ads,newsAds);
}
bool EngineMenu::startNewspaper(const ObjectScreen& screen){
    auto text=[](uint16_t id){const char* value=localstr_get(id);return std::string(value?value:"");};
    const auto& page=screen.news;
    const NewsReader::Text texts{text(page.name),text(page.headline),text(page.text),text(page.secondHeadline),text(page.secondText)};
    return NewsReader::open(player,page.headline?&texts:nullptr,newsPictures,newsAds,error);
}
bool EngineMenu::startEBook(const ObjectScreen& screen){ // 0x7F05F0. SetReadableData also opens the book
    if(!screen.book.title||!screen.book.text){error="e-book has no reader content";return false;}
    for(unsigned frame=0;frame<2;++frame)if(!player.advance(1./30,error))return false;
    const char* title=localstr_get(screen.book.title),*body=localstr_get(screen.book.text);
    if(!title||!body||!*title||!*body){error="e-book localized text is missing";return false;}
    MovieValue ignored;
    if(!player.runtime.invokeMethod("_root.IReader_mc.SetReadableData",{MovieValue(std::string(title)),MovieValue(std::string(body))},ignored,player.report)){
        error=player.report.status;return false;
    }
    // Its buttons show themselves as they are made. This hides those of a gamepad again
    if(!player.runtime.invokeMethod("_root.IReader_mc.IScaleformInterface_onControllerStatusChanged",{},ignored,player.report)){
        error=player.report.status;return false;
    }
    return true;
}
EngineMenu::Placement EngineMenu::placement(double width,double height)const{
    double stageWidth=1280,stageHeight=720,part=1;
    if(keypad||computer){ // made for the device itself, a keypad's is a square. Only used if that has no place for it, see DeviceScreen
        const auto& bounds=player.file().bounds;
        if(bounds[1]>bounds[0]&&bounds[3]>bounds[2]){stageWidth=(double(bounds[1])-bounds[0])/20;stageHeight=(double(bounds[3])-bounds[2])/20;}
        part=.8;
    }
    const double scale=part*std::min(width/stageWidth,height/stageHeight);
    return {(width-stageWidth*scale)/2,(height-stageHeight*scale)/2,stageWidth*scale,stageHeight*scale,stageWidth,stageHeight};
}
void EngineMenu::message(uint32_t message,uintptr_t wparam,intptr_t lparam){
    if(!ready)return;if(message==WM_KILLFOCUS){if(pauseSession)pauseSession->releaseInput();return;}MovieInput input;
    if(message==WM_KEYDOWN||message==WM_SYSKEYDOWN||message==WM_KEYUP||message==WM_SYSKEYUP){input.kind=message==WM_KEYDOWN||message==WM_SYSKEYDOWN?MovieInput::KeyDown:MovieInput::KeyUp;input.code=unsigned(wparam);}
    else if(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP){input.kind=message==WM_MOUSEMOVE?MovieInput::MouseMove:message==WM_LBUTTONDOWN?MovieInput::MouseDown:MovieInput::MouseUp;auto* viewport=ImGui::GetMainViewport();const auto place=placement(viewport->Size.x,viewport->Size.y);if(place.width<=0||place.height<=0)return;pointerX=(GET_X_LPARAM(lparam)-place.x)*place.stageWidth/place.width;pointerY=(GET_Y_LPARAM(lparam)-place.y)*place.stageHeight/place.height;if(worldPointer){float uv[2]{-1,-1};if(!worldPointer(GET_X_LPARAM(lparam)/viewport->Size.x,GET_Y_LPARAM(lparam)/viewport->Size.y,uv))uv[0]=uv[1]=-1;pointerX=uv[0]*place.stageWidth;pointerY=uv[1]*place.stageHeight;}input.x=pointerX;input.y=pointerY;}
    else if(message==WM_MOUSEWHEEL){input.kind=MovieInput::MouseWheel;input.wheel=GET_WHEEL_DELTA_WPARAM(wparam)/WHEEL_DELTA;if(newspaper||ebook||computer)input.wheel=-input.wheel; /* their movies take positive as down */ input.x=pointerX;input.y=pointerY;}else return;
    if(computer&&(input.kind==MovieInput::KeyDown||input.kind==MovieInput::KeyUp)){
        if(login&&input.kind==MovieInput::KeyDown&&password.press(input.code)&&!ComputerScreens::showPassword(player,password.text,error)){std::fprintf(stderr,"Computer password: %s\n",error.c_str());ready=false;return;}
        if((input.code>='A'&&input.code<='Z')||(login&&input.code!=13&&input.code!=27))return; // the movies take letters for buttons of a gamepad
    }
    if(pauseSession&&pauseSession->showing()&&input.kind==MovieInput::KeyDown&&(input.code==13||input.code==65)&&(lparam&(intptr_t(1)<<30)))return;
    if(pauseSession&&!pauseSession->allowInput(input))return;
    bool wasModal=pauseSession&&pauseSession->showing();
    if(!player.input(input,error)){std::fprintf(stderr,"Movie menu input: %s\n",error.c_str());ready=false;}
    else if(wasModal&&!pauseSession->pointer(input,player.report)){std::fprintf(stderr,"Pause pointer: %s\n",player.report.status.c_str());ready=false;}
    else pumpPause();
}
bool EngineMenu::pumpPause(){
    if(!pauseSession)return true;
    if(!pauseSession->pump(player.report)){error=player.report.status;std::fprintf(stderr,"Pause confirmation: %s\n",error.c_str());ready=false;return false;}
    auto action=pauseSession->takeConfirmed();
    if(action==PauseSession::Action::ExitGame)Gameloop::RequestMainMenuAction(Gameloop::MainMenuAction::ExitGame);
    if(action==PauseSession::Action::ReturnToTitle)Gameloop::RequestMainMenuAction(Gameloop::MainMenuAction::ReturnToTitle);
    return true;
}
ID3D11ShaderResourceView* EngineMenu::image()const{return shown;}
void EngineMenu::setVideo(ID3D11ShaderResourceView* video){
#if defined(_WIN32) && ENABLE_D3DCOMPILER
    if(gpu)gpu->setVideo(video);
#else
    (void)video; // TODO: the other renderer leaves videos out
#endif
}
void EngineMenu::draw(double seconds){
    if(!ready)return;
    if(subtitleHud&&subtitle.empty()&&(subtitleQuiet+=seconds)>.5)return; // faded out
    if(!player.advance(std::min(seconds,0.25),error)){std::fprintf(stderr,"Movie menu advance: %s\n",error.c_str());ready=false;return;}
    if(!pumpPause())return;
    ID3D11ShaderResourceView* presentation=view;
#if ICARUS_GPU_MENU
    if(gpu){Dictionary dictionary;StaticFrame frame;if(!player.frame(dictionary,frame,error)||!gpu->render(dictionary,frame,error)){std::fprintf(stderr,"Movie menu GPU render: %s\n",error.c_str());ready=false;return;}presentation=gpu->image();}
    else
#endif
    {
    RasterImage image;if(!player.render(1280,720,image,error)){std::fprintf(stderr,"Movie menu render: %s\n",error.c_str());ready=false;return;}
    D3D11_MAPPED_SUBRESOURCE mapped{};if(FAILED(context->Map(texture,0,D3D11_MAP_WRITE_DISCARD,0,&mapped))){error="UI presentation texture upload failed";ready=false;return;}for(unsigned y=0;y<image.height;++y)std::memcpy(static_cast<char*>(mapped.pData)+size_t(y)*mapped.RowPitch,image.rgba.data()+size_t(y)*image.width*4,size_t(image.width)*4);context->Unmap(texture,0);
    }
    shown=presentation;
    if(!worldPointer){
    auto* viewport=ImGui::GetMainViewport();const auto place=placement(viewport->Size.x,viewport->Size.y);const ImVec2 start{viewport->Pos.x+float(place.x),viewport->Pos.y+float(place.y)};auto* drawList=modal?ImGui::GetForegroundDrawList():ImGui::GetBackgroundDrawList();if(!overlay||keypad||computer)drawList->AddRectFilled(viewport->Pos,{viewport->Pos.x+viewport->Size.x,viewport->Pos.y+viewport->Size.y},keypad||computer?IM_COL32(0,0,0,130):IM_COL32_BLACK);drawList->AddImage(FrameImages<ID3D11ShaderResourceView>::Get().Keep(presentation),start,{start.x+float(place.width),start.y+float(place.height)});
    }
    // What the movie asks for and does not get, each named once.
    auto missing=[&](const char* what,const auto& names){for(const auto& name:names)if(reported.insert(what+name).second)std::fprintf(stderr,"Movie menu: %s %s\n",what,name.c_str());};
    missing("no such service:",player.host.unsupported);missing("no such function:",player.report.missingCallables);missing("movie not loaded:",player.report.missingMovies);missing("no such frame label:",player.report.missingLabels);
    for(const auto& request:player.host.soundRequests)playSound(request);
    player.host.soundRequests.clear();
}
bool EngineMenu::setHealth(double base,double extra,double maxExtra){
    if(!ready||!healthHud){error="health HUD movie is unavailable";return false;}
    const std::array<double,3> values{base,extra,maxExtra};
    for(double value:values)if(!std::isfinite(value)||value<0){error="invalid health HUD value";return false;}
    if(healthInitialized&&values==lastHealth)return true;
    MovieValue ignored;
    const char* method=healthInitialized?"SetHealth":"initHealth";
    const std::string path=std::string("_root.mainHealthBar_mc.healthBar_mc.")+method;
    const std::vector<MovieValue> args{MovieValue(base),MovieValue(extra),MovieValue(maxExtra)};
    if(!player.runtime.invokeMethod(path,args,ignored,player.report)){
        error=player.report.status;
        std::fprintf(stderr,"Health HUD: %s\n",error.c_str());
        ready=false;
        return false;
    }
    lastHealth=values;
    healthInitialized=true;
    return true;
}
bool EngineMenu::setEnergy(unsigned fullCells,double inCell,unsigned cells,double perCell){
    if(!ready||!healthHud||!std::isfinite(inCell)||!std::isfinite(perCell)||inCell<0||perCell<=0||cells>100)return false;
    const std::array<double,4> values{double(fullCells),std::floor(inCell+.5),double(cells),std::floor(perCell+.5)};
    if(energyInitialized&&values==lastEnergy)return true;
    const std::string bar="_root.mainHealthBar_mc.energyBar_mc.";
    MovieValue ignored;
    if(!player.runtime.invokeMethod(bar+"update",{MovieValue(values[0]),MovieValue(values[1]),MovieValue(values[2]),MovieValue(values[3])},ignored,player.report)||
        (!energyInitialized&&!player.runtime.setVariable(bar+"_visible",MovieValue(true),error))){
        if(!energyFailed)std::fprintf(stderr,"Energy HUD: %s\n",player.report.status.c_str());
        energyFailed=true;return false; // it stays hidden, the health is still shown
    }
    lastEnergy=values;energyInitialized=true;
    return true;
}
bool EngineMenu::setSubtitle(const std::string& text){
    if(!ready||!subtitleHud)return false;
    if(text==subtitle)return true;
    MovieValue ignored;
    const bool called=text.empty()?player.runtime.invokeMethod("_root.MainSubtitles_mc.Clear",{},ignored,player.report):
        player.runtime.invokeMethod("_root.MainSubtitles_mc.AddLine",{MovieValue(text)},ignored,player.report);
    if(!called){error=player.report.status;std::fprintf(stderr,"Subtitles: %s\n",error.c_str());ready=false;return false;}
    subtitle=text;subtitleQuiet=0;
    return true;
}
bool EngineMenu::setSelection(const std::string& name,const std::string& key,const std::string& action,double right,double top){
    if(!ready||!selection)return false;
    const auto* viewport=ImGui::GetMainViewport();const auto place=placement(viewport->Size.x,viewport->Size.y);
    if(!selection->show(name,key,action,(right*viewport->Size.x-place.x)/place.width,(top*viewport->Size.y-place.y)/place.height,error)){
        std::fprintf(stderr,"Selection box: %s\n",error.c_str());ready=false;return false;
    }
    return true;
}
bool EngineMenu::capturePreview(const std::string& path,std::string& captureError){
    RasterImage image;if(!player.render(1280,720,image,captureError))return false;std::ofstream output(path,std::ios::binary|std::ios::trunc);if(!output){captureError="movie preview capture could not be opened";return false;}output<<"P6\n"<<image.width<<" "<<image.height<<"\n255\n";for(size_t i=0;i<image.rgba.size();i+=4){output.put(char(image.rgba[i]));output.put(char(image.rgba[i+1]));output.put(char(image.rgba[i+2]));}if(!output){captureError="movie preview capture write failed";return false;}return true;
}
std::string EngineMenu::missionDetailText(){
    if(!ready)return {};
    const auto* scene=player.runtime.scene();
    if(!scene)return {};
    const size_t info=scene->find("_root.MainMissionsLog.infobox_mc");
    if(!info)return {};
    std::string result;
    std::function<void(size_t)> collect=[&](size_t id){
        const auto* node=scene->get(id);
        if(!node)return;
        if(!node->text.empty()){result+=node->text;result+='\n';}
        for(const auto& child:node->children)collect(child.second);
    };
    collect(info);
    return result;
}
std::vector<std::string> EngineMenu::missionRowTitles(){
    if(!ready)return {};
    const auto* scene=player.runtime.scene();
    const size_t list=scene?scene->find("_root.MainMissionsLog.list_mc"):0;
    if(!list)return {};
    std::vector<std::pair<double,std::string>> rows;
    std::function<void(size_t,double,bool)> collect=[&](size_t id,double y,bool row){
        const auto* node=scene->get(id);
        if(!node)return;
        y+=node->placement.matrix.y;
        if(row&&node->placement.name=="title_txt")rows.emplace_back(y,node->text);
        row=node->placement.name.rfind("missionItem",0)==0;
        for(const auto& child:node->children)collect(child.second,y,row);
    };
    collect(list,0,false);
    std::sort(rows.begin(),rows.end());
    std::vector<std::string> titles;
    for(auto& row:rows)titles.push_back(std::move(row.second));
    return titles;
}
// The movie names a sound by its position in the list of its descriptor, and a program that
// DXHRDC.exe ignores as well. The data comes with globaloutershell.drm, which stays loaded.
void EngineMenu::playSound(const std::vector<MovieValue>& request){
    if(request.empty()||request[0].type!=MovieValue::Number||!(request[0].number>=0)||request[0].number>=double(player.sounds.size()))return;
    const uint32_t id=player.sounds[size_t(request[0].number)];if(!id)return;
    auto* sound=static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(id));
    if(sound&&cdc::SOUND_StartPaused(sound,0.f).isSet()){++soundsStarted;return;}
    if(reported.insert("sound "+std::to_string(id)).second)std::fprintf(stderr,"Movie menu: sound %u is not loaded or cannot be played\n",id);
}
}
