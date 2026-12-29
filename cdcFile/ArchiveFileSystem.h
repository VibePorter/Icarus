#pragma once
#include <array>
#include <memory>
#include "FileSystem.h"
#include "FileSystemLayer.h"

struct BigfileEntry {
	uint32_t uncompressedSize;
	uint32_t offset;
	uint32_t language;
	uint32_t compressedSize;
};

class ArchiveFileSystem;

class ArchiveFile : public cdc::File {
	BigfileEntry *entry;
	cdc::File *bigfile;
	uint32_t offset;

	friend class ArchiveFileSystem;
	ArchiveFile(BigfileEntry *entry, File *bigfile, uint32_t offset) :
		entry(entry), bigfile(bigfile), offset(offset) {}
public:
	cdc::FileRequest *createRequest(cdc::FileReceiver *receiver, const char *path, uint32_t offset) override;
	uint32_t getSize() override;
};

class ArchiveFileSystem : public cdc::FileSystemLayer {
protected:
	uint32_t languageMask = 0xBFFF0001; // DX11 English

	// The reference build expects nine parts. ArchiveFile borrows these handles.
	std::array<std::unique_ptr<cdc::File>, 9> bigfiles;
	uint32_t chunkSize = 0;
	std::unique_ptr<BigfileEntry[]> entries;
	std::unique_ptr<uint32_t[]> hashes;
	uint32_t fileCount = 0;
	char prefix[64]{};
public:
	ArchiveFileSystem(cdc::FileSystem *wrapped) : FileSystemLayer(wrapped) {}
	bool readIndex(const char *basePath, int i);
	BigfileEntry *lookupEntry(const char *path);
	const char *getPrefix();

	cdc::FileRequest *createRequest(cdc::FileReceiver *receiver, const char *path, uint32_t offset) override;
	cdc::File *createFile(const char *path) override;
	bool FileExists(const char *path) override;
	uint32_t getSize(const char *path) override;
	void setLanguageMask(uint32_t) override;
	uint32_t getLanguageMask() override;
};
