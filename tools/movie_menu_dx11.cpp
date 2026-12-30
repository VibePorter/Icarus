#define NOMINMAX
#include "game/ui/Movie/Dx11MovieRenderer.h"
#include <d3d11sdklayers.h>
#include <wrl/client.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
extern "C" {
#include "miniz/miniz.h"
}
using Microsoft::WRL::ComPtr;
using namespace icarus::movie;
static void check(bool valid,const std::string& message){if(!valid)throw std::runtime_error(message);}
static std::vector<char> file(const char* name){std::ifstream input(name,std::ios::binary|std::ios::ate);auto size=input.tellg();check(input&&size>=0&&size<=256*1024*1024,"input file size");std::vector<char> bytes(static_cast<size_t>(size));input.seekg(0);check(bool(input.read(bytes.data(),bytes.size())),"input file read");return bytes;}
static void synthetic(ID3D11DeviceContext* context){
    MovieFile movie;movie.bounds={0,400,0,400};Dictionary dictionary;Shape square;square.id=1;square.fills.push_back({});square.fills[0].color={255,0,0,255};square.bounds={0,200,0,200};for(auto edge:std::vector<std::pair<Point,Point>>{{{0,0},{200,0}},{{200,0},{200,200}},{{200,200},{0,200}},{{0,200},{0,0}}})square.edges.push_back({edge.first,{},edge.second,false,0,1,0});dictionary.shapes[1]=square;
    Dx11MovieRenderer renderer;std::string error;check(renderer.initialize(context,movie,{},error),error);DrawCommand red{};red.kind=DrawCommand::ShapeDraw;red.object.character=1;red.world.x=40;red.world.y=40;StaticFrame frame;frame.commands.push_back(red);check(renderer.render(dictionary,frame,error),error);RasterImage image;check(renderer.readback(image,error),error);
    auto sample=[&](unsigned x,unsigned y,unsigned channel){return image.rgba[(size_t(y)*image.width+x)*4+channel];};check(sample(256,144,0)==255&&sample(256,144,3)==255&&sample(1100,650,3)==0,"solid fill readback");
    DrawCommand mask=red;mask.kind=DrawCommand::BeginMask;mask.world.a=mask.world.d=.5;frame.commands={mask};mask.kind=DrawCommand::ShapeDraw;frame.commands.push_back(mask);mask.kind=DrawCommand::MaskContent;frame.commands.push_back(mask);frame.commands.push_back(red);mask.kind=DrawCommand::EndMask;frame.commands.push_back(mask);check(renderer.render(dictionary,frame,error)&&renderer.readback(image,error),error);check(sample(200,100,3)==255&&sample(600,300,3)==0,"stencil clipping readback");
    frame.commands={red};frame.commands[0].color.multiply[3]=.5;check(renderer.render(dictionary,frame,error)&&renderer.readback(image,error),error);check(sample(256,144,0)>=254&&sample(256,144,3)>=127&&sample(256,144,3)<=128,"straight-alpha presentation readback");
    std::cout<<"DX11 original fixtures: solid fill, mask and straight alpha passed\n";
}
int main(int argc,char** argv){try{
    check(argc==1||argc==5,"Usage: movie_menu_dx11 [raw-outershell.drm raw-globaldatabase.drm locals.bin output.png]");ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL level;bool debug=true;auto driver=std::getenv("ICARUS_MOVIE_WARP")?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE;HRESULT hr=D3D11CreateDevice(nullptr,driver,nullptr,D3D11_CREATE_DEVICE_DEBUG,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context);if(FAILED(hr)){debug=false;hr=D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context);}check(SUCCEEDED(hr),"DX11 device creation failed");std::cout<<"DX11 feature level="<<unsigned(level)<<" debug="<<debug<<'\n';synthetic(context.Get());
    if(argc==5){MoviePlayer player;std::string error;check(player.load(file(argv[1]),file(argv[2]),file(argv[3]),error)&&player.start(error),error);for(unsigned frame=0;frame<60;++frame)check(player.advance(1./30,error),error);Dictionary dictionary;StaticFrame frame;check(player.frame(dictionary,frame,error),error);Dx11MovieRenderer renderer;check(renderer.initialize(context.Get(),player.file(),player.boundAssets(),error),error);auto begin=std::chrono::steady_clock::now();for(unsigned i=0;i<60;++i)check(renderer.render(dictionary,frame,error),error);context->Flush();std::cout<<"CPU submission ms/frame="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()/60<<'\n';RasterImage image;check(renderer.readback(image,error),error);size_t size=0;void* encoded=tdefl_write_image_to_png_file_in_memory(image.rgba.data(),int(image.width),int(image.height),4,&size);check(encoded,"PNG encoding failed");std::ofstream output(argv[4],std::ios::binary);output.write(static_cast<const char*>(encoded),size);mz_free(encoded);check(bool(output),"PNG write failed");for(const auto& message:frame.diagnostics)std::cout<<"scene: "<<message<<'\n';}
    ComPtr<ID3D11InfoQueue> info;if(SUCCEEDED(device.As(&info))){size_t errors=0;for(UINT64 i=0;i<info->GetNumStoredMessages();++i){SIZE_T size=0;info->GetMessage(i,nullptr,&size);if(size>65536)continue;std::vector<char> data(size);auto* message=reinterpret_cast<D3D11_MESSAGE*>(data.data());if(SUCCEEDED(info->GetMessage(i,message,&size))&&(message->Severity==D3D11_MESSAGE_SEVERITY_ERROR||message->Severity==D3D11_MESSAGE_SEVERITY_CORRUPTION)){std::cerr<<message->pDescription<<'\n';++errors;}}check(errors==0,"DX11 debug-layer errors");std::cout<<"DX11 debug-layer errors=0\n";}
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
