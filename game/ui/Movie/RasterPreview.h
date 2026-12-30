#pragma once
#include "Tessellation.h"
#include "Assets.h"

namespace icarus::movie {
struct RasterImage {
    unsigned width=0,height=0;
    std::vector<uint8_t> rgba;
    std::vector<std::string> diagnostics;
    size_t triangles=0,shapeDraws=0;
};
struct RasterLimits {
    size_t maxPixels=4000000,maxWork=200000000,maxTriangles=1000000,maxMaskBytes=32000000,maxLayerBytes=64000000;
    size_t maxMeshVertices=2000000;
};
struct RasterAssets {
    std::map<uint16_t,TexturePixels> images;
    std::map<uint16_t,std::pair<unsigned,unsigned>> logicalSizes;
};
// CPU reference preview: transparent background, solid/linear/radial gradient
// fills, nested binary masks and source-over alpha. Unsupported paint/effects
// are diagnosed; text and images are not fabricated. No window/GPU dependency.
bool rasterPreview(const MovieFile&,const Dictionary&,const StaticFrame&,unsigned width,unsigned height,
                   RasterImage&,std::string& error,RasterLimits limits={},const RasterAssets* assets=nullptr);
}
