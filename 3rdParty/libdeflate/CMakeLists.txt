add_library(libdeflate OBJECT
	lib/adler32.c
	lib/arm/cpu_features.c
	lib/deflate_decompress.c
	lib/utils.c
	lib/x86/cpu_features.c
	lib/zlib_decompress.c)

# So that MSVC says that it has no atomics, and lib_common.h does without them
set_target_properties(libdeflate PROPERTIES C_STANDARD 11)
