#include <cstdio>
#include "FileReceiver.h"
#include "HackFileSystem.h"

namespace cdc {

FileRequest *HackFile::createRequest(FileReceiver *receiver, const char *path, uint32_t offset) {
	return new HackFileRequest(fs, f, receiver, offset);
}

uint32_t HackFile::getSize() {
	if (!f->f || fseek(f->f, 0, SEEK_END) != 0)
		return 0;
	const auto size = ftell(f->f);
	rewind(f->f);
	return size < 0 || uint64_t(size) > UINT32_MAX ? 0 : uint32_t(size);
}


void HackFileRequest::incrRefCount() {
	refCount++;
}

void HackFileRequest::decrRefCount() {
	if (--refCount == 0)
		delete this;
}

void HackFileRequest::setCompressedSize(uint32_t) {
	// empty
}

void HackFileRequest::setReadAmount(uint32_t size) {
	this->size = size;
}

uint32_t HackFileRequest::getCompletionStatus() {
	return completionStatus;	
}

void HackFileRequest::submit(uint8_t priority) {
	fs->requests.push_back(this);
}

void HackFileRequest::cancel() {
	completionStatus = 4;
}



FileRequest *HackFileSystem::createRequest(FileReceiver *receiver, const char *path, uint32_t offset) {
	FILE *f = fopen(path, "rb");
	if (!f)
		return nullptr;
	HackFile hf(this, std::make_shared<FileWrapper>(f));
	uint32_t size = hf.getSize();
	auto *req = hf.createRequest(receiver, path, offset);
	req->setReadAmount(size);
	return req;
	// return new HackFileRequest(this, std::make_shared<FileWrapper>(f), receiver, offset);
}

File *HackFileSystem::createFile(const char *path) {
	FILE *f = fopen(path, "rb");
	return f ? new HackFile(this, std::make_shared<FileWrapper>(f)) : nullptr;
}

bool HackFileSystem::FileExists(const char *path) {
	FILE *f = fopen(path, "rb");
	if (f)
		fclose(f);
	return f != nullptr;
}

uint32_t HackFileSystem::getSize(const char *path) {
	FILE *f = fopen(path, "rb");
	HackFile hf(this, std::make_shared<FileWrapper>(f));
	return hf.getSize();
}

void HackFileSystem::setLanguageMask(uint32_t) {
	// empty
}

uint32_t HackFileSystem::getLanguageMask() {
	return 0;
}

bool HackFileSystem::hasRequests() {
	return !requests.empty();
}

void HackFileSystem::processRequest() {
	if (requests.empty())
		return;
	HackFileRequest *req = requests.front();
	requests.erase(requests.begin());

	printf("processing request file %p, %d+%d -> %p\n", req->f->f, req->offset, req->size, req->receiver);
	if (req->completionStatus == 4) {
		req->receiver->requestFailed(req);
		req->decrRefCount();
		return;
	}
	char *buffer = new char[req->size];
	if (fseek(req->f->f, req->offset, SEEK_SET) == 0 &&
	    fread(buffer, 1, req->size, req->f->f) == req->size) {
		req->receiver->requestStarted(req, req->size);
		req->receiver->process(req, buffer, req->size, 0);
	} else {
		req->completionStatus = 4;
	}

	if (req->completionStatus == 4)
		req->receiver->requestFailed(req);
	else {
		req->receiver->requestComplete(req);
		req->completionStatus = 3;
	}

	delete[] buffer;
	req->decrRefCount();
}

}