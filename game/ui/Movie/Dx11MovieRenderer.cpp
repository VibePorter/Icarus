#define NOMINMAX
#include "Dx11MovieRenderer.h"
#include "game/video/ComPtr.h"
#ifdef _WIN32
#include <d3dcompiler.h>
#else
#include "Dx11MovieShaders.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
using icarus::video::ComPtr;
namespace icarus::movie {
namespace {
void checked(HRESULT hr,const char* operation){if(FAILED(hr))throw std::runtime_error(std::string(operation)+" (HRESULT "+std::to_string(uint32_t(hr))+")");}
#ifdef _WIN32 // elsewhere this text is already compiled in Dx11MovieShaders.h
const char shader[]=R"HLSL(
cbuffer Paint : register(b0) {
 float4 worldX,worldY,fillX,fillY,tintMul,tintAdd,solid,stage,params,imageSize;
 float4 ratios[4];float4 colors[16];
};
struct V {float4 position:SV_POSITION;float2 local:TEXCOORD0;};
V vsMain(float2 p:POSITION){V o;float2 w=float2(dot(worldX.xyz,float3(p,1)),dot(worldY.xyz,float3(p,1)));o.position=float4((w.x-stage.x)/stage.z*2-1,1-(w.y-stage.y)/stage.w*2,0,1);o.local=p;return o;}
Texture2D bitmap:register(t0);SamplerState filterState:register(s0);
float3 toLinear(float3 c){return lerp(c/12.92,pow((c+.055)/1.055,2.4),step(.04045,c));}
float3 toSrgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,0),1./2.4)-.055,step(.0031308,c));}
float4 psMain(V input):SV_TARGET {
 float4 c=solid;float2 p=float2(dot(fillX.xyz,float3(input.local,1)),dot(fillY.xyz,float3(input.local,1)));
 if(params.x==4){c=bitmap.Sample(filterState,p/imageSize.xy);if(c.a>0)c.rgb/=c.a;return c;}
 if(params.x==5){c=bitmap.Sample(filterState,p/imageSize.xy);float a=saturate(c.a*tintMul.a+tintAdd.a);float3 rgb=c.a>0?c.rgb/c.a:0;rgb=saturate(rgb*tintMul.rgb+tintAdd.rgb);if(params.y>0.5)clip(a-0.00001);return float4(rgb*a,a);}
 if(params.x==3){c=bitmap.Sample(filterState,p/imageSize.xy);if(c.a>0)c.rgb/=c.a;}
 else if(params.x==1||params.x==2){float t=params.x==1?(p.x+16384)/32768:length(p)/16384;
  if(params.y==1)t=1-abs(frac(t*.5)*2-1);else if(params.y==2)t=frac(t);else t=saturate(t);
  uint count=(uint)params.z; c=colors[0];
  [loop] for(uint j=1;j<count;j++){float hi=ratios[j/4][j%4],lo=ratios[(j-1)/4][(j-1)%4];if(t<hi){float f=hi==lo?1:saturate((t-lo)/(hi-lo));float4 a=colors[j-1],b=colors[j];if(params.w!=0){a.rgb=toLinear(a.rgb);b.rgb=toLinear(b.rgb);}c=lerp(a,b,f);if(params.w!=0)c.rgb=toSrgb(c.rgb);break;}c=colors[j];}
 }
 c=saturate(c*tintMul+tintAdd);c.rgb*=c.a;return c;
}
)HLSL";
#endif
struct Paint {
    float worldX[4]{},worldY[4]{},fillX[4]{},fillY[4]{},tintMul[4]{},tintAdd[4]{},solid[4]{},stage[4]{},params[4]{},imageSize[4]{},ratios[16]{},colors[16][4]{};
};
struct LayerTarget {
    ComPtr<ID3D11Texture2D> texture,depthTexture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> image;
    ComPtr<ID3D11DepthStencilView> depth;
};
struct State {
    ID3D11DeviceContext* context;
    ComPtr<ID3D11RenderTargetView> targets[8];ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11BlendState> blend;ComPtr<ID3D11DepthStencilState> stencil;ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
    ComPtr<ID3D11InputLayout> layout;ComPtr<ID3D11Buffer> vertex,vsConstants,psConstants;ComPtr<ID3D11ShaderResourceView> resource;ComPtr<ID3D11SamplerState> sampler;
    D3D11_PRIMITIVE_TOPOLOGY topology;UINT stride=0,offset=0,mask=0,reference=0,viewportCount=16;FLOAT factor[4]{};D3D11_VIEWPORT viewports[16]{};
    explicit State(ID3D11DeviceContext* c):context(c){ID3D11RenderTargetView* views[8]{};c->OMGetRenderTargets(8,views,depth.GetAddressOf());for(unsigned i=0;i<8;++i)targets[i].Attach(views[i]);c->OMGetBlendState(blend.GetAddressOf(),factor,&mask);c->OMGetDepthStencilState(stencil.GetAddressOf(),&reference);c->RSGetState(raster.GetAddressOf());c->RSGetViewports(&viewportCount,viewports);c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);c->IAGetInputLayout(layout.GetAddressOf());c->IAGetVertexBuffers(0,1,vertex.GetAddressOf(),&stride,&offset);c->IAGetPrimitiveTopology(&topology);c->VSGetConstantBuffers(0,1,vsConstants.GetAddressOf());c->PSGetConstantBuffers(0,1,psConstants.GetAddressOf());c->PSGetShaderResources(0,1,resource.GetAddressOf());c->PSGetSamplers(0,1,sampler.GetAddressOf());}
    ~State(){auto* c=context;ID3D11ShaderResourceView* empty=nullptr;c->PSSetShaderResources(0,1,&empty);ID3D11RenderTargetView* views[8]{};for(unsigned i=0;i<8;++i)views[i]=targets[i].Get();c->OMSetRenderTargets(8,views,depth.Get());c->OMSetBlendState(blend.Get(),factor,mask);c->OMSetDepthStencilState(stencil.Get(),reference);c->RSSetState(raster.Get());c->RSSetViewports(viewportCount,viewports);c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);c->GSSetShader(gs.Get(),nullptr,0);c->HSSetShader(hs.Get(),nullptr,0);c->DSSetShader(ds.Get(),nullptr,0);c->IASetInputLayout(layout.Get());auto* buffer=vertex.Get();c->IASetVertexBuffers(0,1,&buffer,&stride,&offset);c->IASetPrimitiveTopology(topology);buffer=vsConstants.Get();c->VSSetConstantBuffers(0,1,&buffer);buffer=psConstants.Get();c->PSSetConstantBuffers(0,1,&buffer);auto* srv=resource.Get();c->PSSetShaderResources(0,1,&srv);auto* s=sampler.Get();c->PSSetSamplers(0,1,&s);}
};
struct Part{ComPtr<ID3D11Buffer> vertices;UINT count=0;uint32_t fill=0;};
struct Mesh{uint64_t hash=0;size_t vertices=0;std::vector<Part> parts;};
uint64_t geometryHash(const Shape& shape){uint64_t hash=14695981039346656037ull;auto add=[&](uint32_t value){hash^=value;hash*=1099511628211ull;};add(uint32_t(shape.fills.size()));for(const auto& edge:shape.edges){for(auto p:{edge.start,edge.control,edge.end}){add(uint32_t(p.x));add(uint32_t(p.y));}add(edge.curved);add(edge.fillLeft);add(edge.fillRight);}add(shape.flags);return hash;}
}
struct Dx11MovieRenderer::Impl {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> texture,depthTexture,presentation;ComPtr<ID3D11RenderTargetView> target,presentationTarget;ComPtr<ID3D11ShaderResourceView> image,presentationImage;ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11InputLayout> layout;ComPtr<ID3D11Buffer> constants,screenQuad;
    ComPtr<ID3D11RasterizerState> raster;ComPtr<ID3D11BlendState> normal,additive,mask;ComPtr<ID3D11DepthStencilState> stencil[3];ComPtr<ID3D11SamplerState> samplers[4];
    ComPtr<ID3D11ShaderResourceView> video;std::map<uint16_t,ComPtr<ID3D11ShaderResourceView>> images;std::map<uint16_t,std::pair<unsigned,unsigned>> sizes;std::map<uint16_t,Mesh> meshes;std::vector<LayerTarget> layers;
    std::array<int32_t,4> bounds{};size_t cachedVertices=0;
    ComPtr<ID3D11Buffer> vertexBuffer(const std::vector<std::array<float,2>>& vertices){ComPtr<ID3D11Buffer> buffer;D3D11_BUFFER_DESC desc{};desc.ByteWidth=UINT(vertices.size()*sizeof(vertices[0]));desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;D3D11_SUBRESOURCE_DATA data{vertices.data(),0,0};checked(device->CreateBuffer(&desc,&data,&buffer),"movie vertex buffer");return buffer;}
    LayerTarget& layer(size_t index){
        if(index>=16)throw std::runtime_error("GPU layer depth budget");
        while(layers.size()<=index){LayerTarget item;D3D11_TEXTURE2D_DESC desc{};desc.Width=1280;desc.Height=720;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;checked(device->CreateTexture2D(&desc,nullptr,&item.texture),"movie layer texture");checked(device->CreateRenderTargetView(item.texture.Get(),nullptr,&item.target),"movie layer target");checked(device->CreateShaderResourceView(item.texture.Get(),nullptr,&item.image),"movie layer image");desc.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;checked(device->CreateTexture2D(&desc,nullptr,&item.depthTexture),"movie layer stencil texture");checked(device->CreateDepthStencilView(item.depthTexture.Get(),nullptr,&item.depth),"movie layer stencil view");layers.push_back(std::move(item));}
        return layers[index];
    }
    Mesh& mesh(const Shape& shape){uint64_t hash=geometryHash(shape);auto& cached=meshes[shape.id];if(cached.hash==hash)return cached;cachedVertices-=cached.vertices;cached={};ShapeMesh source;std::string error;TessellationLimits limits;limits.curveTolerance=2.5;if(!tessellate(shape,source,error,limits))throw std::runtime_error(error);
        for(const auto& fill:source.fills){std::vector<std::array<float,2>> vertices;for(auto triangle:fill.triangles)for(auto vertex:triangle)vertices.push_back({float(vertex.x),float(vertex.y)});if(vertices.empty())continue;if(vertices.size()>2000000-cachedVertices)throw std::runtime_error("GPU movie mesh vertex budget");Part part;part.fill=fill.fill;part.count=UINT(vertices.size());part.vertices=vertexBuffer(vertices);cachedVertices+=vertices.size();cached.vertices+=vertices.size();cached.parts.push_back(std::move(part));}cached.hash=hash;return cached;}
    Paint paint(const DrawCommand& command,const Fill& fill,bool ink){Paint p;const auto& m=command.world;p.worldX[0]=float(m.a);p.worldX[1]=float(m.c);p.worldX[2]=float(m.x);p.worldY[0]=float(m.b);p.worldY[1]=float(m.d);p.worldY[2]=float(m.y);p.stage[0]=float(bounds[0]);p.stage[1]=float(bounds[2]);p.stage[2]=float(double(bounds[1])-bounds[0]);p.stage[3]=float(double(bounds[3])-bounds[2]);
        for(unsigned i=0;i<4;++i){p.tintMul[i]=ink?1.f:float(command.color.multiply[i]);p.tintAdd[i]=ink?0.f:float(command.color.add[i]/255);}
        if(ink){for(auto& channel:p.solid)channel=1;return p;}p.solid[0]=fill.color.r/255.f;p.solid[1]=fill.color.g/255.f;p.solid[2]=fill.color.b/255.f;p.solid[3]=fill.color.a/255.f;
        if(fill.type==0)return p;const auto& f=fill.matrix;double determinant=f.a*f.d-f.b*f.c;if(!std::isfinite(determinant)||std::abs(determinant)<1e-20)throw std::runtime_error("singular GPU fill matrix");p.fillX[0]=float(f.d/determinant);p.fillX[1]=float(-f.c/determinant);p.fillX[2]=float((f.c*f.y-f.d*f.x)/determinant);p.fillY[0]=float(-f.b/determinant);p.fillY[1]=float(f.a/determinant);p.fillY[2]=float((f.b*f.x-f.a*f.y)/determinant);
        if(fill.type>=0x40&&fill.type<=0x43){p.params[0]=3;auto size=sizes.find(fill.bitmap);if(size==sizes.end())throw std::runtime_error("GPU bitmap binding missing");p.imageSize[0]=float(size->second.first);p.imageSize[1]=float(size->second.second);}
        else if(fill.type==0x10||fill.type==0x12){if(fill.stops.empty()||fill.stops.size()>16)throw std::runtime_error("GPU gradient stops");p.params[0]=fill.type==0x10?1.f:2.f;p.params[1]=float(fill.spread);p.params[2]=float(fill.stops.size());p.params[3]=float(fill.interpolation);for(size_t i=0;i<fill.stops.size();++i){const auto& stop=fill.stops[i];p.ratios[i]=stop.ratio/255.f;p.colors[i][0]=stop.color.r/255.f;p.colors[i][1]=stop.color.g/255.f;p.colors[i][2]=stop.color.b/255.f;p.colors[i][3]=stop.color.a/255.f;}}
        else throw std::runtime_error("unsupported GPU fill: "+std::to_string(fill.type));return p;
    }
    void draw(ID3D11Buffer* vertices,UINT count,Paint& paint){context->UpdateSubresource(constants.Get(),0,nullptr,&paint,0,0);UINT stride=8,offset=0;context->IASetVertexBuffers(0,1,&vertices,&stride,&offset);context->Draw(count,0);}
};
Dx11MovieRenderer::Dx11MovieRenderer()=default;Dx11MovieRenderer::~Dx11MovieRenderer()=default;
bool Dx11MovieRenderer::initialize(ID3D11DeviceContext* context,const MovieFile& movie,const RasterAssets& assets,std::string& error){
    error.clear();try{auto next=std::make_unique<Impl>();auto& r=*next;r.context=context;context->GetDevice(&r.device);r.bounds=movie.bounds;
#ifdef _WIN32
        ComPtr<ID3DBlob> vs,ps,messages;
        HRESULT hr=D3DCompile(shader,sizeof(shader),"Icarus movie",nullptr,nullptr,"vsMain","vs_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vs,&messages);if(FAILED(hr))throw std::runtime_error(messages?std::string(static_cast<const char*>(messages->GetBufferPointer()),messages->GetBufferSize()):"movie vertex shader compilation failed");messages.Reset();hr=D3DCompile(shader,sizeof(shader),"Icarus movie",nullptr,nullptr,"psMain","ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&ps,&messages);if(FAILED(hr))throw std::runtime_error(messages?std::string(static_cast<const char*>(messages->GetBufferPointer()),messages->GetBufferSize()):"movie pixel shader compilation failed");
        const void* vsCode=vs->GetBufferPointer();const void* psCode=ps->GetBufferPointer();const size_t vsSize=vs->GetBufferSize(),psSize=ps->GetBufferSize();
#else
        const void* vsCode=movieVertexShader;const void* psCode=moviePixelShader;const size_t vsSize=sizeof(movieVertexShader),psSize=sizeof(moviePixelShader);
#endif
        checked(r.device->CreateVertexShader(vsCode,vsSize,nullptr,&r.vs),"movie vertex shader");checked(r.device->CreatePixelShader(psCode,psSize,nullptr,&r.ps),"movie pixel shader");D3D11_INPUT_ELEMENT_DESC element{"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};checked(r.device->CreateInputLayout(&element,1,vsCode,vsSize,&r.layout),"movie vertex layout");D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(Paint);cb.Usage=D3D11_USAGE_DEFAULT;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;checked(r.device->CreateBuffer(&cb,nullptr,&r.constants),"movie constant buffer");
        D3D11_TEXTURE2D_DESC desc{};desc.Width=1280;desc.Height=720;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;checked(r.device->CreateTexture2D(&desc,nullptr,&r.texture),"movie target");checked(r.device->CreateRenderTargetView(r.texture.Get(),nullptr,&r.target),"movie target view");checked(r.device->CreateShaderResourceView(r.texture.Get(),nullptr,&r.image),"movie image view");desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;checked(r.device->CreateTexture2D(&desc,nullptr,&r.presentation),"movie presentation");checked(r.device->CreateRenderTargetView(r.presentation.Get(),nullptr,&r.presentationTarget),"movie presentation target");checked(r.device->CreateShaderResourceView(r.presentation.Get(),nullptr,&r.presentationImage),"movie presentation view");desc.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;checked(r.device->CreateTexture2D(&desc,nullptr,&r.depthTexture),"movie stencil texture");checked(r.device->CreateDepthStencilView(r.depthTexture.Get(),nullptr,&r.depth),"movie stencil view");
        D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;checked(r.device->CreateRasterizerState(&raster,&r.raster),"movie raster state");
        D3D11_BLEND_DESC blend{};auto& b=blend.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_ONE;b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOp=D3D11_BLEND_OP_ADD;b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D11_BLEND_OP_ADD;b.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;checked(r.device->CreateBlendState(&blend,&r.normal),"movie blend state");b.DestBlend=D3D11_BLEND_ONE;checked(r.device->CreateBlendState(&blend,&r.additive),"movie additive blend state");b.RenderTargetWriteMask=0;checked(r.device->CreateBlendState(&blend,&r.mask),"movie mask blend state");
        for(unsigned i=0;i<3;++i){D3D11_DEPTH_STENCIL_DESC state{};state.DepthEnable=FALSE;state.StencilEnable=TRUE;state.StencilReadMask=state.StencilWriteMask=255;state.FrontFace.StencilFunc=D3D11_COMPARISON_EQUAL;state.FrontFace.StencilFailOp=state.FrontFace.StencilDepthFailOp=D3D11_STENCIL_OP_KEEP;state.FrontFace.StencilPassOp=i==0?D3D11_STENCIL_OP_KEEP:i==1?D3D11_STENCIL_OP_INCR_SAT:D3D11_STENCIL_OP_DECR_SAT;state.BackFace=state.FrontFace;checked(r.device->CreateDepthStencilState(&state,&r.stencil[i]),"movie stencil state");}
        for(unsigned i=0;i<4;++i){D3D11_SAMPLER_DESC sampler{};sampler.Filter=i<2?D3D11_FILTER_MIN_MAG_MIP_LINEAR:D3D11_FILTER_MIN_MAG_MIP_POINT;sampler.AddressU=sampler.AddressV=sampler.AddressW=i%2==0?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;sampler.MaxLOD=D3D11_FLOAT32_MAX;checked(r.device->CreateSamplerState(&sampler,&r.samplers[i]),"movie bitmap sampler");}
        for(const auto& item:assets.images){auto pixels=item.second.rgba;for(size_t i=0;i<pixels.size();i+=4)for(unsigned c=0;c<3;++c)pixels[i+c]=uint8_t((unsigned(pixels[i+c])*pixels[i+3]+127)/255);desc.Width=item.second.width;desc.Height=item.second.height;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;D3D11_SUBRESOURCE_DATA data{pixels.data(),desc.Width*4,0};ComPtr<ID3D11Texture2D> texture;ComPtr<ID3D11ShaderResourceView> view;checked(r.device->CreateTexture2D(&desc,&data,&texture),"movie bitmap texture");checked(r.device->CreateShaderResourceView(texture.Get(),nullptr,&view),"movie bitmap view");r.images.emplace(item.first,std::move(view));}r.sizes=assets.logicalSizes;
        float left=float(movie.bounds[0]),right=float(movie.bounds[1]),top=float(movie.bounds[2]),bottom=float(movie.bounds[3]);r.screenQuad=r.vertexBuffer({{left,top},{right,top},{right,bottom},{left,top},{right,bottom},{left,bottom}});impl=std::move(next);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool Dx11MovieRenderer::render(const Dictionary& dictionary,const StaticFrame& frame,std::string& error){
    error.clear();if(!impl){error="GPU movie renderer not initialized";return false;}auto& r=*impl;try{
        struct OpenLayer {ComPtr<ID3D11RenderTargetView> target;ComPtr<ID3D11DepthStencilView> depth;unsigned stencilLevel=0;bool ink=false;ColorTransform color;};
        State restore(r.context.Get());auto* context=r.context.Get();ID3D11ShaderResourceView* empty=nullptr;context->PSSetShaderResources(0,1,&empty);
        ComPtr<ID3D11RenderTargetView> currentTarget=r.target;ComPtr<ID3D11DepthStencilView> currentDepth=r.depth;auto* target=currentTarget.Get();context->OMSetRenderTargets(1,&target,currentDepth.Get());FLOAT clear[4]{};context->ClearRenderTargetView(target,clear);context->ClearDepthStencilView(currentDepth.Get(),D3D11_CLEAR_STENCIL,1,0);
        D3D11_VIEWPORT viewport{0,0,1280,720,0,1};context->RSSetViewports(1,&viewport);context->RSSetState(r.raster.Get());context->VSSetShader(r.vs.Get(),nullptr,0);context->PSSetShader(r.ps.Get(),nullptr,0);context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);context->IASetInputLayout(r.layout.Get());context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);auto* cb=r.constants.Get();context->VSSetConstantBuffers(0,1,&cb);context->PSSetConstantBuffers(0,1,&cb);
        unsigned level=0;bool ink=false;std::vector<OpenLayer> groups;
        for(const auto& command:frame.commands){
            if(command.kind==DrawCommand::BeginLayer){
                if(groups.size()>=16)throw std::runtime_error("GPU layer depth budget");groups.push_back({currentTarget,currentDepth,level,ink,command.color});auto& isolated=r.layer(groups.size()-1);
                context->PSSetShaderResources(0,1,&empty);currentTarget=isolated.target;currentDepth=isolated.depth;target=currentTarget.Get();context->OMSetRenderTargets(1,&target,currentDepth.Get());context->ClearRenderTargetView(target,clear);context->ClearDepthStencilView(currentDepth.Get(),D3D11_CLEAR_STENCIL,1,0);level=0;ink=false;continue;
            }
            if(command.kind==DrawCommand::EndLayer){
                if(groups.empty())throw std::runtime_error("GPU isolated layer pop imbalance");auto group=groups.back();groups.pop_back();auto& isolated=r.layer(groups.size());currentTarget=group.target;currentDepth=group.depth;target=currentTarget.Get();context->OMSetRenderTargets(1,&target,currentDepth.Get());level=group.stencilLevel;ink=group.ink;
                context->OMSetDepthStencilState(r.stencil[ink?1:0].Get(),level);context->OMSetBlendState(ink?r.mask.Get():r.normal.Get(),nullptr,~0u);
                DrawCommand full{};full.color=group.color;Fill fill;auto paint=r.paint(full,fill,false);paint.params[0]=5;paint.params[1]=ink?1.f:0.f;paint.fillX[0]=paint.fillY[1]=1;paint.fillX[2]=-float(r.bounds[0]);paint.fillY[2]=-float(r.bounds[2]);paint.imageSize[0]=paint.stage[2];paint.imageSize[1]=paint.stage[3];auto* source=isolated.image.Get();context->PSSetShaderResources(0,1,&source);auto* sampler=r.samplers[1].Get();context->PSSetSamplers(0,1,&sampler);r.draw(r.screenQuad.Get(),6,paint);continue;
            }
            if(command.kind==DrawCommand::BeginMask){if(ink||level>=64)throw std::runtime_error("GPU nested mask construction unsupported");ink=true;continue;}
            if(command.kind==DrawCommand::MaskContent){if(!ink)throw std::runtime_error("GPU mask content imbalance");ink=false;++level;continue;}
            if(command.kind==DrawCommand::EndMask){if(ink||!level)throw std::runtime_error("GPU mask pop imbalance");context->OMSetDepthStencilState(r.stencil[2].Get(),level);context->OMSetBlendState(r.mask.Get(),nullptr,~0u);DrawCommand full{};Fill fill;auto paint=r.paint(full,fill,true);r.draw(r.screenQuad.Get(),6,paint);--level;continue;}
            if(command.kind!=DrawCommand::ShapeDraw)continue;auto found=dictionary.shapes.find(command.object.character);if(found==dictionary.shapes.end())throw std::runtime_error("GPU shape missing");auto& mesh=r.mesh(found->second);context->OMSetDepthStencilState(r.stencil[ink?1:0].Get(),level);uint8_t blend=command.object.blend;if(blend==2)throw std::runtime_error("layer blend missing isolated boundaries");if(blend>1&&blend!=8)throw std::runtime_error("GPU blend mode unsupported: "+std::to_string(blend));context->OMSetBlendState(ink?r.mask.Get():blend==8?r.additive.Get():r.normal.Get(),nullptr,~0u);
            for(const auto& part:mesh.parts){const auto& fill=found->second.fills.at(part.fill-1);auto paint=r.paint(command,fill,ink);ID3D11ShaderResourceView* texture=nullptr;unsigned sampler=1;if(fill.type>=0x40&&fill.type<=0x43&&!ink){const bool video=dictionary.videos.count(fill.bitmap)!=0;if(video&&!r.video)continue;texture=video?r.video.Get():r.images.at(fill.bitmap).Get();sampler=fill.type-0x40;}context->PSSetShaderResources(0,1,&texture);auto* state=r.samplers[sampler].Get();context->PSSetSamplers(0,1,&state);r.draw(part.vertices.Get(),part.count,paint);}
        }
        if(ink||level||!groups.empty())throw std::runtime_error("GPU mask/layer stack not closed");
        // Presentation/readback use straight alpha; the offscreen compositing
        // target is premultiplied and must not be multiplied twice by ImGui.
        auto* presentation=r.presentationTarget.Get();context->PSSetShaderResources(0,1,&empty);context->OMSetRenderTargets(1,&presentation,nullptr);context->OMSetDepthStencilState(nullptr,0);context->OMSetBlendState(nullptr,nullptr,~0u);DrawCommand full{};Fill fill;auto paint=r.paint(full,fill,true);paint.params[0]=4;paint.fillX[0]=paint.fillY[1]=1;paint.fillX[2]=-float(r.bounds[0]);paint.fillY[2]=-float(r.bounds[2]);paint.imageSize[0]=paint.stage[2];paint.imageSize[1]=paint.stage[3];auto* source=r.image.Get();context->PSSetShaderResources(0,1,&source);auto* sampler=r.samplers[1].Get();context->PSSetSamplers(0,1,&sampler);r.draw(r.screenQuad.Get(),6,paint);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
void Dx11MovieRenderer::setVideo(ID3D11ShaderResourceView* view){if(impl)impl->video=view;}
ID3D11ShaderResourceView* Dx11MovieRenderer::image()const{return impl?impl->presentationImage.Get():nullptr;}
bool Dx11MovieRenderer::readback(RasterImage& output,std::string& error){
    error.clear();if(!impl){error="GPU movie renderer not initialized";return false;}auto& r=*impl;try{D3D11_TEXTURE2D_DESC desc;r.presentation->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ComPtr<ID3D11Texture2D> staging;checked(r.device->CreateTexture2D(&desc,nullptr,&staging),"movie readback texture");r.context->CopyResource(staging.Get(),r.presentation.Get());D3D11_MAPPED_SUBRESOURCE mapped{};checked(r.context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped),"movie readback map");RasterImage result;result.width=desc.Width;result.height=desc.Height;result.rgba.resize(size_t(desc.Width)*desc.Height*4);for(unsigned y=0;y<desc.Height;++y)std::memcpy(result.rgba.data()+size_t(y)*desc.Width*4,static_cast<const char*>(mapped.pData)+size_t(y)*mapped.RowPitch,size_t(desc.Width)*4);r.context->Unmap(staging.Get(),0);output=std::move(result);return true;}catch(const std::exception& e){error=e.what();return false;}
}
}
