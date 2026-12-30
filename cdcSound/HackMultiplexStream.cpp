#include <cstdio>
#include <memory>
#include <vector>
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"
#include "cdcSound/MultiplexStream.h"
#include "cdcSound/Sample.h"
#include "cdcSound/StreamSegments.h"

namespace cdc {

// `face` is what StreamSegments has of it
std::vector<Sample*> loadAndDemultiplex(STRHEADER *header, const char *path, std::vector<char>& face) {
	auto fs = archiveFileSystem_default; // HACK
	*header = {};
	face.clear();
	const uint32_t size = fs->getSize(path);
	if (size == UINT32_MAX) {
		fprintf(stderr, "Sound stream %s is missing\n", path);
		return {};
	}
	const std::unique_ptr<char[]> buffer(FSHelper_ReadFile(path));
	StreamSegments segments;
	if (!segments.Read(buffer.get(), size)) {
		fprintf(stderr, "Sound stream %s is malformed\n", path);
		return {};
	}
	*header = segments.header;
	face = std::move(segments.face);

	uint32_t startLoop = header->startLoop;
	uint32_t endLoop = header->endLoop;

	if (startLoop == -1) {
		startLoop = 0;
		endLoop = 0;
	}

	std::vector<Sample*> samples;
	for (auto& channel : segments.channels) {
		Sample *s = Sample::Create(0, channel.size(), startLoop, endLoop, header->hertz);
		s->Upload(0, channel.data(), 0);
		samples.push_back(s);
	}
	return samples;
}

}
