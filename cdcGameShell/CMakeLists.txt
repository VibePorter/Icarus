if (NATIVE_BUILD)
	target_sources(dxhr PRIVATE
		linux/MainVM.cpp
		MainG2.cpp)
	if (APPLE)
		target_sources(dxhr PRIVATE
			apple/DxmtWindow.cpp)
	endif()
else()
	target_sources(dxhr PRIVATE
		win32/MainVM.cpp
		win32/gamewindow.cpp
		MainG2.cpp)
endif()
