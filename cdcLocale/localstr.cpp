#include <cstdio>
#include <vector>
#include "localstr.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileSystem.h"
#include "cdcResource/Specialisation.h"

struct LocalizationTable {
	uint32_t languageCode;
	uint32_t textLanguageCode;
	bool loaded;
	char *locals_bin;
	std::vector<const char*> strings; // null where the file has no offset
};

LocalizationTable ltable = {0xffffffff, 0xffffffff, false, nullptr, {}};
extern char pathPrefix[36];

language_t localstr_get_text_language() {
	// unconfirmed
	return (language_t)ltable.textLanguageCode;
}

language_t localstr_get_voice_language() {
	// unconfirmed
	return (language_t)ltable.languageCode;
}

void localstr_set_language(language_t voLang, language_t textLang) {
	// HACK
	if (voLang == language_default)
		voLang = language_english;

	if (textLang == language_default)
		textLang = voLang;

	ltable.languageCode = voLang;
	ltable.textLanguageCode = textLang;
	// Keep the renderer bits. The exe chooses the language first (4A753D) and adds
	// them last (4A7B1A). Without them the DX9 materials and shaders load as well.
	const uint32_t renderer = cdc::getDefaultFileSystem()->getLanguageMask() & 0xC0000000;
	Specialisation::BlockingChange(renderer | 1u<<textLang);
	if (!ltable.locals_bin)
		localstr_reload();
}

void localstr_reload() {
	if (ltable.loaded)
		return;
	char path[256];
	sprintf(path, "%slocal\\locals.bin", pathPrefix);
	if (ltable.locals_bin)
		delete[] ltable.locals_bin;
	printf("[%s]\n", path);
	ltable.locals_bin = cdc::FSHelper_ReadFile(path);
	uint32_t numStrings = *(uint32_t*)(ltable.locals_bin+4);
	uint32_t *offsets = (uint32_t*)(ltable.locals_bin + 8);
	ltable.strings.assign(numStrings, nullptr);
	for (uint32_t i = 0; i<numStrings; i++) {
		if (offsets[i])
			ltable.strings[i] = ltable.locals_bin + offsets[i];
	}
}

const char *localstr_get(uint32_t index) {
	if (index < ltable.strings.size())
		return ltable.strings[index];
	else
		return "";
}

uint32_t localstr_get_count() {
	return uint32_t(ltable.strings.size());
}
