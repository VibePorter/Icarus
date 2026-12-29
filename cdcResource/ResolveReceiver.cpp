#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <unordered_set>
#include <vector>
#include "DRM.h"
#include "SectionRecord.h"
#include "DRMIndex.h"
#include "ResolveObject.h"
#include "ResolveReceiver.h"
#include "ResolveSection.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileSystem.h"
#include "cdcFile/FileUserBufferReceiver.h"

extern char pathPrefix[36];

namespace cdc {

[[noreturn]] static void invalidResource(const char *path, const char *reason) {
	fprintf(stderr, "Cannot load %s: %s\n", path, reason);
	std::exit(EXIT_FAILURE);
}

// from ObjectSection.cpp
void objectLoadCallback(void*, void*, void*, ResolveObject* resolveObject);
void objectCancelCallback(ObjectTracker*, ResolveObject*);

// Direct and indirect dependencies, each once. resolveObject holds references to them.
static std::vector<const SectionRecord*> dependencyRecords(ResolveObject *resolveObject) {
	std::vector<const SectionRecord*> records;
	std::vector<ResolveObject*> stack{resolveObject};
	std::unordered_set<ResolveObject*> visited{resolveObject};
	while (!stack.empty()) {
		auto *node = stack.back();
		stack.pop_back();
		for (auto *dependency : node->dependencies) {
			if (!visited.insert(dependency).second) continue;
			if (dependency->m_pRecord) records.push_back(dependency->m_pRecord.get());
			stack.push_back(dependency);
		}
	}
	return records;
}

std::vector<DRMSectionHeader> hackResolveReceiver(
	std::vector<char> data,
	ResolveSection **resolveSections,
	ResolveObject *resolveObject,
	uint32_t languageMask,
	bool requestDependencies)
{
	drm::Plan plan;
	if (!drm::unpack(data) || !drm::decode(data.data(), data.size(), plan)) {
		fprintf(stderr, "Invalid resource: %s\n", resolveObject->path);
		return {};
	}
	const auto sectionCount = static_cast<uint32_t>(plan.sections.size());
	std::vector<DRMSectionHeader> sectionHeaders(sectionCount);
	for (uint32_t i = 0; i < sectionCount; ++i) {
		const auto& s = plan.sections[i];
		auto& h = sectionHeaders[i];
		h.payloadSize = s.size;
		h.type = s.type;
		h.unknown05 = 0; // runtime flag for newly loaded sections
		h.unknown06 = s.version;
		h.singleFlag = s.attributes & 1;
		h.allocFlags = (s.attributes >> 1) & 127;
		h.relocSize = s.attributes >> 8;
		h.id = s.id;
		h.languageBits = s.languages;
	}

	if (requestDependencies) {
		char *dep = data.data() + plan.dependencies;
		char *end = dep + plan.dependencyBytes;
		uint32_t missingDeps = 0;
		for (; dep < end; dep += strlen(dep) + 1) {
			std::string path = std::string(pathPrefix) + dep;
			if (!strchr(dep, '.')) path += ".drm";

			auto depResolveObject = ResolveObject::create(
				path.c_str(),
				&objectLoadCallback,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				0,
				cdc::FileRequest::HIGH);
			if (depResolveObject->failed || depResolveObject->dependsOn(resolveObject)) {
				fprintf(stderr, "Unavailable or cyclic dependency: %s\n", path.c_str());
				depResolveObject->Release();
				return {};
			}
			resolveObject->addDependency(depResolveObject);
			if (!isLoaded(depResolveObject)) {
				printf("  - %s\n", dep);
				missingDeps++;
				depResolveObject->addDependant(resolveObject);
			} else {
				printf("  + %s\n", dep);
			}
		}
		if (missingDeps) {
			resolveObject->numPendingDependencies = missingDeps;
			return {};
		}
	}

	auto record = std::make_unique<SectionRecord>();
	record->link(dependencyRecords(resolveObject));
#ifdef ICARUS_NATIVE_RESOURCES
	// The standalone registry only permits generic, DTP and object storage.
	for (const auto& section : plan.sections)
		if (section.type != 0 && section.type != 7 && section.type != 11 && resolveSections[section.type]) return {};
	constexpr auto storage = SectionRecord::Storage::NativeTable;
#else
	constexpr auto storage = SectionRecord::Storage::X86Payload;
#endif
	const bool accepted = record->load<storage>(plan, data.data(), resolveSections, languageMask,
		[&](uint32_t i, ResolveSection& handler, uint32_t domain) {
			sectionHeaders[i].unknown05 = 1;
			handler.HandleResourceEnd(domain, &sectionHeaders[i]);
		});
	if (!accepted) {
		fprintf(stderr, "Rejected section in resource: %s\n", resolveObject->path);
		return {};
	}
	resolveObject->m_pRecord = std::move(record);
	resolveObject->rootSection = plan.root;
	return sectionHeaders;
}

void hackResolveReceiver(FileSystem *fs, const char *path, ResolveSection **resolveSections, ResolveObject *resolveObject, DRMIndex *index) {
	printf("loading %s\n", path);

	File *file = fs->createFile(path);
	if (!file) invalidResource(path, "missing file");
	uint32_t size = file->getSize();
	std::vector<char> buffer(size);
	FileReceiver *rec = FileUserBufferReceiver::create(buffer.data());
	FileRequest *req = file->createRequest(rec, path, 0);
	if (!req) invalidResource(path, "request creation failed");
	req->setReadAmount(size);
	req->submit(3);
	fs->processAll();
	if (req->getCompletionStatus() != 3) invalidResource(path, "read failed");
	req->decrRefCount();
	delete file;

	auto sectionHeaders = hackResolveReceiver(std::move(buffer), resolveSections, resolveObject, fs->getLanguageMask());
	if (index)
		index->sectionHeaders[std::string(path)] = std::move(sectionHeaders);
}

void ResolveReceiver::process(FileRequest*, void *input, uint32_t size, uint32_t offset) {
	if (offset != buffer.size()) {
		fprintf(stderr, "ResolveReceiver::process got random chunk of data %d vs %d\n",
			(int)offset, (int)buffer.size());
		return;
	}

	buffer.resize(buffer.size() + size);
	memcpy(buffer.data() + offset, input, size);
}

void ResolveReceiver::requestStarted(FileRequest*, uint32_t size) {
	// empty
}

void ResolveReceiver::requestFailed(FileRequest *req) {
	if (!resolveObject) {
		// Final Release detached us before the queue drained.
		delete this;
		return;
	}
	resolveObject->fileRequest = nullptr;
	req->decrRefCount();
	resolveObject->fail(); // also destroys this receiver
}

void ResolveReceiver::requestComplete(FileRequest *req) {
	auto* owner = resolveObject;
	++owner->m_ref; // section handlers and callbacks may release the last external reference
	owner->fileRequest = nullptr;
	req->decrRefCount();
	printf("loading %s\n", owner->path);
	auto sectionHeaders = hackResolveReceiver(std::move(buffer), g_resolveSections, owner,
		getDefaultFileSystem()->getLanguageMask(), !dependenciesRequested);
	if (sectionHeaders.empty()) {
		if (!owner->numPendingDependencies) {
			owner->fail();
			owner->Release();
			return;
		}
		// Keep the receiver until the final dependency queues one retry.
		buffer.clear();
		dependenciesRequested = true;
		owner->Release();
		return;
	}
	owner->resolveReceiver = nullptr;
	owner->notifyDependants();

	if (index) {
		auto name = std::make_shared<std::string>(resolveObject->path);
		for (uint32_t i = 0; i < sectionHeaders.size(); ++i) {
			const auto *entry = resolveObject->m_pRecord->get(i);
			if (!entry) continue;
			auto *wrapped = entry->wrapped();
			auto *blob = entry->base();
			if (blob)
				index->track(blob, LoadedSection{name, i, sectionHeaders[i].payloadSize});
			if (blob != wrapped && wrapped)
				index->track(wrapped, LoadedSection{name, i, 0xffffffff});
		}
		index->sectionHeaders[*name] = std::move(sectionHeaders);
	}

	void *wrapped = resolveObject->getRootWrapped();
	if (rootSectionPtr)
		*rootSectionPtr = wrapped;

	if (callback)
		callback(wrapped, callbackArg1, callbackArg2, resolveObject);

	delete this;
	owner->Release();
}

void ResolveReceiver::Cancel() {
	if (cancelCallback)
		cancelCallback(objectTracker, resolveObject);
}

void ResolveReceiver::FormatDRMFileName(char *buffer, const char *name) {
	if (strchr(name, '.'))
		sprintf(buffer, "%s%s", pathPrefix, name);
	else
		sprintf(buffer, "%s%s.drm", pathPrefix, name);
}

}
