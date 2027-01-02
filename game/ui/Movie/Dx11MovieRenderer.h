#pragma once
#include "Player.h"
#include <d3d11.h>
#include <memory>
namespace icarus::movie {
// DX11 boundary, for Windows and DXMT. The interpreter, scene and geometry stay portable.
class Dx11MovieRenderer {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    Dx11MovieRenderer();~Dx11MovieRenderer();
    bool initialize(ID3D11DeviceContext*,const MovieFile&,const RasterAssets&,std::string& error);
    bool render(const Dictionary&,const StaticFrame&,std::string& error);
    void setVideo(ID3D11ShaderResourceView*); // what the videos of the movie show, until the next call. Null for nothing
    bool readback(RasterImage&,std::string& error);
    ID3D11ShaderResourceView* image()const;
};
}
