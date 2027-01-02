target_sources(dxhr PRIVATE
	DisplayAdjustment.cpp
	Dx11Overlay.cpp
	Overlay.cpp
	Menu.cpp
	FakeScaleform/fakescaleform.cpp
	NsPopupRequest.cpp
	Scaleform/ScaleformManager.cpp
	Scaleform/ScaleformMovieInstance.cpp
	ui.cpp)

if(MSVC AND ENABLE_D3DCOMPILER)
	target_compile_definitions(dxhr PRIVATE ICARUS_DISPLAY_ADJUST_DX11=1)
endif()

target_sources(dxhr PRIVATE
    Movie/MovieFile.cpp Movie/Requirements.cpp Movie/DisplayList.cpp
    Movie/Scene.cpp Movie/ScalingGrid.cpp Movie/Text.cpp Movie/Tessellation.cpp Movie/RasterPreview.cpp
    Movie/Assets.cpp Movie/Startup.cpp Movie/SettingsStore.cpp Movie/Player.cpp Movie/NewsReader.cpp Movie/ComputerScreens.cpp Movie/Tutorial.cpp Movie/SelectionBox.cpp)

if (ENABLE_IMGUI)
	target_sources(dxhr PRIVATE
		DeviceScreen.cpp
		TutorialHud.cpp
		ObjectivesView.cpp
		Movie/EngineMenu.cpp
		FakeScaleform/mainmenu.cpp
		FakeScaleform/popups.cpp)
endif()
if (ENABLE_IMGUI AND (APPLE OR (CMAKE_HOST_WIN32 AND ENABLE_D3DCOMPILER)))
    target_sources(dxhr PRIVATE Movie/Dx11MovieRenderer.cpp)
endif()
