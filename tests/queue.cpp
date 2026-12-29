#include "cdcFile/HackFileSystem.h"
#include "cdcResource/GenericSection.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/DRMIndex.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <windows.h>
#undef FindResource

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

char pathPrefix[36]{};
namespace cdc {
// Supply the filesystem, handler registry and game callback normally set up at startup.
HackFileSystem disk;
GenericSection generic;
DTPDataSection dtp;
ResolveSection* g_resolveSections[16] = {&generic, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &dtp};
char* FSHelper_ReadFile(const char*) { return nullptr; } // optional name list
FileSystem* getDefaultFileSystem() { return &disk; }
void objectLoadCallback(void*, void*, void*, ResolveObject*) {}
}
using namespace cdc;

static int completed, cancelled;
static void done(void* data, void*, void*, ResolveObject* object) {
    CHECK(isLoaded(object) && data && !std::memcmp(data, "DATA", 4));
    ++completed;
}
static void cancel(ObjectTracker*, ResolveObject*) { ++cancelled; }

static std::string path(const char* name) {
    return std::string(pathPrefix) + name + ".drm";
}
static ResolveObject* load(const char* name) {
    return ResolveObject::create(path(name).c_str(), done, nullptr, nullptr, nullptr,
                                 cancel, nullptr, 0, FileRequest::NORMAL);
}
static ResolveObject* findObject(const char* name) {
    return ResolveObject::find(path(name).c_str());
}
static void writeFile(const char* name, std::initializer_list<const char*> dependencies = {}) {
    std::vector<char> bytes(52);
    for (auto dep : dependencies)
        bytes.insert(bytes.end(), dep, dep + std::strlen(dep) + 1);
    bytes[4] = char(bytes.size() - 52);
    bytes[24] = 1;
    bytes[32] = 4;
    bytes[44] = name[0];
    bytes.resize((bytes.size()+15) & ~size_t(15));
    bytes.insert(bytes.end(), {'D','A','T','A'});
    FILE* f = std::fopen(path(name).c_str(), "wb");
    CHECK(f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    CHECK(std::fclose(f) == 0);
}

// Two generic sections. The first holds a counted ID list followed by
// local, cross-section, wrapped and null pointer fields. Encode by byte
// offset to avoid using the engine's native layout to build the fixture.
static void writeLinked(const char* name, unsigned count, char marker, unsigned type = 0) {
    std::vector<unsigned char> bytes(168);
    auto put = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) bytes[at+i] = static_cast<unsigned char>(v >> (8*i));
    };
    put(24, 2);
    put(32, 32); put(40, 48 << 8); put(44, 41);
    put(52, 8); put(56, type); put(64, 42);
    put(80, 1); put(84, 1); put(88, 1); put(96, 2);
    put(100, 12); put(104, 28);
    put(108, (4 << 14) | 1); put(112, 3 << 6);
    put(116, (type << 25) | 1); put(120, (type << 25) | 5); put(124, (type << 25) | 6);
    put(128, count); put(132, 42); put(136, 123);
    put(148, 42); put(152, 999);
    put(156, 0xabcdef01);
    bytes[163] = marker;
    FILE* f = std::fopen(path(name).c_str(), "wb");
    CHECK(f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    CHECK(std::fclose(f) == 0);
}

static ResolveObject* linked(const char* name, unsigned count, char marker, unsigned type = 0) {
    writeLinked(name, count, marker, type);
    auto* owner = ResolveObject::create(path(name).c_str(), nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, 0, FileRequest::NORMAL);
    CHECK(!owner->pointerAt(0, 12));
    disk.processAll();
    CHECK(isLoaded(owner));
    return owner;
}

static void checkLinked(ResolveObject* owner, uint32_t handle, char marker) {
    const auto* root = static_cast<const char*>(owner->getRootWrapped());
    const auto* target = static_cast<const char*>(generic.GetBasePointer(handle));
    CHECK(root && target && target[3] == marker);
    std::vector<uint32_t> ids;
    CHECK(owner->readRootIds(ids) && ids.size() == 2 && ids[0] == handle && ids[1] == 123);
    CHECK(!owner->pointerAt(0,4) && !owner->pointerAt(0,8));
    CHECK(owner->pointerAt(0,12) == uintptr_t(root+28));
    CHECK(owner->pointerAt(0,16) == uintptr_t(target+3));
    CHECK(owner->pointerAt(0,20) == uintptr_t(target));
    CHECK(owner->pointerAt(0,24) == uintptr_t(0));
    CHECK(!owner->pointerAt(0,32) && !owner->pointerAt(UINT32_MAX,0));
    uint32_t raw[8];
    std::memcpy(raw, root, sizeof raw);
    CHECK(raw[7] == 0xabcdef01);
#ifdef ICARUS_NATIVE_RESOURCES
    CHECK(raw[1] == 42 && raw[3] == 0 && raw[4] == 0 && raw[5] == 42 && raw[6] == 999);
#else
    CHECK(raw[1] == handle && raw[4] == uintptr_t(target+3));
#endif
}

