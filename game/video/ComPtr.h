#pragma once
// The Direct3D headers for other systems come without WRL
#ifdef _WIN32
#include <wrl/client.h>
namespace icarus::video { using Microsoft::WRL::ComPtr; }
#else
namespace icarus::video {
// The part of Microsoft::WRL::ComPtr that the video player uses
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { Reset(); }
    ComPtr& operator=(T* other) { // shares it
        if (other) other->AddRef();
        Reset();
        pointer = other;
        return *this;
    }
    void Reset() {
        if (T* old = pointer) { pointer = nullptr; old->Release(); }
    }
    T* Get() const { return pointer; }
    T* operator->() const { return pointer; }
    T** operator&() { Reset(); return &pointer; } // to receive a new one
    explicit operator bool() const { return pointer != nullptr; }
private:
    T* pointer = nullptr;
};
}
#endif
