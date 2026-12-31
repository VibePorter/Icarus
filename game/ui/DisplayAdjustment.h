#pragma once
#include <memory>
#include <string>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;

namespace icarus::ui {

// Applies the saved Options brightness/contrast values to the final DX11 image.
// The neutral values leave the backbuffer untouched. Call on the render thread,
// after the engine's draw lists and before Present. No game resource is retained.
class DisplayAdjustment {
public:
    DisplayAdjustment();
    ~DisplayAdjustment();
    DisplayAdjustment(const DisplayAdjustment&) = delete;
    DisplayAdjustment& operator=(const DisplayAdjustment&) = delete;
    bool apply(ID3D11Device* device, ID3D11DeviceContext* context,
               ID3D11Texture2D* backbuffer, double brightness, double contrast,
               std::string& error);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}
