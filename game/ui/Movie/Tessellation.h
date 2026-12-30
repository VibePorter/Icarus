#pragma once
#include "DisplayList.h"

namespace icarus::movie {
struct Vertex { double x=0,y=0; };
struct Contour { std::vector<Vertex> points; };
struct FillMesh {
    uint32_t fill=0; // 1-based shape fill index.
    std::vector<Contour> contours;
    std::vector<std::array<Vertex,3>> triangles;
};
struct ShapeMesh { std::vector<FillMesh> fills; };
struct TessellationLimits {
    double curveTolerance=5; // Local twips; caller must adjust for screen scale.
    unsigned curveDepth=16;
    size_t maxSegments=20000, maxTriangles=200000, maxWork=10000000;
};
// Reverses left-fill edges, joins exact endpoints, adaptively flattens quadratic
// curves, and scan-converts directed contours to triangles. Holes, either winding
// rule and self intersections are supported. Output is unchanged on failure.
bool tessellate(const Shape&,ShapeMesh&,std::string& error,TessellationLimits limits={});
}
