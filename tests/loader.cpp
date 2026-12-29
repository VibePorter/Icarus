#include "cdcFile/ArchiveCrc.h"
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileUserBufferReceiver.h"
#include "cdcFile/HackFileSystem.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <windows.h>

uint32_t pathCrc32(const char*);
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d failed: %s\n", __LINE__, #expr); return 1; } } while (0)

struct Fixture {
    std::string dir;
    std::string first, second;
    ~Fixture() {
        if (dir.empty()) return;
        DeleteFileA(first.c_str());
        DeleteFileA(second.c_str());
        RemoveDirectoryA(dir.c_str());
    }
    bool create() {
        char root[MAX_PATH];
        const DWORD length = GetTempPathA(MAX_PATH, root);
        if (!length || length >= MAX_PATH) return false;
        auto name = std::string(root) + "icarus.test." + std::to_string(GetCurrentProcessId());
        if (!CreateDirectoryA(name.c_str(), nullptr)) return false;
        dir = name;
        first = dir + "\\test.000";
        second = dir + "\\test.001";
        return true;
    }
    static bool write(const std::string& path, const void* data, size_t length) {
        FILE* file = std::fopen(path.c_str(), "wb");
        if (!file) return false;
        const bool ok = std::fwrite(data, 1, length, file) == length;
        return std::fclose(file) == 0 && ok;
    }
};

int main() {
    for (size_t length : {0, 1, 255, 256, 4096}) {
        std::string upper(length, 'Z'), lower(length, 'z');
        CHECK(pathCrc32(upper.c_str()) == icarus::referenceCrc(lower.data(), length));
        CHECK(upper == std::string(length, 'Z'));
    }
    Fixture files;
    CHECK(files.create());
    cdc::HackFileSystem disk;
    ArchiveFileSystem archive(&disk);
    const char* path = files.first.c_str();
    const auto key = pathCrc32("folder/Test.bin");
    struct Index {
        icarus::ArchiveHeader header;
        uint32_t keys[2];
        BigfileEntry records[2];
    } index{{2048, "pc", 2}, {key, key}, {{1,1,1,0},{4,1,2,0}}};
    static_assert(sizeof(Index) == 112);
    auto load = [&](size_t bytes) {
        if (!Fixture::write(files.first, &index, bytes)) std::abort();
        return archive.readIndex(path, 0);
    };
    CHECK(!archive.readIndex(path, 0));
    CHECK(!load(sizeof index)); // missing second part
    CHECK(Fixture::write(files.second, "DATA", 4));
    CHECK(!load(71));
    {
        ArchiveFileSystem empty(&disk);
        index.header.fileCount = 0;
        CHECK(Fixture::write(files.first, &index, sizeof index.header));
        CHECK(empty.readIndex(path, 0));
        CHECK(!empty.lookupEntry("missing.bin"));
        index.header.fileCount = 2;
    }
    CHECK(!load(sizeof index - 1));
    index.header.fileCount = UINT32_MAX;
    CHECK(!load(sizeof index));
    index.header.fileCount = 2;
    std::memset(index.header.prefix, 'x', 64);
    CHECK(!load(sizeof index));
    std::memset(index.header.prefix, 0, 64);
    std::memcpy(index.header.prefix, "pc", 2);
    index.keys[0] = UINT32_MAX;
    CHECK(!load(sizeof index));
    index.keys[0] = key;
    index.records[1].offset = 9;
    CHECK(!load(sizeof index));
    CHECK(!archive.lookupEntry("folder/test.bin"));
    index.records[1].offset = 1;
    CHECK(load(sizeof index));
    CHECK(!archive.readIndex(path, 0));
    CHECK(std::strcmp(archive.getPrefix(), "pc") == 0);
    archive.setLanguageMask(4);
    CHECK(!archive.lookupEntry("folder/test.bin"));
    archive.setLanguageMask(1);
    CHECK(archive.getSize("folder/TEST.bin") == 1);
    archive.setLanguageMask(2);
    CHECK(archive.getSize("folder/test.bin") == 4);
    CHECK(!archive.lookupEntry("missing.bin"));
    for (uint32_t length : {4u, 5u}) {
        char out[5]{};
        auto* req = archive.createRequest(cdc::FileUserBufferReceiver::create(out), "folder/test.bin", 0);
        CHECK(req);
        req->setReadAmount(length);
        req->submit(3);
        archive.processUntil(req);
        CHECK(req->getCompletionStatus() == (length == 4 ? 3u : 4u));
        CHECK(length == 4 ? !std::memcmp(out, "DATA", 4) : out[0] == 0);
        req->decrRefCount();
    }
    return 0;
}
