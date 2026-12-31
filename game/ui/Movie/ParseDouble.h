#pragma once
#include <charconv>
#include <string>
#include <system_error>
#ifdef __APPLE__
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <xlocale.h>
#endif

namespace icarus::movie {

// std::from_chars for double. The libc++ of macOS has it only since macOS 26, so older
// systems need strtod, always with the "C" locale (null) and with the rules of from_chars.
inline std::from_chars_result parseDouble(const char *first, const char *last, double& value,
	std::chars_format format = std::chars_format::general) {
#ifdef __APPLE__
	const bool hex = format == std::chars_format::hex;
	const std::string digits(first, last);
	const size_t sign = !digits.empty() && digits[0] == '-';
	// strtod skips spaces and takes a plus sign, from_chars does not
	if (digits.size() == sign || digits[sign] == '+' || digits[sign] == '-' ||
		std::isspace(static_cast<unsigned char>(digits[sign])))
		return {first, std::errc::invalid_argument};
	const bool prefixed = digits.size() > sign + 1 && digits[sign] == '0' && (digits[sign + 1] | 0x20) == 'x';
	if (prefixed) { // without 0x support this is a zero followed by other text
		value = sign ? -0.0 : 0.0;
		return {first + sign + 1, std::errc()};
	}
	std::string text = digits;
	if (hex) text.insert(sign, "0x");
	char *end = nullptr;
	errno = 0;
	const double parsed = strtod_l(text.c_str(), &end, nullptr);
	const size_t used = end - text.c_str();
	const size_t added = hex ? 2 : 0;
	if (used <= sign + added) return {first, std::errc::invalid_argument};
	const char *next = first + (used - added);
	if (errno == ERANGE && (std::isinf(parsed) || parsed == 0)) return {next, std::errc::result_out_of_range};
	value = parsed;
	return {next, std::errc()};
#else
	return std::from_chars(first, last, value, format);
#endif
}

}
