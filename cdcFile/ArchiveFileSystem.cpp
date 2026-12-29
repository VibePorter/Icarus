#include <algorithm>
#include <string>
#include "ArchiveCrc.h"
#include <cstdio>
#include <cstring>
#include "ArchiveFileSystem.h"
#include "FileUserBufferReceiver.h"
#include "cdcSys/Assert.h" // for FatalError

using namespace cdc;

#ifndef _WIN32
char *strlwr(char *s) {
	if (s)
		for (char *t = s; *t; t++)
			if (*t >= 'A' && *t <= 'Z')
				*t = *t + ('a' - 'A');

	return s;
}

#define strnicmp strncasecmp

#endif

using icarus::ArchiveHeader;
static_assert(sizeof(BigfileEntry) == 16);

uint32_t pathCrc32(const char *path) {
    char local[256];
    const size_t size = strlen(path);
    std::string overflow;
    char* buffer = local;
    if (size >= sizeof(local)) {
        overflow.assign(path, size);
        buffer = overflow.data();
    } else {
        memcpy(local, path, size + 1);
    }
    strlwr(buffer);
#ifdef ICARUS_RUST
    return icarus::icarus_crc(buffer, size);
#else
    return icarus::tableCrc(buffer, size);
#endif
}

static std::string partPath(const char *basePath, int part) {
	std::string path(basePath);
	const auto dot = path.rfind('.');
	const auto slash = path.find_last_of("/\\");
	if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
		path.resize(dot);
	char suffix[16];
	snprintf(suffix, sizeof suffix, ".%03d", part);
	return path + suffix;
}

FileRequest *ArchiveFile::createRequest(FileReceiver *receiver, const char *path, uint32_t offsetWithinFile) {
	return bigfile->createRequest(receiver, path, offset + offsetWithinFile);
}

uint32_t ArchiveFile::getSize() {
	return entry->uncompressedSize;
}

bool ArchiveFileSystem::readIndex(const char *basePath, int i) {
	// A second load would invalidate the entry pointers borrowed by ArchiveFile.
	if (bigfiles[0] || !basePath || i < 0)
		return false;
	const auto path = partPath(basePath, i);
	std::unique_ptr<File> first(wrapped->createFile(path.c_str()));
	if (!first)
		return false;
	const auto available = first->getSize();
	if (available < sizeof(ArchiveHeader))
		return false;

	auto read = [&](void *dst, uint32_t offset, uint32_t size) {
		if (!size)
			return true;
		auto *receiver = FileUserBufferReceiver::create(dst);
		auto *request = first->createRequest(receiver, path.c_str(), offset);
		if (!request) {
			delete receiver;
			return false;
		}
		request->setReadAmount(size);
		request->submit(FileRequest::NORMAL);
		wrapped->processAll();
		const bool complete = request->getCompletionStatus() == 3;
		request->decrRefCount();
		return complete;
	};

	ArchiveHeader header{};
	if (!read(&header, 0, sizeof header) || !memchr(header.prefix, 0, sizeof header.prefix))
		return false;
	const auto count = header.fileCount;
	constexpr uint32_t stride = sizeof(uint32_t) + sizeof(BigfileEntry);
	if (count > (available - sizeof header) / stride)
		return false;

	// Read directly into typed storage. The length check above bounds both products.
	auto keys = std::make_unique<uint32_t[]>(count);
	auto records = std::make_unique<BigfileEntry[]>(count);
	const uint32_t keyBytes = count * sizeof(uint32_t);
	if (!read(keys.get(), sizeof header, keyBytes) ||
	    !std::is_sorted(keys.get(), keys.get() + count) ||
	    !read(records.get(), sizeof header + keyBytes, count * sizeof(BigfileEntry)))
		return false;

	const uint32_t chunk = header.chunkSize ? header.chunkSize : 0x7FF00000;
	decltype(bigfiles) parts;
	parts[0] = std::move(first);
	for (uint32_t n = 0; n < count; ++n) {
		const auto part = (uint64_t(records[n].offset) << 11) / chunk;
		if (part >= parts.size())
			return false;
		if (!parts[part]) {
			parts[part].reset(wrapped->createFile(partPath(basePath, int(part)).c_str()));
			if (!parts[part])
				return false;
		}
	}

	bigfiles = std::move(parts);
	chunkSize = chunk;
	memcpy(prefix, header.prefix, sizeof prefix);
	fileCount = count;
	hashes = std::move(keys);
	entries = std::move(records);
	return true;
}

BigfileEntry *ArchiveFileSystem::lookupEntry(const char *path) {
	if (!fileCount)
		return nullptr;
	const auto hash = pathCrc32(path);
	auto *begin = hashes.get();
	auto *end = begin + fileCount;
	for (auto *key = std::lower_bound(begin, end, hash); key != end && *key == hash; ++key) {
		auto &entry = entries[key - begin];
		if ((entry.language & languageMask) == languageMask)
			return &entry;
	}
	return nullptr;
}

const char *ArchiveFileSystem::getPrefix() {
	return prefix[0] ? prefix : nullptr;
}

FileRequest *ArchiveFileSystem::createRequest(
	FileReceiver *receiver,
	const char *path,
	uint32_t offsetWithinFile)
{
	if (strnicmp("\\\\local\\", path, 6) == 0)
		return wrapped->createRequest(receiver, path, offsetWithinFile);

	auto entry = lookupEntry(path);
	if (!entry) {
		FatalError("Can't open file %s\n", path);
		return nullptr;
	}

	auto offset = uint64_t(entry->offset) << 11;
	auto index = offset / chunkSize;
	auto req = bigfiles[index]->createRequest(receiver, path, (offset % chunkSize) + offsetWithinFile);
	if (!req)
		return nullptr;
	req->setReadAmount(entry->uncompressedSize);
	req->setCompressedSize(entry->compressedSize);
	return req;
}

File *ArchiveFileSystem::createFile(const char *path) {
	if (auto entry = lookupEntry(path)) {
		auto offset = uint64_t(entry->offset) << 11;
		auto index = offset / chunkSize;
		return new ArchiveFile(entry, bigfiles[index].get(), offset % chunkSize);
	}
	return nullptr;
}

bool ArchiveFileSystem::FileExists(const char *path) {
	if (strnicmp("\\\\local\\", path, 6) == 0)
		return wrapped->FileExists(path + 6);
	return lookupEntry(path) != nullptr;
}

uint32_t ArchiveFileSystem::getSize(const char *path) {
	if (strnicmp("\\\\local\\", path, 6) == 0)
		return wrapped->getSize(path + 6);
	else if (auto *entry = lookupEntry(path))
		return entry->uncompressedSize;
	else
		return 0;
}

void ArchiveFileSystem::setLanguageMask(uint32_t mask) {
	languageMask = mask;
}

uint32_t ArchiveFileSystem::getLanguageMask() {
	return languageMask;
}

