#pragma once
// The Direct3D headers for other systems come without WRL
#ifdef _WIN32
#include <wrl/client.h>
namespace icarus::video { using Microsoft::WRL::ComPtr; }
#else
#include <memory>
namespace icarus::video {
// The part of Microsoft::WRL::ComPtr that the video player and the menu renderer use
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr& other) { *this = other.pointer; }
    ComPtr(ComPtr&& other) noexcept : pointer(other.pointer) { other.pointer = nullptr; }
    ComPtr& operator=(const ComPtr& other) { return *this = other.pointer; }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != std::addressof(other)) { Attach(other.pointer); other.pointer = nullptr; }
        return *this;
    }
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
    void Attach(T* other) { Reset(); pointer = other; } // takes it over
    T* Get() const { return pointer; }
    T* operator->() const { return pointer; }
    T** operator&() { Reset(); return &pointer; } // to receive a new one
    T** GetAddressOf() { return &pointer; }
    explicit operator bool() const { return pointer != nullptr; }
private:
    T* pointer = nullptr;
};
}
#endif