static void exerciseLinked() {
    auto* first = linked("one", 2, 'A');
    const auto h1 = generic.FindResource(42);
    auto* second = linked("two", 2, 'B');
    const auto h2 = generic.FindResource(42);
    CHECK(h1 != h2);
    checkLinked(first, h1, 'A');
    checkLinked(second, h2, 'B');
    second->Release();
    CHECK(!generic.GetBasePointer(h2) && generic.FindResource(42) == h1);
    checkLinked(first, h1, 'A');
    second = linked("two", 2, 'C');
    const auto h3 = generic.FindResource(42);
    first->Release();
    CHECK(h3 != h2 && !generic.GetBasePointer(h1));
    checkLinked(second, h3, 'C');
    second->Release();
    CHECK(generic.FindResource(42) == UINT32_MAX);
    for (auto count : {3u, UINT32_MAX}) {
        auto* invalid = linked("one", count, 'D');
        std::vector<uint32_t> ids{456};
        CHECK(!invalid->readRootIds(ids) && ids.size() == 1 && ids[0] == 456);
        invalid->Release();
    }
    CHECK(DeleteFileA(path("one").c_str()) && DeleteFileA(path("two").c_str()));
}

int main() {
    std::snprintf(pathPrefix, sizeof pathPrefix, "ic-queue-%lu", GetCurrentProcessId());
    CHECK(CreateDirectoryA(pathPrefix, nullptr));
    std::strcat(pathPrefix, "\\");
    exerciseLinked();
    writeFile("a");
    writeFile("b");
    writeFile("parent", {"a","b"});

    // Cancel a queued request, then reuse the same path before the queue drains.
    auto* a = load("a");
    CHECK(a->Release() == 0 && !findObject("a") && cancelled == 1);
    a = load("a");
    disk.processAll();
    CHECK(isLoaded(a) && completed == 1 && cancelled == 1);
    CHECK(load("a") == a && a->Release() == 1);
    a->Release();

    // A short read must fail, detach the cache entry and permit recovery.
    auto* bad = load("a");
    bad->fileRequest->setReadAmount(69);
    disk.processAll();
    CHECK(bad->failed && !bad->fileRequest && !isLoaded(bad) && !findObject("a"));
    CHECK(cancelled == 2 && completed == 1);
    a = load("a");
    bad->Release();
    CHECK(findObject("a") == a);
    disk.processAll();
    CHECK(isLoaded(a));
    a->Release();

    auto* parent = load("parent");
    disk.processRequest();
    CHECK(!isLoaded(parent) && parent->numPendingDependencies == 2);
    disk.processRequest();
    CHECK(parent->numPendingDependencies == 1 && !parent->fileRequest);
    disk.processRequest();
    CHECK(parent->numPendingDependencies == 0 && parent->fileRequest);
    disk.processAll();
    CHECK(isLoaded(parent) && findObject("a")->m_ref == 1 && findObject("b")->m_ref == 1);
    parent->Release();
    CHECK(!findObject("a") && !findObject("b"));

    // Keep a child alive when the waiting parent goes away.
    parent = load("parent");
    disk.processRequest();
    a = load("a");
    parent->Release();
    CHECK(!a->dependants.head);
    disk.processAll();
    CHECK(isLoaded(a) && !findObject("parent") && !findObject("b"));
    a->Release();

    parent = load("parent");
    disk.processRequest();
    findObject("a")->fileRequest->setReadAmount(69);
    disk.processAll();
    CHECK(parent->failed && !findObject("parent") && !findObject("a"));
    parent->Release();
    CHECK(!findObject("b"));

    writeFile("cycle", {"other"});
    writeFile("other", {"cycle"});
    auto* cycle = load("cycle");
    disk.processAll();
    CHECK(cycle->failed && !findObject("cycle") && !findObject("other"));
    cycle->Release();

    auto* missing = load("missing");
    CHECK(missing->failed && !findObject("missing"));
    missing->Release();
    writeFile("missing");
    missing = load("missing");
    disk.processAll();
    CHECK(isLoaded(missing));
    missing->Release();
    // Losing the parent file between the initial read and retry must not
    // retain its successfully loaded children or schedule another request.
    parent = load("parent");
    disk.processRequest();
    CHECK(DeleteFileA(path("parent").c_str()));
    disk.processAll();
    CHECK(parent->failed && !findObject("a") && !findObject("b"));
    parent->Release();

    writeFile("parent");
    parent = load("parent");
    parent->fileRequest->setReadAmount(12); // successful I/O, invalid DRM
    disk.processAll();
    CHECK(parent->failed && !findObject("parent"));
    parent->Release();

    const auto releaseOnLoad = [](void* data, void*, void*, ResolveObject* object) {
        CHECK(data && isLoaded(object));
        object->Release();
    };
    ResolveObject::create(path("a").c_str(), releaseOnLoad, nullptr, nullptr, nullptr,
                          nullptr, nullptr, 0, FileRequest::NORMAL);
    disk.processAll();
    CHECK(!findObject("a"));
    CHECK(!disk.hasRequests() && drmIndex.loadedSections.empty() && drmIndex.sectionHeaders.empty());
    for (auto name : {"a","b","parent","cycle","other","missing"})
        CHECK(DeleteFileA(path(name).c_str()));
    pathPrefix[std::strlen(pathPrefix)-1] = 0;
    CHECK(RemoveDirectoryA(pathPrefix));
}
