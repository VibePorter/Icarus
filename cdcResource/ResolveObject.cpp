#include <unordered_set>
#include <cstring> // for strdup
#include "ResolveObject.h"
#include "SectionRecord.h"
#include "ResolveReceiver.h"
#include "ResolveSection.h" // for g_resolveSections
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"

// borrowed from ArchiveFileSystem.cpp
uint32_t pathCrc32(const char *path);

namespace cdc {

ResolveObject *ResolveObject::create(
	const char *path,
	void (*callback)(void*, void*, void*, ResolveObject*),
	void *callbackArg1,
	void *callbackArg2,
	void **outPtrWrapped,
	void (*cancelCallback)(ObjectTracker*, ResolveObject*),
	ObjectTracker *objectTracker,
	uint8_t y,
	uint32_t priority
) {
	// uint32_t pathCrc = crc32_lowercase(path);
	uint32_t pathCrc = pathCrc32(path);
	return create(
		pathCrc,
		path,
		callback,
		callbackArg1,
		callbackArg2,
		outPtrWrapped,
		cancelCallback,
		objectTracker,
		y,
		priority
	);
}

std::map<uint32_t, ResolveObject *> cachedObjects; // map with stable iterators (cdc::s_resolveHash)

size_t ResolveObject::cachedCount() {
	return cachedObjects.size();
}

ResolveObject *ResolveObject::create(
	uint32_t pathCrc,
	const char *path,
	void (*callback)(void*, void*, void*, ResolveObject*),
	void *callbackArg1,
	void *callbackArg2,
	void **outPtrWrapped,
	void (*cancelCallback)(ObjectTracker*, ResolveObject*),
	ObjectTracker *objectTracker,
	uint8_t y,
	uint32_t priority
) {
	if (auto it = cachedObjects.find(pathCrc); it != cachedObjects.end()) {
		auto *resolveObject = it->second;

		if (outPtrWrapped && resolveObject->m_pRecord)
			*outPtrWrapped = resolveObject->getRootWrapped();

		if (cancelCallback)
			if (auto rr = resolveObject->resolveReceiver) {
				rr->cancelCallback = cancelCallback;
				rr->objectTracker = objectTracker;
			}

		resolveObject->m_ref++;
		return resolveObject;
	}

	path = strdup(path); // HACK

	auto it = cachedObjects.insert({pathCrc, nullptr}).first;
	auto *resolveObject = new ResolveObject(path, it);
	it->second = resolveObject;
	auto *resolveReceiver = new ResolveReceiver(
		callback, callbackArg1, callbackArg2,
		outPtrWrapped, cancelCallback, objectTracker,
		resolveObject, y, &drmIndex);

	auto *fs = getDefaultFileSystem();
	auto *req = fs->createRequest(resolveReceiver, path, 0);
	resolveObject->fileRequest = req;
	resolveObject->m_ref = 1;
	if (req) req->submit(priority);
	else resolveObject->fail();
	return resolveObject;
}

ResolveObject *ResolveObject::find(const char *path) {
	uint32_t pathCrc = pathCrc32(path);
	if (auto it = cachedObjects.find(pathCrc); it != cachedObjects.end())
		return it->second;
	return nullptr;
}

ResolveObject::ResolveObject(const char *path, decltype(m_it) it) : path(path), m_it(it) {}

void ResolveObject::detachCache() {
	if (m_it != cachedObjects.end()) {
		cachedObjects.erase(m_it);
		m_it = cachedObjects.end();
	}
}

// Forward links own references. Backlinks are weak.
void ResolveObject::unlinkFromDependencies() {
	for (auto* dependency : dependencies) {
		auto& links = dependency->dependants;
		for (auto it = links.begin(); it != links.end(); ) {
			if (*it == this) links.erase(it);
			else ++it;
		}
	}
	numPendingDependencies = 0;
}

void ResolveObject::releaseDependencies() {
	while (dependencies.head) {
		auto* dependency = *dependencies.begin();
		dependencies.erase(dependencies.begin());
		dependency->Release();
	}
}

ResolveObject::~ResolveObject() {
	detachCache();
	releaseDependencies();
	free((void*)path);
}

bool ResolveObject::dependsOn(ResolveObject* other) {
	std::vector<ResolveObject*> stack{this};
	std::unordered_set<ResolveObject*> visited;
	while (!stack.empty()) {
		auto* node = stack.back();
		stack.pop_back();
		if (node == other) return true;
		if (visited.insert(node).second)
			for (auto* child : node->dependencies) stack.push_back(child);
	}
	return false;
}

void *ResolveObject::getRootWrapped() {
	const auto *entry = m_pRecord ? m_pRecord->get(rootSection) : nullptr;
	return entry ? entry->wrapped() : nullptr;
}

bool ResolveObject::readRootIds(std::vector<uint32_t>& ids) const {
	return m_pRecord && m_pRecord->readIds(rootSection, ids);
}

bool ResolveObject::readRootWords(std::vector<uint32_t>& words) const {
	return m_pRecord && m_pRecord->readWords(rootSection, words);
}

std::optional<uintptr_t> ResolveObject::pointerAt(uint32_t section, uint32_t site) const {
	return m_pRecord ? m_pRecord->pointerAt(section, site) : std::nullopt;
}

void ResolveObject::addDependency(ResolveObject *other) {
	dependencies.push_front(other);
}

void ResolveObject::addDependant(ResolveObject *other) {
	dependants.push_front(other);
}

void ResolveObject::notifyDependants() {
	// Pop before dispatch. A failure callback may unlink other waiting parents.
	while (dependants.head) {
		auto* parent = *dependants.begin();
		dependants.erase(dependants.begin());
		if (failed) {
			parent->fail();
		} else if (--parent->numPendingDependencies == 0) {
			auto* req = getDefaultFileSystem()->createRequest(parent->resolveReceiver, parent->path, 0);
			parent->fileRequest = req;
			if (req) req->submit(FileRequest::INTERRUPT);
			else parent->fail();
		}
	}
}

void ResolveObject::fail() {
	if (failed) return;
	++m_ref; // keep this object alive across callbacks and dependency releases
	failed = true;
	detachCache();
	unlinkFromDependencies();
	auto* receiver = std::exchange(resolveReceiver, nullptr);
	notifyDependants();
	releaseDependencies();
	if (receiver) {
		receiver->Cancel();
		delete receiver;
	}
	Release();
}

int32_t ResolveObject::Release() {
	if (--m_ref > 0) return m_ref;
	detachCache();
	unlinkFromDependencies();
	if (m_pRecord) {
		drmIndex.retire(path);
#ifdef ICARUS_NATIVE_RESOURCES
		nativeRoot.reset();
#endif
		m_pRecord.reset();
	}
	if (auto* receiver = std::exchange(resolveReceiver, nullptr)) {
		auto* request = std::exchange(fileRequest, nullptr);
		if (request) {
			request->cancel();
			request->decrRefCount();
		}
		auto cancel = receiver->cancelCallback;
		auto tracker = receiver->objectTracker;
		if (request) {
			// The outstanding queue reference still delivers requestFailed.
			receiver->resolveObject = nullptr;
		} else {
			delete receiver;
		}
		if (cancel) cancel(tracker, this);
	}
	delete this;
	return 0;
}

bool isLoaded(ResolveObject *ro) {
	return !ro || bool(ro->m_pRecord);
}

}
