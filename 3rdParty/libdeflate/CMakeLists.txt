add_library(libdeflate OBJECT
	lib/adler32.c
	lib/arm/cpu_features.c
	lib/deflate_decompress.c
	lib/utils.c
	lib/x86/cpu_features.c
	lib/zlib_decompress.c)
