#include <vector>
#define NOMINMAX
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <unordered_set>
#include <variant>
#include "config.h" // for ENABLE_IMGUI and ENABLE_D3DCOMPILER

#include <windows.h>
#ifdef _WIN32
#include <windowsx.h>
#endif
#ifdef _WIN32
#include <psapi.h>
#endif
#include <d3d11_1.h>
#if ENABLE_D3DCOMPILER
#include <d3dcompiler.h>
#endif

#include "spinnycube.h"
#include "UIActions.h"
#include "camera/CameraManager.h"
#include "camera/GenericCamera.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdc/dtp/objectproperties/imfref.h"
#include "cdc/dtp/objectproperties/intermediatemesh.h"
#include "cdc/dtp/objectproperties/sfxmarker.h"
#include "cdc/dtp/soundplex.h"
#include "cdc/dtp/unitdata.h"
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h" // for archiveFileSystem_default
#include "cdcFile/FileSystem.h" // for enum cdc::FileRequest::Priority
#include "cdcFile/FileUserBufferReceiver.h"
#include "game/Actor/AugmentationSystem.h"
#include "game/Actor/InventoryPlayer.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/Weapon/WeaponSmoke.h"
#include "game/ObjectParticles.h"
#include "game/Weapon/WeaponUpdate.h"
#include "game/dtp/objecttypes/globalloading.h"
#include "game/dtp/pickup.h"
#include "game/CoronasManager.h"
#include "game/DeferredRenderingObject.h"
#include "game/DX3Player.h"
#include "game/Actor/Barks.h"
#include "game/Actor/LookAtPlayer.h"
#include "game/Gameloop.h"
#include "game/GameState.h"
#include "game/PlayerControls.h"
#include "game/PlayerState.h"
#include "game/Checkpoint.h"
#include "game/script/game/NtSmartScript.h"
#include "game/Actor/HealthUpdate.h"
#include "game/GlobalData.h"
#include "game/GlobalParamManager.h"
#include "game/LensFlareAndCoronaID.h"
#include "game/LogicInput.h"
#include "game/BriefingUpdate.h"
#include "game/CinematicUpdate.h"
#include "game/SequencerUpdate.h"
#include "game/video/VideoPlayer.h"
#include "game/ObjectiveManager.h"
#include "game/script/game/GameValues.h"
#include "game/script/game/NsMainMenuMovieController.h"
#include "game/script/game/NtSticky.h"
#include "game/script/game/TriggerVolumeData.h"
#include "game/ui/FakeScaleform/fakescaleform.h"
#include "game/ui/NsPopupRequest.h"
#include "game/ui/Scaleform/ScaleformManager.h"
#include "game/ui/Scaleform/ScaleformMovieInstance.h"
#if ENABLE_IMGUI
#include "game/ui/DeviceScreen.h"
#include "game/ui/TutorialHud.h"
#include "game/script/game/NtTutorial.h"
#include "game/ui/DisplayAdjustment.h"
#include "game/ui/FrameImages.h"
#include "game/ui/Movie/EngineMenu.h"
#include "game/ui/ObjectivesView.h"
#include "game/ui/Movie/SettingsStore.h"
#include "cdcSound/AudioMix.h"
#endif
#include "cdcGameShell/cdcGameShell.h" // for LOAD_IMFFileName
#ifdef _WIN32
#include "cdcGameShell/win32/MainVM.h" // for yellowCursor
#endif
#include "input/PCMouseKeyboard.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcLocale/localstr.h"
#include "cdcMath/Math.h" // for cdc::Matrix
#include "cdcMath/VectorInlines.h"
#include "cdcObjects/ObjectManager.h" // for buildObjectsUI
#include "cdcObjects/ObjectScreen.h"
#include "cdcObjects/UberObject.h"
#include "cdcObjects/UberObjectState.h"
#include "postprocessing/PPManager.h"
#include "cdcRender/buffers/PCDX11ConstantBufferPool.h"
#include "cdcRender/buffers/PCDX11IndexBuffer.h"
#include "cdcRender/buffers/PCDX11StaticIndexBuffer.h"
#include "cdcRender/buffers/PCDX11StaticVertexBuffer.h"
#include "cdcRender/buffers/PCDX11UberConstantBuffer.h"
#include "cdcRender/Culling/Primitives.h"
#include "cdcRender/Culling/Primitives_inlines.h"
#include "cdcRender/Culling/BasicPrimitives_inlines.h"
#include "cdcRender/drawables/PCDX11FXAADrawable.h"
#include "cdcRender/CommonRenderTerrainInstance.h"
#include "cdcRender/IPCDeviceManager.h"
#include "cdcRender/IRenderPassCallback.h"
#include "cdcRender/PCDX11DeviceManager.h"
#include "cdcRender/PCDX11ImmediateDraw.h"
#include "cdcRender/PCDX11Material.h" // for CommonMaterial to PCDX11Material cast
#include "cdcRender/PCDX11MatrixState.h"
#include "cdcRender/PCDX11RenderContext.h"
#include "cdcRender/PCDX11RenderDevice.h"
#include "cdcRender/PCDX11RenderModel.h"
#include "cdcRender/PCDX11RenderModelInstance.h"
#include "cdcRender/PCDX11RenderTerrain.h"
#include "cdcRender/PCDX11Scene.h"
#include "cdcRender/PCDX11StateManager.h"
#include "cdcRender/PCDX11StreamDecl.h"
#include "cdcRender/PrimitiveContext.h"
#include "cdcRender/Projection.h"
#include "cdcRender/RenderModelInstance.h"
#include "cdcRender/RenderPasses.h"
#include "cdcRender/shaders/PCDX11PixelShader.h"
#include "cdcRender/shaders/PCDX11VertexShader.h"
#include "cdcRender/surfaces/PCDX11DefaultRenderTarget.h"
#include "cdcRender/surfaces/PCDX11DepthBuffer.h"
#include "cdcRender/surfaces/PCDX11RenderTarget.h"
#include "cdcRender/surfaces/PCDX11Texture.h"
#include "cdcRender/VertexDeclaration.h"
#include "cdcResource/DRMIndex.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/ResolveReceiver.h"
#include "cdcResource/ResolveSection.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/WaveSection.h"
#include "cdcScript/Decompiler.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptType.h"
#include "cdcScene/cdcScene.h"
#include "cdcScene/IMFTypes.h"
#include "cdcScene/SceneCellGroup.h" // for SceneCellGroup to ISceneCellGroup cast
#include "cdcScene/SceneEntity.h"
#include "cdcSound/Microphone.h"
#include "cdcSound/MultiplexStream.h"
#include "cdcSound/sfxmarker.h"
#include "cdcSound/SoundPlex.h"
#include "cdcSound/srmusic.h"
#include "cdcCollide/Walk.h"
#include "cdcWorld/CollisionWorld.h"
#include "game/Actor/MovementUpdate.h"
#include "game/Actor/PatrolUpdate.h"
#include "game/Actor/CoverUpdate.h"
#include "game/AI/EnemyUpdate.h"
#include "game/Actor/Occupations.h"
#include "game/Subtitles.h"
#include "cdcWorld/GameTracker.h"
#include "cdcWorld/Inspector.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/InstanceProcess.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/RMIDrawableBase.h"
#include "cdcWorld/stream.h" // for buildUnitsUI
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/Scenario.h"
#include "game/script/game/StoryChapter.h"
#include "cdcWorld/SceneLayer.h" // for g_scene

#if ENABLE_IMGUI
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h" // for tab navigation blocking
#include "imgui/backends/imgui_impl_dx11.h"
#ifdef _WIN32
#include "imgui/backends/imgui_impl_win32.h"
extern HCURSOR ImGui_ImplWin32_Arrow;
#else
#include "imgui/backends/imgui_impl_sdl3.h"
#endif
#include "cdcRender/Inspector.h"
#include "ImGuizmo.h"
#endif

#ifndef _WIN32
#include <SDL3/SDL.h>
#include "input/MenuMessages.h"
#endif

extern std::vector<uint32_t> pickupDatabase;
cdc::MultiplexStream *neverAskedForThis = nullptr;
cdc::MultiplexStream *wilhelmScream = nullptr;
cdc::MultiplexStream *sha_tym_penthouse_music = nullptr;
uint32_t coronasPass = 0;

void howDoYouHandleAllOfThis() {
	if (!neverAskedForThis)
		neverAskedForThis = cdc::MultiplexStream::CreateSoundStream("vo\\eng\\det1\\adam_jensen\\sq02\\det1_sq02_dia_adam_006b", 0);

	neverAskedForThis->Play();
	Subtitles::Get().Show(7497, localstr_get(7497), 0, nullptr);
}

void chomp() {
	if (!wilhelmScream)
		wilhelmScream = cdc::MultiplexStream::CreateSoundStream("living_world\\scream\\wilhelm", 0);

	wilhelmScream->Play();
}

void penthouse_music() {
	if (!sha_tym_penthouse_music) {
		sha_tym_penthouse_music = cdc::MultiplexStream::CreateMusicStream("sha_tym_penthouse_music");
		sha_tym_penthouse_music->Play();

	} else {
		sha_tym_penthouse_music->Stop();
		delete sha_tym_penthouse_music;
		sha_tym_penthouse_music = nullptr;
	}
}

cdc::Vector halton[512];

void InitHalton(unsigned component, unsigned b) {
	unsigned n = 0, d = 1;
	for (unsigned i=0; i<512; i++) {
		unsigned x = d - n;
		if (x == 1) {
			n = 1;
			d *= b;
		} else {
			unsigned y = d / b;
			while (x <= y)
				y /= b;
			n = (b + 1) * y - x;
		}
		halton[i].vec128[component] = float(n) / d;
	}
}

class ImGuiDrawable : public cdc::IRenderDrawable {
public:
	std::function<void()> lastMinuteAdditions;
	std::function<void()> scaleformDraw;
	bool renderImGui = true;

	void draw(uint32_t funcSetIndex, IRenderDrawable *other) override;
	uint32_t compare(uint32_t funcSetIndex, IRenderDrawable *other) override { /*TODO*/ return 0; };
};

class SpinnyCubePass : public cdc::IRenderPassCallback {
public:
	D3D11_VIEWPORT *viewport;
	ID3D11BlendState1 *keepAlphaBlend;

	bool pre(
		cdc::CommonRenderDevice *renderDevice,
		uint32_t passId,
		uint32_t drawableCount,
		uint32_t priorPassesBitfield) override;
	void post(
		cdc::CommonRenderDevice *renderDevice,
		uint32_t passId) override;
};

#if ENABLE_IMGUI
// In case the movie of the subtitles is not available
static bool showsHud(HudPart part) { return HUD_Shows(GAME_GetControls().hudTable, GAME_GetHudGroup(), part); }

static void drawPlainSubtitle(const std::string& text) {
	if (text.empty())
		return;
	const ImGuiViewport *view = ImGui::GetMainViewport();
	const ImVec2 padding {18.f, 12.f};
	const float wrap = std::max(1.f, view->WorkSize.x * .78f - 2.f * padding.x);
	const ImVec2 size = ImGui::CalcTextSize(text.c_str(), nullptr, false, wrap);
	const ImVec2 start {view->WorkPos.x + (view->WorkSize.x - size.x) * .5f,
		view->WorkPos.y + view->WorkSize.y - std::max(24.f, view->WorkSize.y * .04f) - padding.y - size.y};
	auto *list = ImGui::GetBackgroundDrawList();
	list->AddRectFilled({start.x - padding.x, start.y - padding.y}, {start.x + size.x + padding.x, start.y + size.y + padding.y}, IM_COL32(0, 0, 0, 200), 4.f);
	list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), start, IM_COL32_WHITE, text.c_str(), nullptr, wrap);
}


const char * const sectionTypeNames[] = {
	"Generic",
	"Empty",
	"Animation",
	"",
	"",
	"RenderResource",
	"FMODSoundBank",
	"DTPData",
	"Script",
	"ShaderLib",
	"Material",
	"Object",
	"RenderMesh",
	"CollisionMesh",
	"StreamGroupList",
	"AnyType",
};

static const char *Basename(const char *path, const char *otherwise=nullptr) {
	if (!path)
		return nullptr;
	const char *sep1 = strrchr(path, '/');
	const char *sep2 = strrchr(path, '\\');
	const char *sep = sep1 > sep2 ? sep1 : sep2;
	if (sep)
		return sep+1;
	return otherwise;
}

static const char *PathText(const char *path) {
	if (!path) {
		ImGui::Text("(null)");
		return nullptr;
	}
	if (auto *basename = Basename(path)) {
		std::string upto(path, basename);
		ImGui::TextDisabled("%s", upto.c_str());
		ImGui::SameLine(0.f, 0.f);
		ImGui::Text("%s", basename);
		return basename;
	} else {
		ImGui::Text("%s", path);
		return path;
	}
}

struct DRMExplorer {

	struct Tab {
		std::string tabName;
		std::string drmName;
		uint32_t sectionIndex;
		uint32_t navigateToOffset = ~0u;
		bool causeSelect = true;
		bool open = true;
	};

	std::vector<Tab> tabs;
	std::string navigateToDrm;
	uint32_t navigateToSectionIndex = 0; // only valid when navigateToDrm is set

	void open(Tab newTab) {
		if (newTab.tabName.empty()) {
			char suffix[20];
			sprintf(suffix, ":%d", newTab.sectionIndex);
			newTab.tabName = newTab.drmName + std::string(suffix);
		}
		for (auto& tab : tabs)
			if (tab.drmName == newTab.drmName &&
				tab.sectionIndex == newTab.sectionIndex)
			{
				tab.causeSelect |= newTab.causeSelect;
				tab.navigateToOffset = newTab.navigateToOffset;
				return;
			}
		tabs.push_back(newTab);
	}

	uint32_t *pNavigateToOffset = nullptr;

	void hexdump(UIActions& uiact, const char *data, uint32_t size, uint32_t firstOffset, uint32_t lines, uint32_t sectionIndex, std::string fname) {
		if (!data) {
			ImGui::Text("data = nullptr");
			return;
		}
		if (firstOffset > size) return;
		const auto* owner = cdc::ResolveObject::find(fname.c_str());
		uint32_t realLines = std::min(lines, (size-firstOffset)/4);
		ImGuiListClipper clipper;
		clipper.Begin(realLines);
		uint32_t targetOffset = ~0u;
		if (pNavigateToOffset) {
			targetOffset = (*pNavigateToOffset);
			uint32_t targetLine = (targetOffset-firstOffset) / 4;
			if (targetLine < realLines) clipper.IncludeItemByIndex(targetLine);
			*pNavigateToOffset = ~0u; // request handled
		}
		while (clipper.Step()) {
			for (uint32_t i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
				uint32_t offset = firstOffset + 4*i;
				if (offset+3 >= size)
					break;
				if ((targetOffset-offset & -4) == 0)
					ImGui::SetScrollHereY(0.1f);
				char printables[5];
				uint32_t word;
				memcpy(&word, data + offset, sizeof word);
				memcpy(printables, data + offset, 4);
				for (auto j = 0; j < 4; j++)
					if (!isprint(static_cast<unsigned char>(printables[j])))
						printables[j] = '.';
				printables[4] = 0;
				ImGui::Text("%04x: %08x %s", offset, word, printables);
				if (owner && ImGui::IsItemHovered()) {
					auto address = owner->pointerAt(sectionIndex, offset);
					if (address && *address) uiact.origin(reinterpret_cast<void*>(*address));
				}
			}
		}
	}

	void sectionLine(UIActions& uiact, std::string const& fname, cdc::DRMSectionHeader& section, uint32_t i) {
		ImGui::Text("%3d: %04x %s allocFlags:%d unk6:%x (%d bytes)",
			i, section.id, sectionTypeNames[section.type], section.allocFlags, section.unknown06, section.payloadSize);

		const char *path = nullptr;
		if (section.type == (uint8_t)cdc::ContentType::DTPData ||
			section.type == (uint8_t)cdc::ContentType::Material ||
			section.type == (uint8_t)cdc::ContentType::Script
		)
			path = DTPDataSection::GetName(section.id);

		if (section.type == (uint8_t)cdc::ContentType::DTPData ||
			section.type == (uint8_t)cdc::ContentType::Object ||
			section.type == (uint8_t)cdc::ContentType::Script)
		{
			ImGui::PushID(section.id);
			ImGui::SameLine();
			if (ImGui::SmallButton("Hex"))
				open({path ? Basename(path, path) : "", fname, i});
			ImGui::PopID();
		}

		if (section.type == 5) { // RenderResource
			ImGui::Text("    ");
			ImGui::SameLine();
			auto *resource = (cdc::RenderResource*)cdc::g_resolveSections[5]->GetBasePointer(section.id);
			if (auto tex = dynamic_cast<cdc::PCDX11Texture*>(resource)) {
				ImGui::Image(
					tex->createShaderResourceView2(), ImVec2(256, 256));
			}
		}
		if (section.type == 6) { // FMOD
			ImGui::PushID(section.id);
			ImGui::SameLine();
			if (ImGui::SmallButton("Play sound")) {
				((cdc::WaveSection*)cdc::g_resolveSections[6])->playSound(section.id);
			}
			ImGui::PopID();
		}
		if (section.type == 7) {
			if (section.allocFlags == 0xD) { // DTP (SoundPlex)
				ImGui::PushID(section.id);
				ImGui::SameLine();
				auto *plex = (dtp::SoundPlex*)cdc::g_resolveSections[7]->GetBasePointer(section.id);
				if (plex) {
					if (ImGui::SmallButton("Play soundplex")) {
						cdc::SOUND_StartPaused(plex, /*delay=*/ 0.0f);
					}
					if (path) {
						ImGui::SameLine();
						PathText(path);
						path = nullptr;
					}
					buildUI(plex, nullptr, /*indent=*/ "    ");
				}
				ImGui::PopID();
			}
		}
		if (section.type == 8) { // Script
			if (auto *ty = (cdc::ScriptType*)cdc::g_resolveSections[8]->GetBasePointer(section.id)) {
				if (ty->blob->m_nativeScriptName) {
					ImGui::SameLine();
					ImGui::Text(" %s", ty->blob->m_nativeScriptName);
					path = nullptr; // might want to show this, but not on the same line
				}
				ImGui::SameLine();
				ImGui::PushID(section.id);
				if (ImGui::SmallButton("Decompile")) {
					uiact.select(ty);
				}
				ImGui::PopID();
			}
		}
		if (path) {
			ImGui::SameLine();
			PathText(path);
		}
	}

	void draw(UIActions& uiact, bool *showWindow) {
		for (auto& tab : tabs)
			if (tab.causeSelect) {
				ImGui::SetNextWindowFocus();
				*showWindow = true;
				break;
			}
		if (*showWindow == false)
			return;
		ImGui::Begin("DRM Explorer", showWindow);
		auto explorerAppearing = ImGui::IsWindowAppearing();

		ImGuiTabBarFlags tab_bar_flags =
			ImGuiTabBarFlags_TabListPopupButton |
			ImGuiTabBarFlags_Reorderable |
			ImGuiTabBarFlags_AutoSelectNewTabs;
		if (ImGui::BeginTabBar("MyTabBar", tab_bar_flags)) {

			ImGuiTabItemFlags flags = ImGuiTabItemFlags_NoPushId;
			if (!navigateToDrm.empty())
				flags |= ImGuiTabItemFlags_SetSelected;
			if (ImGui::BeginTabItem("Loaded DRMs", nullptr, flags)) {
				static ImGuiTextFilter filter("-shaderlibs,");
				bool resetNavigateToDrm = true;
				ImGui::BeginChild("scrollarea", ImGui::GetContentRegionAvail(), /*border=*/false, ImGuiWindowFlags_HorizontalScrollbar);
				ImGui::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_L);
				filter.Draw();
				ImGui::SetItemDefaultFocus(); // focus the filter
				if (explorerAppearing)
					ImGui::SetKeyboardFocusHere(-1);

				for (auto& entry : drmIndex.sectionHeaders) {
					bool navigatingToHere = !navigateToDrm.empty() && navigateToDrm == entry.first;
					if (!filter.PassFilter(entry.first.c_str())) {
						if (navigatingToHere) {
							filter.Clear();
							resetNavigateToDrm = false;
							// next frame we'll get it
						}
						continue;
					}
					if (navigatingToHere)
						ImGui::SetNextItemOpen(true);
					if (ImGui::TreeNode(entry.first.c_str())) {
						uint32_t i=0;
						for (auto& section : entry.second) {
							if (navigatingToHere && navigateToSectionIndex == i)
								ImGui::SetScrollHereY(0.1f);
							sectionLine(uiact, entry.first, section, i++);
						}
						ImGui::TreePop();
					}
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
				if (resetNavigateToDrm) {
					navigateToDrm = {};
					navigateToSectionIndex = 0;
				}
			}

			for (uint32_t i=0; i<tabs.size(); i++) { // might be modified during iteration
				auto& tab = tabs[i];

				ImGui::PushID(tab.sectionIndex);
				ImGuiTabItemFlags flags = ImGuiTabItemFlags_NoPushId;
				if (tab.causeSelect) {
					flags |= ImGuiTabItemFlags_SetSelected;
					tab.causeSelect = false;
				}
				if (ImGui::BeginTabItem(tab.tabName.c_str(), &tab.open, flags)) {
					ImGui::BeginChild("scrollarea", ImGui::GetContentRegionAvail(), /*border=*/false, ImGuiWindowFlags_HorizontalScrollbar);
					if (auto it = drmIndex.sectionHeaders.find(tab.drmName); it != drmIndex.sectionHeaders.end() && tab.sectionIndex < it->second.size()) {
						cdc::DRMSectionHeader& sh = it->second[tab.sectionIndex];
						ImGui::Text("%s/%d (%x bytes)", tab.drmName.c_str(), tab.sectionIndex, sh.payloadSize);
						ImGui::SameLine();
						if (ImGui::SmallButton("show in list")) {
							navigateToDrm = tab.drmName;
							navigateToSectionIndex = tab.sectionIndex;
						}
						if (sh.type == (uint8_t)cdc::ContentType::DTPData ||
						    sh.type == (uint8_t)cdc::ContentType::Material ||
						    sh.type == (uint8_t)cdc::ContentType::Script)
							if (const char *path = DTPDataSection::GetName(sh.id))
								PathText(path);
						if (sh.type >= 16)
							ImGui::Text("Invalid type %d (TODO: grab from DRM directly rather than resolve section)", sh.type);
						else if (cdc::g_resolveSections[sh.type] == nullptr)
							ImGui::Text("No resolve receiver for type %d (TODO: grab from DRM directly)", sh.type);
						else if (void *data = drmIndex.payload(tab.drmName, tab.sectionIndex)) {
							ImGui::Text("loaded @ %p", data);
							pNavigateToOffset = &tab.navigateToOffset;
							hexdump(uiact, static_cast<const char*>(data), sh.payloadSize, 0, 0xffffffff,
								tab.sectionIndex, tab.drmName);
							pNavigateToOffset = nullptr;
						}
					} else {
						ImGui::Text("DRM is not in index");
					}
					ImGui::EndChild();
					ImGui::EndTabItem();
				}
				ImGui::PopID();
			}
			ImGui::EndTabBar();
			std::erase_if(tabs, [&](Tab& tab) { return tab.open == false; }); // begone, useless tabs
		}

		ImGui::End();
	}
} drmexplorer;

#endif

struct HackCamera : private cdc::ICamera {

	cdc::Vector cameraPosition { 0.f, 0.f, 0.f };
	cdc::Vector cameraRotation { 0.f, 0.f, 0.f };
	float forward = 0.f;
	float sideways = 0.f;
	float m_nearPlane = 40.f;
	bool walks = false; // otherwise it flies through everything
	bool crouches = false;
	cdc::Walker walker;
	bool sprints = false;
	CollisionWalkSpace walkSpace;
	PlayerCover cover;
	FallHeight fallHeight;
	float fell = 0.f; // the height, in the frame of the landing
	cdc::Vector walkerEyes { 0.f, 0.f, 0.f };
	cdc::Matrix viewMatrix = cdc::identity4x4;

	cdc::ICamera *asCamera() { return static_cast<cdc::ICamera*>(this); }

	void enable(ICamera *prevCamera) override { /* empty */ }
	void disable(ICamera *nextCamera) override { /* empty */ }
	Type getType() override { return kFree; }

	cdc::Matrix *getMatrix() override {
		cdc::Matrix rotateX   = { 1, 0, 0, 0, 0, static_cast<float>(cos(cameraRotation.x)), -static_cast<float>(sin(cameraRotation.x)), 0, 0, static_cast<float>(sin(cameraRotation.x)), static_cast<float>(cos(cameraRotation.x)), 0, 0, 0, 0, 1 };
		cdc::Matrix rotateY   = { static_cast<float>(cos(cameraRotation.y)), 0, static_cast<float>(sin(cameraRotation.y)), 0, 0, 1, 0, 0, -static_cast<float>(sin(cameraRotation.y)), 0, static_cast<float>(cos(cameraRotation.y)), 0, 0, 0, 0, 1 };
		cdc::Matrix rotateZ   = { static_cast<float>(cos(cameraRotation.z)), -static_cast<float>(sin(cameraRotation.z)), 0, 0, static_cast<float>(sin(cameraRotation.z)), static_cast<float>(cos(cameraRotation.z)), 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
		cdc::Matrix cameraTranslate = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -cameraPosition .x, -cameraPosition .y, -cameraPosition .z, 1 };
		cdc::Matrix zUpWorld = { 1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
		cdc::Matrix z180 = { -1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

		cdc::Matrix cameraRotate = rotateX * rotateZ * z180;

		// HACK: apply motion as side-effect of query
		cdc::Vector motion = cdc::Vector{
			cameraRotate.m[0][1],
			cameraRotate.m[1][1],
			cameraRotate.m[2][1]} * forward;
		motion += cdc::Vector{
			cameraRotate.m[0][0],
			cameraRotate.m[1][0],
			cameraRotate.m[2][0]} * sideways;
		cameraPosition += motion;
		forward = sideways = 0.f;

		viewMatrix = zUpWorld * cameraRotate * cameraTranslate;
		return &viewMatrix;
	}

	float getNearPlane() override { return m_nearPlane; }

	cdc::Vector3 getFeet() const {
		if (walks)
			return {walker.position.x, walker.position.y, walker.position.z};
		return {cameraPosition.x, cameraPosition.y, cameraPosition.z - cdc::walkStanding.eyes};
	}

	ArmsMovement::Player getMovement() const {
		if (!walks) // flies
			return {};
		return {std::hypot(walker.velocity.x, walker.velocity.y), sprints, walker.grounded, walker.crouched};
	}

	// Values from -1 to 1, relative to where the camera looks
	void walk(float forward, float sideways, bool sprint, bool jump, float seconds) {
		// Something else has moved the camera
		if (cameraPosition.x != walkerEyes.x || cameraPosition.y != walkerEyes.y || cameraPosition.z != walkerEyes.z) {
			walker.place(cameraPosition + cdc::Vector{0.f, 0.f, -cdc::walkStanding.eyes});
			cover.Leave();
			fallHeight.Reset();
		}
		if (jump) {
			crouches = false;
			cover.Leave();
		}
		cdc::WalkInput input;
		const float c = cosf(cameraRotation.z), s = sinf(cameraRotation.z); // as in getMatrix, without looking up or down
		input.direction = {s * forward - c * sideways, -c * forward - s * sideways, 0.f, 0.f};
		if (cover.IsIn()) { // along it, and never faster than one walks crouched
			input.direction = cover.Along(input.direction) * (walker.crouched ? 1.f : cdc::walkSpeedCrouched / cdc::walkSpeed);
			sprint = false;
		}
		input.sprint = sprints = sprint;
		input.crouch = crouches || cover.IsLow();
		input.jump = jump;
		walker.update(walkSpace, input, seconds);
		if (cover.IsIn()) { // to the wall. Along it only on the way there, as the place was that of the last frame
			const cdc::Vector way {cover.Place().x - walker.position.x, cover.Place().y - walker.position.y, 0.f, 0.f};
			const cdc::Vector along = cover.HasArrived() ? cover.Along(way) : cdc::Vector {};
			walker.slide(walkSpace, {walker.position.x + way.x - along.x, walker.position.y + way.y - along.y, 0.f, 0.f}, cdc::walkSpeed * seconds);
		}
		fell = fallHeight.Update(walker.grounded, walker.position.z);
		cameraPosition = walkerEyes = walker.eyes();
	}

	void applyMouseDelta(float x, float y) {
		cameraRotation.x -= y;
		cameraRotation.z -= x;
	}
};

#ifdef ENABLE_IMGUI

struct SpinnyUIActions : public UIActions, public HackCamera {
	cdc::IRenderTerrain *selectedRenderTerrain = 0;
	cdc::RenderMesh *selectedModel = nullptr;
	cdc::ModelBatch *selectedBatch = nullptr;
	cdc::VertexDecl *selectedVertexDecl = nullptr;
	cdc::IMaterial *selectedMaterial = nullptr;
	cdc::MaterialBlobSub *selectedSubMaterial = nullptr;
	cdc::ScriptType *selectedScriptType = nullptr;
	dtp::Intro *selectedIntro = nullptr;
	dtp::IMFRef *selectedIMFRef = nullptr;
	Instance *selectedInstance = nullptr;

	void *selectedMovable = nullptr;

	DRMExplorer *drmexplorer = nullptr;
	bool ctrlClickHint = true;

	void select(cdc::IRenderTerrain *renderTerrain) override {
		selectedModel = nullptr;
		selectedRenderTerrain = renderTerrain;
	}
	void select(cdc::RenderMesh *model) override {
		selectedModel = model;
		selectedRenderTerrain = nullptr;
	}
	void select(cdc::ModelBatch *batch) override {
		selectedBatch = batch;
	}
	void select(cdc::VertexDecl *vertexDecl) override {
		selectedVertexDecl = vertexDecl;
	}
	void select(cdc::IMaterial *material) override {
		selectedMaterial = material;
	}
	void select(cdc::MaterialBlobSub *subMaterial) override {
		selectedSubMaterial = subMaterial;
	}
	void select(cdc::ScriptType *scriptType) override {
		selectedScriptType = scriptType;
	}
	void select(dtp::Intro *intro) override {
		selectedIntro = intro;
	}
	void select(dtp::IMFRef *imfRef) override {
		selectedIMFRef = imfRef;
		selectedMovable = (void*)imfRef;
	}
	void select(Instance *instance) override {
		selectedInstance = instance;
		selectedMovable = (void*)instance;
	}

	void origin(void *ptr) override {
		cdc::DRMSectionHeader *header = nullptr;
		LoadedSection *loaded;
		ptrdiff_t offset = 0;

		if (!ImGui::IsItemHovered())
			return;
		if (!locate(ptr, header, offset, &loaded))
			return;

		ImGui::BeginTooltip();

		const char *tyname = header->type < 16 ? sectionTypeNames[header->type] : "";
		ImGui::Text("%p: %s %05x", ptr, tyname, header->id);

		const char *basename = nullptr;
		if (header->type == (uint8_t)cdc::ContentType::DTPData ||
			header->type == (uint8_t)cdc::ContentType::Material ||
			header->type == (uint8_t)cdc::ContentType::Script)
		{
			const char *dtpPath = DTPDataSection::GetName(header->id);
			ImGui::SameLine();
			basename = PathText(dtpPath);
		}

		if (offset > 0) {
			ImGui::SameLine();
			ImGui::Text("+ 0x%x", offset);
		}

		if (ctrlClickHint)
			ImGui::TextDisabled("(Ctrl-Click to open hexdump)");

		ImGui::EndTooltip();

		if (ImGui::IsKeyPressed(ImGuiKey_MouseLeft) &&
			ImGui::IsKeyDown(ImGuiKey_ModCtrl))
		{
			DRMExplorer::Tab newTab {
				basename ? basename : std::string(),
				*loaded->drmPath,
				loaded->sectionIndex,
				uint32_t(offset)
			};
			drmexplorer->open(newTab);
			ctrlClickHint = false;
		}
	}

	cdc::Vector getToolPosition() override {
		return cameraPosition + cdc::Vector{
			viewMatrix.m[0][2],
			viewMatrix.m[1][2],
			viewMatrix.m[2][2]} * 300.f;
	}

	cdc::Vector getCameraPosition() override {
		return cameraPosition;
	}

	void camTeleport(cdc::Vector target) override {
		cameraPosition = target;
	}

	void camTeleport(cdc::Vector target, float yaw) override {
		// yaw 0 = looking along Y positive
		// this matches rotations on player spawns
		cameraPosition = target;
		cameraRotation.z = yaw;
	}

	void camOrbit(cdc::Vector target, float radius) override {
		cameraPosition = target;
		// TODO
	}
};

#endif

static bool reportSceneFrame(ID3D11Device *device, ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned pass) {
	ID3D11Texture2D *source = nullptr;
	if (!resource || FAILED(resource->QueryInterface(IID_PPV_ARGS(&source)))) return false;
	D3D11_TEXTURE2D_DESC desc;
	source->GetDesc(&desc);
	desc.Usage = D3D11_USAGE_STAGING;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	desc.BindFlags = 0;
	desc.MiscFlags = 0;
	ID3D11Texture2D *staging = nullptr;
	if (desc.SampleDesc.Count != 1 || (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
		desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) ||
		FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) {
		source->Release();
		return false;
	}
	context->CopyResource(staging, source);
	source->Release();
	D3D11_MAPPED_SUBRESOURCE mapped;
	bool success = SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped));
	if (success) {
		uint64_t checksum = 14695981039346656037ull;
		uint32_t minColor = UINT32_MAX, maxColor = 0;
		const char *capture = std::getenv("ICARUS_SCENE_CAPTURE");
		std::unique_ptr<FILE, decltype(&std::fclose)> output(nullptr, &std::fclose);
		std::vector<uint8_t> rgb;
		if (capture) {
			const auto path = std::string(capture) + "." + std::to_string(pass) + ".ppm";
			output.reset(std::fopen(path.c_str(), "wb"));
			if (output) {
				std::fprintf(output.get(), "P6\n%u %u\n255\n", desc.Width, desc.Height);
				rgb.resize(size_t(desc.Width) * 3);
			}
		}
		for (uint32_t y = 0; y < desc.Height; ++y) {
			const auto *row = static_cast<const uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch;
			for (uint32_t x = 0; x < desc.Width; ++x) {
				uint32_t color = uint32_t(row[4*x]) | uint32_t(row[4*x+1]) << 8 | uint32_t(row[4*x+2]) << 16;
				minColor = std::min(minColor, color);
				maxColor = std::max(maxColor, color);
				for (uint32_t channel = 0; channel < 3; ++channel) {
					checksum = (checksum ^ row[4*x + channel]) * 1099511628211ull;
					if (output) {
						const auto sourceChannel = desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM ? 2 - channel : channel;
						rgb[3*x + channel] = row[4*x + sourceChannel];
					}
				}
			}
			if (output) std::fwrite(rgb.data(), 1, rgb.size(), output.get());
		}
		context->Unmap(staging, 0);
		std::fprintf(stderr, "Scene smoke frame %ux%u RGB checksum %016llx, color range %06x-%06x\n",
			desc.Width, desc.Height, static_cast<unsigned long long>(checksum), minColor, maxColor);
		if (capture && (!output || std::fflush(output.get()) || std::ferror(output.get()))) success = false;
	}
	staging->Release();
	return success;
}

static void reportSceneResources(const cdc::PCDX11RenderDevice& renderDevice, const char *phase, unsigned pass) {
	std::fprintf(stderr, "Scene smoke %s %u: DRM cache %zu, instances %zu", phase, pass,
		cdc::ResolveObject::cachedCount(), InstanceManager::s_instances.size());
	std::fprintf(stderr, ", static vertex ranges %zu across %zu pages, index ranges %zu across %zu pages",
		renderDevice.m_pStaticVertexPool->m_liveAllocations, renderDevice.m_pStaticVertexPool->m_buffers.size(),
		renderDevice.m_pStaticIndexPool->m_liveAllocations, renderDevice.m_pStaticIndexPool->m_buffers.size());
#ifdef _WIN32
	PROCESS_MEMORY_COUNTERS_EX memory{};
	if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
		std::fprintf(stderr, ", private KiB %zu, working set KiB %zu",
			size_t(memory.PrivateUsage / 1024), size_t(memory.WorkingSetSize / 1024));
#endif
	std::fputc('\n', stderr);
}

int spinnyCube(HWND window,
	ID3D11Device *baseDevice,
	ID3D11DeviceContext *baseDeviceContext,
	const char *startScene) {

	localstr_set_language(language_english, language_default);
	registerPopupHandler();

	InitHalton(0, 2);
	InitHalton(1, 3);
	InitHalton(2, 5);

	for (unsigned i=0; i<32; i++)
		printf("halton[%d] = %f %f %f\n", i, halton[i].x, halton[i].y, halton[i].z);

	std::unique_ptr<cdc::PCMouseKeyboard> mouseKeyboard(cdc::PCMouseKeyboard::create(window));
	cdc::InputSystem inputSystem(0);
	inputSystem.AddProducer(mouseKeyboard.get());
	cdc::g_inputSystems[0] = &inputSystem;

	auto renderDevice = static_cast<cdc::PCDX11RenderDevice*>(cdc::g_renderDevice);
	uint32_t coronasIndex = renderDevice->addPass(cdc::kRegularPass, 0x6500, 2, /*5*/ cdc::kRenderFunctionTranslucent);
	coronasPass = 1 << coronasIndex;
	renderDevice->renderPasses.setRenderPassDebugName(coronasIndex,  "Coronas");

	///////////////////////////////////////////////////////////////////////////////////////////////

	ID3D11Device1* device;

	baseDevice->QueryInterface(__uuidof(ID3D11Device1), reinterpret_cast<void**>(&device));

	ID3D11DeviceContext1* deviceContext;

	baseDeviceContext->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(&deviceContext));

	///////////////////////////////////////////////////////////////////////////////////////////////

	cdc::PCDX11RenderContext *renderContext = renderDevice->getRenderContextAny();
	renderContext->internalCreate();

	///////////////////////////////////////////////////////////////////////////////////////////////

	D3D11_TEXTURE2D_DESC depthBufferDesc;
	renderContext->frameBuffer->GetDesc(&depthBufferDesc); // base on framebuffer properties

	{
		cdc::PCDX11RenderTarget& cdcRenderTarget = *renderContext->renderTarget2C;
		cdc::PCDX11DepthBuffer& cdcDepthBuffer = *renderContext->depthBuffer;
		cdcDepthBuffer.renderTexture.sampleCount = depthBufferDesc.SampleDesc.Count;
		cdcDepthBuffer.renderTexture.sampleQuality = depthBufferDesc.SampleDesc.Quality;

		cdcRenderTarget.getRenderTexture11()->createRenderTargetView();
		cdcDepthBuffer.renderTexture.createDepthStencilView();

		// do not keep the cdcRenderTarget and cdcDepthBuffer references around
		// these objects get destroyed on window resize
	}

	///////////////////////////////////////////////////////////////////////////////////////////////

#if ENABLE_IMGUI
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	ImGui::StyleColorsDark();
#ifdef _WIN32
	ImGui_ImplWin32_Init(window);
#else
	ImGui_ImplSDL3_InitForSDLRenderer((SDL_Window*)window, nullptr);
#endif
	ImGui_ImplDX11_Init(baseDevice, baseDeviceContext);
#endif

	///////////////////////////////////////////////////////////////////////////////////////////////

	ID3D11BlendState1* keepAlphaBlend = NULL;

	D3D11_BLEND_DESC1 BlendState;
	memset(&BlendState, 0, sizeof(D3D11_BLEND_DESC1));
	BlendState.AlphaToCoverageEnable = false;
	BlendState.IndependentBlendEnable = false;
	BlendState.RenderTarget[0].BlendEnable = true;
	BlendState.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
	BlendState.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
	BlendState.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	BlendState.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; // ignore shader
	BlendState.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; // keep RT value
	BlendState.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	BlendState.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	device->CreateBlendState1(&BlendState, &keepAlphaBlend);

	///////////////////////////////////////////////////////////////////////////////////////////////

	cdc::PCDX11StateManager stateManager(deviceContext, device);
	stateManager.internalCreate();
	cdc::deviceManager->stateManager = &stateManager; // hack

	auto bottleIndex = cdc::objectIdByName("alc_beer_bottle_a");
	cdc::requestObjectNormal(bottleIndex);

	auto lightIndex = cdc::objectIdByName("deferred_fast_omni_diffuse");
	cdc::requestObjectNormal(lightIndex);

	// see below for why
	auto obj3 = cdc::ResolveObject::create(
		"pc-w\\shaderlibs\\deferred_fast_omni_diffusemt_79464a5e59514c7f_dx11.drm",
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		0,
		cdc::FileRequest::NORMAL
	);
	auto obj4 = cdc::ResolveObject::create(
		"pc-w\\s_scn_det_sarifhq_rail_tutorial_barrettintro_det_sarifhq_rail_tutorial.drm",
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		0,
		cdc::FileRequest::NORMAL
	);

	auto obj5 = cdc::ResolveObject::create(
		"pc-w\\globaloutershell.drm",
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		0,
		cdc::FileRequest::NORMAL
	);

	auto globalLoadingResolveObject = cdc::ResolveObject::create(
		"pc-w\\globalloading.drm",
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		0,
		cdc::FileRequest::NORMAL
	);

	auto emailDatabase = cdc::ResolveObject::create(
		"pc-w\\email_database.drm",
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		0,
		cdc::FileRequest::NORMAL
	);
	auto ireaderDatabase = cdc::ResolveObject::create(
		"pc-w\\ireader_database.drm",
		nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
		0, cdc::FileRequest::NORMAL
	);

	cdc::archiveFileSystem_default->processAll();

	cdc::ResolveSection *objectSection = cdc::g_resolveSections[11];
	cdc::Object *bottleObject = (cdc::Object*)objectSection->GetBasePointer(objectSection->FindResource(0x04a8));
	printf("have bottle object: %p\n", bottleObject);

	// unrelated: get the name of the first map in the game
	printf("first map is: %s\n", globalDatabase->newGameMap);
	const auto defaultScripts = getDefaultScripts(cdc::getByObjectListIndex(cdc::objectIdByName("generalbank")));
	cdc::ScriptManager::s_instance->defaultUnitType = defaultScripts.unit;
	cdc::ScriptManager::s_instance->defaultInstanceType = defaultScripts.instance;
	cdc::ScriptManager::s_instance->globalsType = defaultScripts.globals;
	cdc::ScriptManager::s_instance->scriptingType = getControllerFactory(cdc::getByObjectListIndex(cdc::objectIdByName("globalscripting")));

	auto bottleTexture = (cdc::PCDX11Texture*)cdc::g_resolveSections[5]->GetBasePointer(0x0396);
	printf("have bottle cdc texture: %p\n", bottleTexture);
	bottleTexture->awaitResource();
	printf("have bottle d3d texture: %p\n", bottleTexture->d3dTexture128);

	// create the other four textures
	((cdc::PCDX11Texture*)cdc::g_resolveSections[5]->GetBasePointer(0x0395))->awaitResource();
	((cdc::PCDX11Texture*)cdc::g_resolveSections[5]->GetBasePointer(0x005b))->awaitResource();
	((cdc::PCDX11Texture*)cdc::g_resolveSections[5]->GetBasePointer(0x0061))->awaitResource();

	auto bottleRenderModel_direct = (cdc::PCDX11RenderModel*)cdc::g_resolveSections[12]->GetBasePointer(0xA301);
	auto bottleRenderModel = (cdc::PCDX11RenderModel*)bottleObject->models[0]->renderMesh;


	printf("have bottle cdc render model: %p (directly)\n", bottleRenderModel_direct);
	printf("have bottle cdc render model: %p (via object)\n", bottleRenderModel);
	printf("have bottle cdc mesh blob: %p\n", bottleRenderModel->getMesh());

	for (uint32_t i = 0; i < bottleRenderModel->numPrimGroups; i++)
		printf("  bottle->tab0Ext128Byte[i].material = %p\n", bottleRenderModel->tab0Ext128Byte[i].material);

	RMIDrawableBase rmiDrawable(bottleRenderModel);

	// auto sceneCube = g_scene->CreateEntity();
	// sceneCube->setDrawable(&rmiDrawable);
	// sceneCube->setCellGroup(g_scene->GetCellGroup(0));

	// cdc::RenderModelInstance *bottleRenderModelInstance =
	// 	renderDevice->createRenderModelInstance(bottleRenderModel);

	cdc::PrimitiveContext::State primState {
		/* m_flags= */          0,           // dummy value
		/* m_depthBoundsMin= */ 0.f,         // dummy value
		/* m_depthBoundsMax= */ 99999999.f,  // dummy value
		/* m_pMaterial= */      bottleRenderModel->primGroups[0].material,
		/* vertexBuffer= */     bottleRenderModel->modelBatches[0].staticVertexBuffer,
		/* m_pVertexDecl= */    (cdc::VertexDecl*) bottleRenderModel->modelBatches[0].format,
		/* indexBuffer= */      bottleRenderModel->indexBuffer,
		/* instanceParams= */   nullptr,     // dummy value
		/* scaleformData= */    nullptr,
		/* ptr24_x10= */        nullptr,
		/* m_pWorldMatrix= */   &cdc::identity4x4,
		/* m_pProjectionOverrideMatrix= */ nullptr,
		/* ptr30_x10= */        nullptr,
		/* ptr34_x10= */        nullptr
	};

	// cdc::PrimitiveInfo primInfo(0, bottleRenderModel->primGroups[0].triangleCount, false);

	// cdc::PCDX11NGAPrimitive ngaPrim(
	// 	&primState,
	// 	&primInfo,
	// 	bottleRenderModel->primGroups[0].startIndex,
	// 	/* sortKey= */ 0.f,
	// 	static_cast<cdc::PCDX11Material*>(primState.m_pMaterial),
	// 	renderDevice);

	///////////////////////////////////////////////////////////////////////////////////////////////

	// for some reason deferred_fast_omni_diffuse.drm depends on shaderlibs/decal_853189b19db6f909_dx11.drm
	// when it should be using a shader from shaderlibs/decal_853189b19db6f909_dx11.drm
	// namely section 5: ShaderLib 0 cd2 unk6:2ce3 DX11 (4f38 bytes)
	//
	// one of the few materials referencing this shaderlib is
	// s_scn_det_sarifhq_rail_tutorial_barrettintro_det_sarifhq_rail_tutorial.drm/7: Material 12 a4 unk6:7a84 DX11 (7e0 bytes)


	cdc::Object *lightObject = (cdc::Object*)objectSection->GetBasePointer(objectSection->FindResource(lightIndex));
	printf("have light object: %p\n", lightObject);

	auto lightRenderModel = (cdc::PCDX11RenderModel*)lightObject->models[0]->renderMesh;
	printf("have light cdc render model: %p (via object)\n", lightRenderModel);

	((cdc::PCDX11Texture*)cdc::g_resolveSections[5]->GetBasePointer(0x0061))->awaitResource();
	((cdc::PCDX11Texture*)cdc::g_resolveSections[5]->GetBasePointer(0x014c))->awaitResource();

	auto lightMaterial = (cdc::PCDX11Material*)cdc::g_resolveSections[10]->GetBasePointer(0x00a4);
	printf("have light material (from scenario drm): %p\n", lightMaterial);

	// patch light material
	for (uint32_t i = 0; i < lightRenderModel->numPrimGroups; i++)
		lightRenderModel->tab0Ext128Byte[i].material = lightMaterial;

	cdc::RenderModelInstance *lightRenderModelInstance =
		renderDevice->createRenderModelInstance(lightRenderModel);

	cdc::Vector4 *lightInstanceParams = static_cast<cdc::CommonRenderModelInstance*>(lightRenderModelInstance)->accessInstanceData()->instanceParams;
	// taken from a random light draw in renderdoc
	float lightRadius = 2.0f;
	float invLightRadius = 1.0f / lightRadius;
	lightInstanceParams[0] = cdc::Vector4{1.0, 1.0, 2.0, 1.0}; // .xyz = viewspace light position perhaps
	lightInstanceParams[1] = cdc::Vector4{0.88235, 0.7098, 0.3451, 0.00}; // .xyz = light color
	lightInstanceParams[2] = cdc::Vector4{invLightRadius, invLightRadius, invLightRadius, 1.00}; // .x = 1/radius
	lightInstanceParams[3] = cdc::Vector4{0.80, 0.00, 0.00, 0.00}; // .x= light scale

	///////////////////////////////////////////////////////////////////////////////////////////////

	D3D11_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(depthBufferDesc.Width), static_cast<float>(depthBufferDesc.Height), 0.0f, 1.0f };

	///////////////////////////////////////////////////////////////////////////////////////////////

	float w = viewport.Width / viewport.Height; // width (aspect ratio)
	float h = 1.0f;                             // height
	float n = 40.0f;                            // near
	float f = 100000.0f;                        // far

	float scale = 1.f;
	cdc::Vector modelScale       = { scale, scale, scale };
	cdc::Vector modelTranslation = { 0.0f, 60.0f, 0.0f };

	bool mouseLook = false;
	bool videoInput = false;
	bool useFrustumCulling = true;
	bool drawStreamGroups = true;
	bool drawCellMeshes = true;
	bool drawCellBoxes = false;
	bool pointlessCopy = true;
	int showTempBuffer = -1;

	///////////////////////////////////////////////////////////////////////////////////////////////

#if ENABLE_IMGUI
	SpinnyUIActions uiact;
	HackCamera& camera = uiact;
#else
	HackCamera camera; 
#endif

	CameraManager cameraManager;
	cameraManager.activeCamera = camera.asCamera();
	camera.m_nearPlane = n;
	camera.cameraRotation.z = -3.141592654f; // look along positive Y

	///////////////////////////////////////////////////////////////////////////////////////////////

	cdc::RenderViewport renderViewport;
	renderViewport.nearz = cameraManager.getNearPlane();
	renderViewport.farz = f;
	renderViewport.fov = 0.925f;
	renderViewport.aspect = w;
	renderViewport.mask = 0x718A | coronasPass | 1 << cdc::kPassIndexHighlight; // pass 14, 12. 13, 1, 8, 7, coronas and highlights
	// pass 14 non-normal depth (for lines)
	// pass 12 normals
	// pass 13 deferred shading
	// pass 1 composite
	// pass 3 translucent
	// pass 8 runs last and is where I put imgui since it messes with the render state*
	// pass 7 predator (lensflares)
	//
	// *since imgui runs after post-processing now it doesn't have to worry about pass ordering

	ImGuiDrawable imGuiDrawable;

	const auto [globalLoading, ppEffects] = getGlobalLoading(globalLoadingResolveObject);
	if (!globalLoading)
		exit(1); // the game can't run without it
	WEAPON_Initialize(*globalLoading);

	///////////////////////////////////////////////////////////////////////////////////////////////

	auto *dc = cdc::deviceManager->getDisplayConfig();

#if ENABLE_IMGUI
	bool loadedSarifHQ = false;
	bool showDrawablesWindow = false;
	bool showFilesystemWindow = false;
	bool showObjectsWindow = false;
	uiact.drmexplorer = &drmexplorer;
	bool showDRMWindow = false;
	bool showUnitsWindow = false;
	bool showLoadedUnitsWindow = false;
	bool showStringsWindow = false;
	bool showLogicInputs = false;
	bool showScaleformStringsWindow = false;
	bool showAnimationsWindow = false;
	bool showObjectivesWindow = false;
    Mission* selectedMission=nullptr;
	bool showPostProcessingWindow = false;
	bool showAugmentations = false;
	bool showInventory = false;
	bool showIntroButtons = true;
	bool showIntroButtonsIMF = true;
	bool useFallbackParams = false;
	bool editorMode = false;
	std::vector<std::pair<void*, cdc::PCDX11RenderDevice::RenderList*>> captures { { nullptr, nullptr } };
	uint32_t selectedCapture = 0;

	struct PPToggle {
		const char *name;
		dtp::PPActiveSet *set;
		bool active = false;
	} pptoggles[] = {
		{"cinefx", globalLoading->pp_cinefx},
		{"animation", globalLoading->pp_animation},
		{"scaleform", globalLoading->pp_scaleform},
		{"health", globalLoading->pp_health},
		{"concussion", globalLoading->pp_concussion},
		{"gas", globalLoading->pp_gas},
		{"alcohol", globalLoading->pp_alcohol},
		{"emp", globalLoading->pp_emp},
		{"gamemenu", globalLoading->pp_gamemenu},
		{"xray", globalLoading->pp_xray},
		{"x1C0", globalLoading->pp_1C0} // nothing there
	};

#ifdef _WIN32
	ImGui_ImplWin32_Arrow = (HCURSOR)yellowCursor;
#endif

	cdc::ScriptType *mainMenuScriptType =
		(cdc::ScriptType*)cdc::g_resolveSections[8]->GetBasePointer(0x154a7); // pc-w/globaloutershell.drm section 0xb7
	NsMainMenuMovieController mainMenuMovieController(mainMenuScriptType);
	cdc::GCPtr<NsMainMenuMovieController> keepControllerAlive(&mainMenuMovieController); // garbage collected else

	ScaleformMovieInstance mainMenuInstance(&mainMenuMovie);
	mainMenuInstance.m_controllerArray.push_back(&mainMenuMovieController);
	mainMenuMovieController.movieInstance = &mainMenuInstance;
	mainMenuInstance.init();
#else
	mouseLook = true;
	mouseKeyboard->setCursorGrab(true);
#endif

	ObjectiveManager& objectiveManager = *PlayerPair::s_pair->getPlayer0()->objectiveManager;
	InventoryContainer inventoryContainer(6, 6);
	AugmentationSystem augmentationSystem; // expects globalplayerinfo to be loaded

	std::unordered_map<cdc::IRenderTerrain*, std::unique_ptr<cdc::CommonRenderTerrainInstance>> renderTerrainInstances;

	const char *smokeScene = std::getenv("ICARUS_SCENE_SMOKE");
	const char *sceneName = startScene ? startScene : smokeScene;
	bool mainMenuActive = !sceneName;
    icarus::movie::SettingsStore settingsStore;
    // Automatic runs have to behave the same whatever the player has chosen
    const bool automatic=std::getenv("ICARUS_SCENE_SMOKE")||std::getenv("ICARUS_SCENE_CYCLES")||std::getenv("ICARUS_MENU_SMOKE");
    if((!automatic||std::getenv("ICARUS_SETTINGS_FILE"))&&!settingsStore.load(icarus::movie::SettingsStore::defaultPath()))std::fprintf(stderr,"Settings load: %s\n",settingsStore.error.c_str());
    auto& settings=settingsStore.values;
	icarus::ui::DisplayAdjustment displayAdjustment;
	bool displayAdjustmentFailed = false;
	bool gamePaused = false;
	float deadSeconds = 0.f; // since the player died
	bool fromCheckpoint = false; // the level is loaded again because of that
	const char *menuSmoke = std::getenv("ICARUS_MENU_SMOKE");
	const bool bootVideoSmoke = menuSmoke && !std::strcmp(menuSmoke, "idle") &&
		std::getenv("ICARUS_VIDEO_SMOKE") && !std::strcmp(std::getenv("ICARUS_VIDEO_SMOKE"), "boot");
	const bool firstLevelTrace=menuSmoke&&!std::strcmp(menuSmoke,"first-level");
	const bool fullVideoSmoke=firstLevelTrace&&std::getenv("ICARUS_VIDEO_SMOKE")&&
		!std::strcmp(std::getenv("ICARUS_VIDEO_SMOKE"),"full");
	float traceTargetX=0,traceTargetY=0;char traceExtra=0;
	const char* traceWalk=firstLevelTrace?std::getenv("ICARUS_FIRST_LEVEL_WALK_TO"):nullptr;
	const bool traceWalkEnabled=traceWalk&&std::sscanf(traceWalk,"%f,%f%c",&traceTargetX,&traceTargetY,&traceExtra)==2&&std::isfinite(traceTargetX)&&std::isfinite(traceTargetY);
	if(traceWalk&&!traceWalkEnabled){std::fprintf(stderr,"ICARUS_FIRST_LEVEL_WALK_TO requires finite x,y\n");return 2;}
	float traceViaX=0,traceViaY=0;traceExtra=0;
	const char* traceVia=firstLevelTrace?std::getenv("ICARUS_FIRST_LEVEL_WALK_VIA"):nullptr;
	const bool traceViaEnabled=traceVia&&std::sscanf(traceVia,"%f,%f%c",&traceViaX,&traceViaY,&traceExtra)==2&&std::isfinite(traceViaX)&&std::isfinite(traceViaY);
	if(traceVia&&(!traceWalkEnabled||!traceViaEnabled)){std::fprintf(stderr,"ICARUS_FIRST_LEVEL_WALK_VIA requires WALK_TO and finite x,y\n");return 2;}
	bool traceWalkReached=false,traceViaReached=false;
	const bool displaySmoke = menuSmoke && std::getenv("ICARUS_DISPLAY_SMOKE");
	bool promptFound=false,promptLost=false;
    const bool journalSmoke=menuSmoke&&!std::strcmp(menuSmoke,"objectives");
    unsigned journalFrames=0,journalRounds=0;
    std::string missionKeyboardInitial;
    bool journalFixtureActivated=false;
    unsigned menuFrames = 0, menuWorldFrames = 0, pauseTestFrames = 0, titleFrames=0, pauseRounds=0, titleReturns=0;
    const bool pauseSmoke=menuSmoke&&(!std::strcmp(menuSmoke,"pause")||!std::strcmp(menuSmoke,"pause-title")||!std::strcmp(menuSmoke,"pause-exit")||!std::strcmp(menuSmoke,"pause-cancel")||!std::strcmp(menuSmoke,"pause-mouse"));
	if (menuSmoke && (sceneName || (std::strcmp(menuSmoke, "idle") && std::strcmp(menuSmoke, "newgame") && std::strcmp(menuSmoke, "exit") && std::strcmp(menuSmoke, "back") && !pauseSmoke && std::strcmp(menuSmoke,"prompt")&&!journalSmoke&&!firstLevelTrace))) {
		std::fprintf(stderr, "ICARUS_MENU_SMOKE requires startup without a scene and idle/newgame/exit/back/pause\n");
		return 2;
	}
#if ENABLE_IMGUI
	auto movieMenu=std::make_unique<icarus::movie::EngineMenu>();
	std::unique_ptr<icarus::movie::EngineMenu> pauseMovie;
	std::unique_ptr<icarus::movie::EngineMenu> objectivesMovie;
	std::unique_ptr<icarus::movie::EngineMenu> hudReticle;
	std::unique_ptr<icarus::movie::EngineMenu> hudHealth;
	std::unique_ptr<icarus::movie::EngineMenu> hudSubtitles;
	std::unique_ptr<icarus::movie::EngineMenu> hudUse;
	std::unique_ptr<TutorialHud> tutorial; // that a script offers. The game is paused while the player watches it
	std::unique_ptr<icarus::movie::EngineMenu> keypadMovie; // open while the player uses a keypad or reads
	std::pair<uint32_t, uint32_t> keypadOwner; // object and section
	uint32_t keypadShows = 0; // the movie, a computer has several in turn
	DeviceScreen deviceScreen; // the same keypad in the world
	bool hudAttempted=false;
	bool healthHudReported=false;
    bool objectivesOpen=false,objectivesFallback=false,objectivesPreviousMouseLook=true;
    icarus::ui::ObjectivesView objectivesView;
	if (mainMenuActive) movieMenu->initialize(renderDevice->getD3DDeviceContext(),false,0,&settings);
#endif
	const char *cycles = std::getenv("ICARUS_SCENE_CYCLES");
	unsigned smokeCycles = smokeScene ? 2 : 0;
	if (cycles) {
		char *end = nullptr;
		const auto parsed = std::strtoul(cycles, &end, 10);
		if (!sceneName || !parsed || !*cycles || *end || cycles[0] == '-' || parsed >= UINT32_MAX) {
			std::fprintf(stderr, "ICARUS_SCENE_CYCLES requires a scene and a positive cycle count\n");
			return 2;
		}
		smokeCycles = static_cast<unsigned>(parsed);
	}
	const bool smoke = smokeCycles != 0;
	unsigned smokeFrameLimit = 5;
	if (const char *frames = std::getenv("ICARUS_SCENE_FRAMES")) {
		char *end = nullptr;
		const auto parsed = std::strtoul(frames, &end, 10);
		if (!smoke || !parsed || !*frames || *end || frames[0] == '-' || parsed > 10000) {
			std::fprintf(stderr, "ICARUS_SCENE_FRAMES requires scene smoke and a frame count from 1 to 10000\n");
			return 2;
		}
		smokeFrameLimit = static_cast<unsigned>(parsed);
	}
	// Automatic runs leave out static scenery unless ICARUS_SCENE_SCENERY is 1. With "all" they also
	// draw what is outside of the view. ICARUS_SCENE_VIEW is spawn, to look from where the player
	// starts, or x,y,z with an optional yaw and pitch in degrees.
	const char *scenery = std::getenv("ICARUS_SCENE_SCENERY"), *sceneView = std::getenv("ICARUS_SCENE_VIEW");
	float viewAt[5]{};
	const bool placedView = sceneView && std::sscanf(sceneView, "%f,%f,%f,%f,%f",
		&viewAt[0], &viewAt[1], &viewAt[2], &viewAt[3], &viewAt[4]) >= 3;
	if ((scenery && std::strcmp(scenery, "0") && std::strcmp(scenery, "1") && std::strcmp(scenery, "all")) ||
		(sceneView && !placedView && std::strcmp(sceneView, "spawn"))) {
		std::fprintf(stderr, "ICARUS_SCENE_SCENERY has to be 0, 1 or all, and ICARUS_SCENE_VIEW spawn or x,y,z,yaw,pitch\n");
		return 2;
	}
	const bool showScenery = !smoke || (scenery && std::strcmp(scenery, "0"));
	const bool viewSpawn = !smoke || sceneView;
	if (smoke && scenery && !std::strcmp(scenery, "all")) useFrustumCulling = false;
	uint32_t sceneryDrawn = 0;
	StreamUnit *startupUnit = nullptr;
	// A level that is loaded directly has no story behind it. The chooser of the developers fills
	// it, with the first chapter unless ICARUS_CHAPTER says otherwise (0 for none). New Game has no
	// chapter, but needs the master unit too: scripts of a level use objects in it. Automatic runs
	// are left alone, except for the trace of New Game.
	int chapter = 0, chapterTries = 0;
	StreamUnit *masterUnit = nullptr;
	unsigned smokeFrames = 0;
	unsigned smokeLoads = 0;
	bool fullVideoSeen = false;
	int exitCode = 0;
	if (!automatic || std::getenv("ICARUS_VIDEO_SMOKE"))
		icarus::video::initialize(renderDevice->getD3DDeviceContext());
	if (mainMenuActive && (!automatic || bootVideoSmoke))
		icarus::video::playBootLogo();
	if (smoke) {
		const auto ready = std::count_if(pickupDatabase.begin(), pickupDatabase.end(),
			[](uint32_t id) { return cdc::getDtp<dtp::Pickup>(id) != nullptr; });
		std::fprintf(stderr, "Scene smoke pickups available %zu/%zu\n", static_cast<size_t>(ready), pickupDatabase.size());
	}

	auto previousFrameTime = std::chrono::steady_clock::now();
	cdc::GameShell::UpdateLoop(0.5);
	if (smoke) reportSceneResources(*renderDevice, "baseline", 0);

	// The object of the player is where the camera stands or flies, and looks the same way.
	// It is not drawn, because the view is from inside its head.
	auto placePlayer = [&camera] {
		auto *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
		Instance *instance = player ? player->instance : nullptr;
		if (!instance || !instance->instanceDrawable) return;
		static_cast<cdc::InstanceDrawable*>(instance->instanceDrawable)->EnableNoDraw();
		cdc::Euler rotation = instance->rotation;
		rotation.z = camera.cameraRotation.z;
		cdc::G2Instance_Place(instance, camera.getFeet(), rotation);
	};

	while (true)
	{
		const auto frameTime = std::chrono::steady_clock::now();
		const float frameSeconds = firstLevelTrace&&!mainMenuActive ? 1.f/30.f : std::clamp(
			std::chrono::duration<float>(frameTime - previousFrameTime).count(), 0.0f, 0.25f);
        settingsStore.tick(frameSeconds);
        cdc::SetAudioBusGain(cdc::AudioBus::Effects,float(settings.value("SFXVolume")/128));
        cdc::SetAudioBusGain(cdc::AudioBus::Music,float(settings.value("MusicVolume")/128));
        cdc::SetAudioBusGain(cdc::AudioBus::Dialog,float(settings.value("DialogVolume")/128));
		previousFrameTime = frameTime;
		cdc::GameShell::UpdateLoop(gamePaused ? 0.f : frameSeconds * 30.0f);
		const auto menuAction = Gameloop::ConsumeMainMenuAction();
		if (menuAction == Gameloop::MainMenuAction::ExitGame) {
            if(menuSmoke&&!std::strcmp(menuSmoke,"pause-mouse")&&pauseTestFrames<180){std::fprintf(stderr,"Menu smoke: cancel incorrectly exited\n");exitCode=1;}
			if (menuSmoke) std::fprintf(stderr, "Menu smoke: ExitGame received at frame %u, %u sounds started\n", menuFrames, movieMenu->soundsStarted);
			goto end;
		}
        // Called at the start of a frame, after the last UI/world submission.
        const auto leaveLevel=[&]{
            icarus::video::shutdown();
            if (!automatic || std::getenv("ICARUS_VIDEO_SMOKE"))
                icarus::video::initialize(renderDevice->getD3DDeviceContext());
            renderTerrainInstances.clear();
            WEAPON_LeaveLevel();
            OBJECTPARTICLES_LeaveLevel();
            ENEMY_Pause();
            SEQUENCER_Destroy();
			SCENARIO_Destroy();
            Subtitles::Get().Clear();
            STREAM_DumpAllLevels(-1,false);
            STREAM_FreeResources();
            startupUnit=nullptr;masterUnit=nullptr;chapter=0;chapterTries=0;
#if ENABLE_IMGUI
            uiact.selectedRenderTerrain=nullptr;uiact.selectedModel=nullptr;uiact.selectedBatch=nullptr;uiact.selectedVertexDecl=nullptr;
            uiact.selectedMaterial=nullptr;uiact.selectedSubMaterial=nullptr;uiact.selectedScriptType=nullptr;
            uiact.selectedIntro=nullptr;uiact.selectedIMFRef=nullptr;uiact.selectedInstance=nullptr;uiact.selectedMovable=nullptr;
#endif
        };
        // Scripts ask for another level. Objectives, equipment and sticky values come along
        if (LevelChange change; startupUnit && !mainMenuActive && menuAction != Gameloop::MainMenuAction::ReturnToTitle && GAME_TakeLevelChange(change)) {
            const char *name = unitNameById(change.unit);
            if (smoke || !STREAM_LevelExists(name))
                std::fprintf(stderr, "Level change: %s %u (%s), so the player stays\n", smoke ? "not in this run, to unit" : "cannot find unit", change.unit, name ? name : "no name");
            else {
                std::fprintf(stderr, "Level change: to %s, spawn point %x\n", name, change.spawnPoint);
                leaveLevel();
                sceneName = name;
                STREAM_SetSpawnPoint(change.spawnPoint);
            }
        }
        // Back to the last checkpoint, like retail to the last save
        if (auto* health = startupUnit && !mainMenuActive ? HEALTH_Of(PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer()->instance : nullptr) : nullptr; !health || !health->IsDead()) {
            deadSeconds = 0.f;
            if (startupUnit && !mainMenuActive && !gamePaused)
                CHECKPOINT_Update(frameSeconds, {camera.getFeet(), camera.cameraRotation.z, camera.crouches}, !camera.walks || camera.walker.grounded);
        }
        else if (!gamePaused && menuAction != Gameloop::MainMenuAction::ReturnToTitle) {
            if (deadSeconds == 0.f) {
                GAME_LockPlayer(true); // until the level is left
                GAME_Fade(true, 1.5f);
            }
            deadSeconds += std::max(frameSeconds, 0.001f);
            if (deadSeconds > 3.f) {
                std::fprintf(stderr, "Health: back to the last checkpoint of %s\n", sceneName);
                leaveLevel();
                CHECKPOINT_RestorePlayer();
                fromCheckpoint = true;
                deadSeconds = 0.f;
            }
        }
        if (menuAction == Gameloop::MainMenuAction::ReturnToTitle) {
            leaveLevel();
            STREAM_SetSpawnPoint(0);
            tutorial.reset();sceneName=nullptr;mainMenuActive=true;gamePaused=false;camera.walks=false;
            titleFrames=0;menuWorldFrames=0;pauseTestFrames=0;++titleReturns;
            CHECKPOINT_Clear();fromCheckpoint=false;
            objectiveManager.uninit();ResetStickyValues();RestoreGameVariables({});SCREEN_ForgetMails();
            if(auto* player=PlayerPair::s_pair?PlayerPair::s_pair->getPlayer():nullptr)player->TakeEquipment();
            mouseLook=false;mouseKeyboard->setCursorGrab(false);
#if ENABLE_IMGUI
            pauseMovie.reset();objectivesMovie.reset();objectivesFallback=false;hudReticle.reset();hudHealth.reset();hudSubtitles.reset();hudUse.reset();hudAttempted=false;healthHudReported=false;objectivesOpen=false;objectivesView.reset();
            selectedMission=nullptr;
            movieMenu=std::make_unique<icarus::movie::EngineMenu>();
            if(!movieMenu->initialize(renderDevice->getD3DDeviceContext(),false,0,&settings)){exitCode=1;goto end;}
#endif
            if(menuSmoke)std::fprintf(stderr,"Menu smoke: returned to title, live units %zu\n",size_t(std::count_if(std::begin(StreamTracker),std::end(StreamTracker),[](const StreamUnit& unit){return unit.used!=0;})));
        }
		if (menuAction == Gameloop::MainMenuAction::StartNewGame) {
			if (menuSmoke) std::fprintf(stderr, "Menu smoke: StartNewGame received at frame %u\n", menuFrames);
#if ENABLE_IMGUI
			movieMenu->stopBackgroundSound();
#endif
			mainMenuActive = false;
			ResetStickyValues();
			RestoreGameVariables({});
            objectiveManager.loadAll();
			sceneName = globalDatabase->newGameMap;
			mouseLook = true;
			mouseKeyboard->setCursorGrab(true);
		}

		if (sceneName && !startupUnit) {
			if (!fromCheckpoint) CHECKPOINT_LevelStarts();
			SCENARIO_LoadDatabase(); // TODO: retail does this for the scenariomanager that a script of the game creates
			startupUnit = STREAM_LevelLoadAndInit(sceneName);
			const char *wanted = std::getenv("ICARUS_CHAPTER");
			chapter = sceneName != startScene ? 0 : wanted ? std::atoi(wanted) : automatic ? 0 : 1;
			// Before a checkpoint is restored, which has the state of its objects
			if (const char *master = chapter || !automatic || firstLevelTrace ? STREAM_GetMasterUnitName(startupUnit) : nullptr; !master)
				chapter = 0;
			else if ((masterUnit = STREAM_LevelLoadAndInit(master)))
				chapterTries = chapter ? 30 : 0;
			else
				chapter = 0, std::fprintf(stderr, "Could not load %s, so scripts miss its objects and no chapter is chosen\n", master);
			if (!startupUnit || !startupUnit->level) {
				std::fprintf(stderr, "Could not load scene %s\n", sceneName);
				exitCode = 1;
				goto end;
			}
			CheckpointPlace place;
			const bool atCheckpoint = fromCheckpoint && CHECKPOINT_RestoreLevel(place);
			fromCheckpoint = false;
			if (!atCheckpoint) SEQUENCER_LevelEntered(*startupUnit);
			const auto *admd = startupUnit->level->admdData;
			const auto *intro = viewSpawn ? STREAM_GetSceneSpawn(*startupUnit) :
				admd->numObjects ? admd->objects : nullptr;
			if (intro) uiact.camTeleport({intro->position[0], intro->position[1],
				intro->position[2] + (viewSpawn ? 580.f : 1.6f)}, intro->rotation[2]);
			if (smoke && placedView) {
				uiact.camTeleport({viewAt[0], viewAt[1], viewAt[2]}, viewAt[3] * 0.0174532925f);
				camera.cameraRotation.x = viewAt[4] * 0.0174532925f;
			}
			camera.crouches = place.crouches;
			camera.walks = false; // until the floor is found, so that the player is where the camera is
			if (atCheckpoint)
				uiact.camTeleport({place.feet.x, place.feet.y, place.feet.z + cdc::walkStanding.eyes}, place.yaw);
			if (!smoke || (viewSpawn && !placedView)) placePlayer(); // hidden before anything asks for collision
			CollisionHit floor;
			camera.walks = !smoke && COLLISION_Floor(camera.cameraPosition, 100.f * cdc::walkMetre, floor);
			if (!smoke && !camera.walks)
				std::fprintf(stderr, "No floor below the start of %s, flying instead (N to walk)\n", sceneName);
			if (!automatic && sceneName == startScene) WEAPON_GivePistol(); // not in a new game
			if (showScenery) startupUnit->imfShowRange[1] = static_cast<int>(admd->numIMFRefs);
			STREAM_LoadBackgrounds(startupUnit);
			if (smoke)
				std::fprintf(stderr, "Scene smoke loaded %s, unit %d, intros %u, IMF references %u\n",
					sceneName, startupUnit->StreamUnitID, admd->numObjects, admd->numIMFRefs);
		}
#ifdef _WIN32
		MSG msg;

		while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			if (msg.message == WM_DESTROY) {
				PostQuitMessage(0);
				goto end;
			}
			if (msg.message == WM_QUIT) {
				goto end;
			}
			if (icarus::video::active() && (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) &&
				(msg.wParam == VK_ESCAPE || msg.wParam == VK_SPACE)) {
				icarus::video::skip();
				continue;
			}
			if (icarus::video::active() && (msg.message == WM_KEYDOWN ||
				msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN)) continue; // releases pass, or keys would stick

			#if ENABLE_IMGUI
			if (mainMenuActive && !menuSmoke && movieMenu->active()) movieMenu->message(msg.message, msg.wParam, msg.lParam);
            if(gamePaused&&objectivesOpen&&!menuSmoke&&objectivesMovie&&objectivesMovie->active())objectivesMovie->message(msg.message,msg.wParam,msg.lParam);
            if(gamePaused&&!objectivesOpen&&!menuSmoke&&pauseMovie)pauseMovie->message(msg.message,msg.wParam,msg.lParam);
			#endif
#if ENABLE_IMGUI
			if (keypadMovie) {
				keypadMovie->message(msg.message, msg.wParam, msg.lParam);
				if (msg.message == WM_KEYDOWN || msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN)
					continue; // not for the game, as for videos
			}
#endif
			mouseKeyboard->processWndProc(msg.message, msg.wParam, msg.lParam);

			//if (msg.message == WM_KEYDOWN) return 0;
			DispatchMessageA(&msg);
		}
#else
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (icarus::video::active() && event.type == SDL_EVENT_KEY_DOWN &&
				(event.key.key == SDLK_ESCAPE || event.key.key == SDLK_SPACE)) {
				icarus::video::skip();
				continue;
			}
			if (icarus::video::active() && (event.type == SDL_EVENT_KEY_DOWN ||
				event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)) continue; // releases pass, or keys would stick
#if ENABLE_IMGUI
			ImGui_ImplSDL3_ProcessEvent(&event);
			if (const auto message = icarus::menu::translate(event); message.message && !menuSmoke) {
				if (mainMenuActive && movieMenu->active()) movieMenu->message(message.message, message.wparam, message.lparam);
				if (gamePaused && objectivesOpen && objectivesMovie && objectivesMovie->active()) objectivesMovie->message(message.message, message.wparam, message.lparam);
				if (gamePaused && !objectivesOpen && pauseMovie) pauseMovie->message(message.message, message.wparam, message.lparam);
			}
#endif
			mouseKeyboard->processSDLEvent(&event);

			switch (event.type) {
				case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
					renderDevice->handleResize(event.window.data1, event.window.data2);
					break;
				case SDL_EVENT_QUIT:
					goto end;
				default:
					break;
			}
		}
#endif

		bool requestedInventoryWhileCursorGrab =
			mouseKeyboard->isPressedWhileCursorGrab(cdc::Keyboard_Inventory);
			// this function only works between processWndProc and MouseKeyboard::update()
		mouseKeyboard->update();
		// Videos take all input, and the key that skipped one does nothing else until it is released
		bool usesKeypad = false;
#if ENABLE_IMGUI
		usesKeypad = keypadMovie != nullptr || (tutorial && tutorial->IsWatched());
#endif
		if (icarus::video::active() || usesKeypad) videoInput = true;
		else if (videoInput) videoInput = std::any_of(std::begin(mouseKeyboard->state.keys), std::end(mouseKeyboard->state.keys), [](char key) { return key != 0; });
		if (videoInput) mouseKeyboard->state = cdc::InputState();
		if (!gamePaused && !mainMenuActive && startupUnit && camera.walks && !CINEMATIC_GetView()) {
			// What the level or a script has taken away. A cinematic can still be skipped with the same keys
			const PlayerControls& controls = GAME_GetControls();
			const uint32_t map = controls.fallInputMap ? controls.fallInputMap : controls.inputMap;
			static constexpr std::pair<Control, cdc::EInput> keys[] {
				{Control::Walk, cdc::Input_MovementWS}, {Control::Strafe, cdc::Input_MovementAD}, {Control::Jump, cdc::Input_Jump},
				{Control::Crouch, cdc::Input_Crouch}, {Control::Sprint, cdc::Input_Sprint}, {Control::Fire, cdc::Input_WeaponFire},
				{Control::Reload, cdc::Input_WeaponReload}, {Control::Holster, cdc::Input_WeaponHolster}, {Control::Use, cdc::Input_Action},
				{Control::Cover, cdc::Input_Cover}};
			for (const auto& [control, key] : keys)
				if (mouseKeyboard->state.keys[key] && !CONTROLS_Allows(map, control))
					mouseKeyboard->state.keys[key] = 0;
			if (mouseKeyboard->state.deltaX && !CONTROLS_Allows(map, Control::LookSideways)) mouseKeyboard->state.deltaX = 0;
			if (mouseKeyboard->state.deltaY && !CONTROLS_Allows(map, Control::LookUp)) mouseKeyboard->state.deltaY = 0;
		}
#if ENABLE_IMGUI
		BriefingOption briefingOptions[4];
		if (mouseLook && !gamePaused && !mainMenuActive && !videoInput && !io.WantTextInput && BRIEFING_GetOptions(briefingOptions)) {
			// The arrows choose an option instead of moving the player, Enter accepts it
			static constexpr ImGuiKey places[] {ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_LeftArrow, ImGuiKey_DownArrow};
			for (uint32_t place = 0; place < 4; place++) {
				if (ImGui::IsKeyPressed(places[place], false))
					BRIEFING_ActivateOption(place);
				if (ImGui::IsKeyDown(places[place]))
					mouseKeyboard->state.keys[cdc::Input_MovementAD] = mouseKeyboard->state.keys[cdc::Input_MovementWS] = 0;
			}
			if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
				BRIEFING_AcceptOption();
		}
#endif
#if ENABLE_IMGUI
        if(journalSmoke&&startupUnit&&!mainMenuActive){
            // In the opt-in second round, assign installed objectives; two rows can exercise selection.
            if(journalRounds==1&&!journalFixtureActivated){
                const size_t wanted=(std::getenv("ICARUS_MISSION_SMOKE_TWO")||std::getenv("ICARUS_MISSION_SMOKE_KEYBOARD"))?2:1;size_t assigned=0;
                // A copy, because a mission that starts moves to the front of the list.
                const auto missions=objectiveManager.m_missions;
                for(auto* mission:missions)if(mission->m_dtpMission&&!mission->m_primaryObjectives.empty()){
                    mission->m_primaryObjectives.front()->stateTransition(ObjectiveState::kInProgress,true);
                    objectiveManager.startMission(mission);
                    if(++assigned==wanted)break;
                }
                journalFixtureActivated=icarus::ui::listedMissions(objectiveManager,false).size()>=wanted;
                if(!journalFixtureActivated){std::fprintf(stderr,"Journal smoke: no installed objective available\n");exitCode=1;goto end;}
            }
            // Inject at the producer boundary so the same bound-input path handles both opens and a close.
            if((!objectivesOpen&&menuWorldFrames==5+journalRounds*10&&journalRounds<2)||(objectivesOpen&&journalFrames==60&&journalRounds==0))mouseKeyboard->state.keys[cdc::Input_Objectives]=127;
            if(objectivesOpen&&journalFrames==60&&journalRounds==1)io.AddKeyEvent(ImGuiKey_Escape,true);
            else io.AddKeyEvent(ImGuiKey_Escape,false);
            if(objectivesOpen&&journalRounds==1&&journalFrames==15&&objectivesMovie){
                if(std::getenv("ICARUS_MISSION_SMOKE_KEYBOARD")){
                    missionKeyboardInitial=objectivesMovie->missionDetailText();
                    objectivesMovie->message(WM_KEYDOWN,VK_DOWN,0);
                    objectivesMovie->message(WM_KEYUP,VK_DOWN,0);
                }else{const intptr_t point=MAKELPARAM(170,145);objectivesMovie->message(WM_MOUSEMOVE,0,point);objectivesMovie->message(WM_LBUTTONDOWN,MK_LBUTTON,point);objectivesMovie->message(WM_LBUTTONUP,0,point);}
            }
        }
#endif
		inputSystem.CombineInputs(0);

		float forward = 0;
		float sideways = 0;
		float speedModifier = 100.0f; // of the flying camera
		bool sprint = false;
		bool jump = false;

#if ENABLE_IMGUI
		ImGui_ImplDX11_NewFrame();
#ifdef _WIN32
		ImGui_ImplWin32_NewFrame(); // this will reset our pretty cursor
#else
		ImGui_ImplSDL3_NewFrame();
#endif
		if (mouseLook || (gamePaused&&!objectivesOpen)) {
			io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
			io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
		} else {
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
			io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
		}
		io.ConfigFlags |= ImGuiConfigFlags_NavNoCaptureKeyboard;

		FrameImages<ID3D11ShaderResourceView>::Get().Clear(); // the last frame is drawn
		ImGui::NewFrame();
		ImGuizmo::BeginFrame();

		{
			// HACK to block initial tab navigation
			auto *g = ImGui::GetCurrentContext();
			if ((g->NavMoveFlags & ImGuiNavMoveFlags_IsTabbing) && g->NavTabbingDir == 0)
				ImGui::NavMoveRequestCancel();
		}

        bool objectivesHandled=false;
        if(!mainMenuActive&&(inputSystem.IsKeyPressed(cdc::Input_Objectives)||(objectivesOpen&&ImGui::IsKeyPressed(ImGuiKey_Escape,false)))&&(!io.WantTextInput||objectivesOpen)){
            objectivesHandled=true;
            if(!objectivesOpen&&!gamePaused){
                objectivesPreviousMouseLook=mouseLook;objectivesOpen=true;gamePaused=true;mouseLook=false;objectivesFallback=false;objectivesView.reset();
                objectivesMovie=std::make_unique<icarus::movie::EngineMenu>();
                if(!objectivesMovie->initialize(renderDevice->getD3DDeviceContext(),false,87479,&settings,&objectiveManager)){
                    objectivesFallback=true;std::fprintf(stderr,"Missions screen unavailable; using debug journal: %s\n",objectivesMovie->failureReason().empty()?"initialization failed":objectivesMovie->failureReason().c_str());
                }
                if(journalSmoke){journalFrames=0;std::fprintf(stderr,"Missions smoke: opened round %u, %zu current missions, retail screen=%s\n",journalRounds,icarus::ui::listedMissions(objectiveManager,false).size(),objectivesFallback?"failed":"ready");if(objectivesFallback){exitCode=1;goto end;}}
            }else if(objectivesOpen){objectivesOpen=false;objectivesMovie.reset();objectivesFallback=false;gamePaused=false;mouseLook=objectivesPreviousMouseLook;if(journalSmoke){++journalRounds;std::fprintf(stderr,"Missions smoke: closed round %u\n",journalRounds);}}
            mouseKeyboard->setCursorGrab(mouseLook);
        }
		bool tutorialHandled = false;
		if (tutorial && !mainMenuActive && !io.WantTextInput) {
			if (tutorial->IsWatched()) {
				tutorialHandled = true;
				if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
					tutorial->Skip();
			} else if (!gamePaused && !usesKeypad && mouseLook && ImGui::IsKeyPressed(ImGuiKey_Tab, false) &&
				!ImGui::IsKeyDown(ImGuiKey_ModCtrl) && !ImGui::IsKeyDown(ImGuiKey_ModAlt)) {
				tutorialHandled = true;
				tutorial->Watch();
				gamePaused = tutorial->IsWatched();
			}
		}
		if (!io.WantCaptureKeyboard&&!objectivesHandled&&!objectivesOpen&&!tutorialHandled) {
			if (ImGui::IsKeyPressed(ImGuiKey_Escape,false) && !mainMenuActive) {
				if (!gamePaused) {
					pauseMovie=std::make_unique<icarus::movie::EngineMenu>();
					gamePaused=pauseMovie->initialize(renderDevice->getD3DDeviceContext(),true,0,&settings);
				}
				mouseLook = !gamePaused;
				mouseKeyboard->setCursorGrab(mouseLook);
			}
			else if (!gamePaused && ImGui::IsKeyPressed(ImGuiKey_Tab) &&
				!ImGui::IsKeyDown(ImGuiKey_ModCtrl) &&
				!ImGui::IsKeyDown(ImGuiKey_ModAlt)) {
				mouseLook = !mouseLook;
				mouseKeyboard->setCursorGrab(mouseLook);
			}

			if (!gamePaused && ImGui::IsKeyPressed(ImGuiKey_N, false))
				camera.walks = !camera.walks;

			bool openInventory = false;
			if (false) {
				if (ImGui::IsKeyDown(ImGuiKey_W))
					forward += 1.0f;
				if (ImGui::IsKeyDown(ImGuiKey_S))
					forward -= 1.0f;
				if (ImGui::IsKeyDown(ImGuiKey_A))
					sideways -= 1.0f;
				if (ImGui::IsKeyDown(ImGuiKey_D))
					sideways += 1.0f;
				if (mouseLook && ImGui::IsKeyPressed(ImGuiKey_I))
					openInventory = true;

			} else if (false) {
				forward -= mouseKeyboard->state.keys[cdc::Input_MovementWS] / 127.f;
				sideways += mouseKeyboard->state.keys[cdc::Input_MovementAD] / 127.f;
				if (requestedInventoryWhileCursorGrab)
					openInventory = true;

			} else {
				forward -= inputSystem.GetValue(cdc::Input_MovementWS);
				sideways += inputSystem.GetValue(cdc::Input_MovementAD);
				if (mouseLook && inputSystem.IsKeyPressed(cdc::Input_Inventory))
					openInventory = true;
			}

			sprint = inputSystem.IsKeyDown(cdc::Input_Sprint);
			if (mouseLook) {
				jump = inputSystem.IsKeyPressed(cdc::Input_Jump);
				if (inputSystem.IsKeyPressed(cdc::Input_Crouch))
					camera.crouches = !camera.crouches;
			}

			if (openInventory) {
				showInventory = !showInventory;
				mouseLook = false;
				mouseKeyboard->setCursorGrab(false);
			}

			if (ImGui::IsKeyDown(ImGuiKey_ModShift))
				speedModifier *= 4.0f;
		}

#ifdef _WIN32
		if (mouseLook) {
			ImGui::SetMouseCursor(ImGuiMouseCursor_None);
			io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
		} else {
			ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
			io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
		}
#endif
#endif

		// cubePass.viewport ->
		viewport = {
			0.0f, 0.0f,
			static_cast<float>(renderContext->width),
			static_cast<float>(renderContext->height),
			0.0f, 1.0f };
		float w = viewport.Width / viewport.Height; // width (aspect ratio)
		renderViewport.aspect = w;
        renderViewport.fov=settings.verticalFov(w);

		///////////////////////////////////////////////////////////////////////////////////////////

		cdc::Matrix bottleScale = { modelScale.x, 0, 0, 0, 0, modelScale.y, 0, 0, 0, 0, modelScale.z, 0, 0, 0, 0, 1 };
		cdc::Matrix bottleTranslate = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, modelTranslation.x, modelTranslation.y, modelTranslation.z, 1 };
		cdc::Matrix lightScaleTranslate = { lightRadius * 2.0f, 0, 0, 0, 0, lightRadius * 2.0f, 0, 0, 0, 0, lightRadius * 2.0f, 0, 1, 1, 1, 1 };

		if (mouseLook && (mainMenuActive || (!CINEMATIC_GetView() && !GAME_IsPlayerLocked()))) {
			if (false) {
				camera.applyMouseDelta(
					mouseKeyboard->state.deltaX,
					mouseKeyboard->state.deltaY);
			} else {
				camera.applyMouseDelta(
					inputSystem.GetValue(cdc::Input_MouseX)*settings.mouseGain(false),
					inputSystem.GetValue(cdc::Input_MouseY)*settings.mouseGain(true));
			}
		}

		if(firstLevelTrace&&traceWalkEnabled&&!mainMenuActive&&startupUnit&&!traceWalkReached&&camera.walks){
			const auto feet=camera.getFeet();const float targetX=traceViaEnabled&&!traceViaReached?traceViaX:traceTargetX,targetY=traceViaEnabled&&!traceViaReached?traceViaY:traceTargetY;
			const float dx=targetX-feet.x,dy=targetY-feet.y;
			if(std::hypot(dx,dy)<100.f){if(traceViaEnabled&&!traceViaReached){traceViaReached=true;std::fprintf(stderr,"First-level walk reached via x=%.1f y=%.1f frame=%u\n",feet.x,feet.y,menuWorldFrames);}else{traceWalkReached=true;std::fprintf(stderr,"First-level walk reached x=%.1f y=%.1f frame=%u\n",feet.x,feet.y,menuWorldFrames);}}
			else{camera.cameraRotation.z=std::atan2(dx,-dy);forward=1;sideways=0;sprint=false;jump=false;}
		}
		if(gamePaused||((CINEMATIC_GetView()||GAME_IsPlayerLocked()||deadSeconds>0.f)&&!mainMenuActive)){forward=sideways=0;sprint=jump=false;} // nobody walks unseen during a cinematic
		if (PlayerMove move; startupUnit && !mainMenuActive && !gamePaused && GAME_TakeMove(move)) {
			if (!move.instance)
				uiact.camTeleport({move.feet[0], move.feet[1], move.feet[2] + cdc::walkStanding.eyes}, move.yaw);
			else if (const dtp::Intro *intro = IntroManager::FindIntroUniqueID(int32_t(move.instance), nullptr))
				uiact.camTeleport({intro->position[0], intro->position[1], intro->position[2] + 580.f}, intro->rotation[2]); // as at the start
			else
				std::fprintf(stderr, "The player cannot be moved to instance %x, it is not in the level\n", move.instance);
		}
		if (float pitch; startupUnit && !mainMenuActive && !gamePaused && GAME_TakeTilt(pitch))
			camera.cameraRotation.x = pitch;
		if (camera.walks && !gamePaused) {
			const float turn = camera.cameraRotation.z; // as in walk()
			PlayerCoverInput input;
			input.view = {camera.getFeet(), camera.cameraPosition, {sinf(turn), -cosf(turn), 0.f, 0.f}};
			input.able = startupUnit && !mainMenuActive && camera.walker.grounded && !CINEMATIC_GetView() && !GAME_IsPlayerLocked() && !(deadSeconds > 0.f);
			input.pressed = mouseLook && inputSystem.IsKeyPressed(cdc::Input_Cover);
			input.held = mouseLook && inputSystem.IsKeyDown(cdc::Input_Cover);
			input.movePressed = jump;
			input.moveHeld = inputSystem.IsKeyDown(cdc::Input_Jump);
			input.wish = {sinf(turn) * forward - cosf(turn) * sideways, -cosf(turn) * forward - sinf(turn) * sideways, 0.f, 0.f};
			input.holdToStay = settings.value("HoldToStayInCover") != 0;
			input.crouched = camera.walker.crouched;
			if (WeaponHud weapon {}; mouseLook && WEAPON_GetHud(weapon)) {
				input.firePressed = inputSystem.IsKeyPressed(cdc::Input_WeaponFire);
				input.aims = inputSystem.IsKeyDown(cdc::Input_WeaponFire) || inputSystem.IsKeyDown(cdc::Input_WeaponIronSight);
			}
			const bool usesJump = camera.cover.UsesMoveKey();
			camera.cover.Update(input, frameSeconds);
			if (usesJump || camera.cover.UsesMoveKey())
				jump = false; // one key for both, as in retail
		}
		if (camera.walks) {
			camera.walk(forward, sideways, sprint, jump, gamePaused?0.f:frameSeconds);
			if (camera.fell > 0.f && startupUnit && !mainMenuActive && PlayerPair::s_pair)
				HEALTH_Land(PlayerPair::s_pair->getPlayer()->instance, camera.fell);
			if (PlayerPair::s_pair)
				PlayerPair::s_pair->getPlayer()->fallHeight = camera.fallHeight.Now(camera.walker.position.z);
		} else {
			camera.forward += speedModifier * forward;
			camera.sideways += speedModifier * sideways;
		}
		cameraManager.update();
		if (!smoke) placePlayer(); // where scripts expect it. Automatic runs leave it at its spawn point

		///////////////////////////////////////////////////////////////////////////////////////////

		for (auto &unit : StreamTracker) {
			if (!unit.used)
				continue;

			cdc::Level *level = unit.level;
			if (!level)
				continue;

			cdc::CellGroupData *cellGroupData = level->pSceneData;
			if (!cellGroupData)
				continue;

			uint32_t numCells = cellGroupData->header->numTotalCells;
			for (uint32_t i=0; i < numCells; i++) {
				auto *cell = cellGroupData->cells[i];

				if (cell->pHeader) {
					cdc::CellStreamGroupData *streamgroup = cell->pHeader->streamGroup50;
					if (streamgroup && streamgroup->resolveObject && isLoaded(streamgroup->resolveObject)) {
						dtp::IntermediateMesh *im = cdc::GetIMFPointerFromId(cell->pHeader->streamGroupDtp54);
						if (im && im->m_type == cdc::IMFType_TerrainInstance) {
							auto *rt = (cdc::IRenderTerrain *)im->pRenderModel;
							if (rt) {
								if (renderTerrainInstances.find(rt) != renderTerrainInstances.end())
									continue;
								auto *rti = (cdc::CommonRenderTerrainInstance*)renderDevice->createRenderTerrainInstance(rt);
								renderTerrainInstances[rt].reset(rti);
								printf("created RenderTerrainInstance %p for RenderTerrain %p\n", rti, rt);
							}
						}
					}
				}

				if (cell->pTerrainData) {
					cdc::IRenderTerrain *rt = cell->pTerrainData->pTerrain;
					if (rt) {
						if (renderTerrainInstances.find(rt) != renderTerrainInstances.end())
							continue;
						auto *rti = (cdc::CommonRenderTerrainInstance*)renderDevice->createRenderTerrainInstance(rt);
						renderTerrainInstances[rt].reset(rti);
						printf("created RenderTerrainInstance %p for RenderTerrain %p\n", rti, rt);
					}
				}
			}

			for (auto *list : {cellGroupData->void_terrain_maybe, cellGroupData->exterior_terrain_maybe})
				for (uint32_t i=0; list && i < list->numTerrains; i++)
					if (cdc::IRenderTerrain *rt = list->terrains[i].pTerrain; rt && !renderTerrainInstances.count(rt))
						renderTerrainInstances[rt].reset((cdc::CommonRenderTerrainInstance*)renderDevice->createRenderTerrainInstance(rt));

			uint32_t numStreamGroups = cellGroupData->header->numStreamGroups;
			for (uint32_t i=0; i < numStreamGroups; i++) {
				cdc::CellStreamGroupData *streamgroup = &cellGroupData->streamgroups[i];
				if (!streamgroup->resolveObject && streamgroup->streamFileName) {
					char path[256];
					sprintf(path, "pc-w\\streamgroups\\%s.drm", streamgroup->streamFileName);
					printf("requesting %s\n", path);
					streamgroup->resolveObject = cdc::ResolveObject::create(
						path,
						nullptr,
						nullptr,
						nullptr,
						nullptr,
						nullptr,
						nullptr,
						0,
						cdc::FileRequest::NORMAL
					);
				}
			}
			cdc::archiveFileSystem_default->processAll();
		}

		///////////////////////////////////////////////////////////////////////////////////////////

        if(menuSmoke&&!std::strcmp(menuSmoke,"prompt")&&startupUnit&&menuWorldFrames==5&&!promptFound){
            camera.walks=false;
            for(auto* instance:InstanceManager::s_instances){
                auto* composite=UberObjectComposite::Get(instance);if(!composite)continue;
                for(uint32_t section=0;section<100&&!promptFound;++section){
                    auto* part=composite->GetSection(section);if(!part)continue;
                    auto* use=composite->GetState()->GetUse(section);if(!use||!part->instanceDrawable)continue;
                    auto* drawable=static_cast<cdc::InstanceDrawable*>(part->instanceDrawable);
                    cdc::Vector lo,hi;if(!drawable->GetBoundingBox(&lo,&hi))continue;
                    auto& transform=part->GetTransformComponent();if(!transform.m_matrix)continue;const auto& matrix=transform.m_matrix[transform.GetNotAnimated()?0:-1];
                    cdc::Vector4 center=matrix*cdc::Vector4{(lo.x+hi.x)/2,(lo.y+hi.y)/2,(lo.z+hi.z)/2,1};
                    float distance=std::min(use->range*316.05f*.8f,200.f);
                    for(unsigned side=0;side<4&&!promptFound;++side){
                        camera.cameraRotation={0,0,float(side*1.57079632679)};const auto view=*camera.getMatrix();
                        cdc::Vector direction{view.m[0][2],view.m[1][2],view.m[2][2],0};
                        camera.cameraPosition={center.x-direction.x*distance,center.y-direction.y*distance,center.z-direction.z*distance};
                        UberObjectTarget picked;
                        if(UBEROBJECT_FindTarget(camera.cameraPosition,direction,picked)) {promptFound=true;std::fprintf(stderr,"Prompt smoke: selected real object %x section %u\n",picked.object,picked.section);}
                    }
                }
                if(promptFound)break;
            }
            if(!promptFound){std::fprintf(stderr,"Prompt smoke: no usable target found\n");exitCode=1;goto end;}
        }
        if(menuSmoke&&!std::strcmp(menuSmoke,"prompt")&&menuWorldFrames==30)camera.cameraPosition.x+=100000.f;
		cdc::Matrix viewMatrix = *cameraManager.getMatrix();
		renderViewport.nearz = cameraManager.getNearPlane();
		renderViewport.farz = f;
		if (startupUnit && startupUnit->IsLoaded() && startupUnit->level->unitData) // some look far over a city
			renderViewport.farz = std::max(f, startupUnit->level->unitData->depthData.farPlane);

		gameTrackerX.Advance(gamePaused ? 0.f : bootVideoSmoke ? 1/30.f : smoke ? 1/180.f : frameSeconds); // the smoke run has to draw the same frames each time
		CINEMATIC_SetPaused(gamePaused);
		if (!gamePaused) { cdc::ScriptManager::s_instance->Process(gameTrackerX.seconds);
		SCENARIO_Update();
		BRIEFING_UseCommentary(settings.value("Commentary") != 0);
		SEQUENCER_Update(fullVideoSmoke && icarus::video::active() ? 0.25f : gameTrackerX.seconds);
		GAME_UpdateFade(gameTrackerX.seconds);
		if (globalDatabase) HealthSystem::difficulty = globalDatabase->difficulties[std::clamp(settings.difficulty, 1u, 3u) - 1];
		HealthSystem::isHardest = settings.difficulty >= 3;
		HEALTH_Update(gameTrackerX.seconds);
		PLAYER_Update(gameTrackerX.seconds);
		if (fullVideoSmoke) {
			if (icarus::video::active()) fullVideoSeen = true;
			else if (fullVideoSeen) {
				if (!icarus::video::failureReason().empty()) { std::fprintf(stderr,"Video smoke: %s\n",icarus::video::failureReason().c_str()); exitCode=1; }
				else std::fprintf(stderr,"Video smoke: opening video reached its natural end\n");
				goto end;
			}
		}
		if (chapter && Story_ChooseChapter(chapter)) {
			std::fprintf(stderr, "Chapter %d of this region chosen. ICARUS_CHAPTER sets another, 0 none\n", chapter);
			chapter = 0;
		} else if (chapter && !--chapterTries) {
			std::fprintf(stderr, "No chapter chooser, so no scenarios are started\n");
			chapter = 0;
		} }
#if ENABLE_IMGUI
		struct UsePrompt { UberObjectTarget target; std::string name, key, action; };
		std::optional<UsePrompt> usePrompt; // drawn with the rest of the HUD
#endif
		{
			// This replaces the contextual actions of the player, which depend on the camera as well.
			// TODO: retail has other keys for the other inputs
			const cdc::Vector direction {viewMatrix.m[0][2], viewMatrix.m[1][2], viewMatrix.m[2][2], 0.f};
			UBEROBJECT_UpdateHighlights(settings.value("ObjectHighlight") && !CINEMATIC_GetView() ? &globalLoading->highlight : nullptr, camera.cameraPosition, direction);
			UberObjectTarget target;
            const bool found=settings.value("ShowPrompts")&&mouseLook&&!gamePaused&&!mainMenuActive&&!usesKeypad&&!CINEMATIC_GetView()&&!GAME_IsPlayerLocked()&&UBEROBJECT_FindTarget(camera.cameraPosition,direction,target);
			if(firstLevelTrace&&startupUnit&&menuWorldFrames%60==0)std::fprintf(stderr,"First-level use-target frame=%u found=%d object=%x section=%u\n",menuWorldFrames,int(found),found?target.object:0,found?target.section:0);
#if ENABLE_IMGUI
            const bool typing=io.WantCaptureKeyboard;
#else
            const bool typing=false;
#endif
            if(found&&!typing){
#if ENABLE_IMGUI
                if(!GAME_IsHudHidden()&&!GAME_GetFade()&&showsHud(HudPart::UsePrompt)){ // nothing of the HUD over a black picture
                const auto key=mouseKeyboard->keybinds.keybinds[cdc::Keyboard_Action].keycode[0];
                const char* name=target.name?localstr_get(target.name):nullptr;const char* action=localstr_get(UBEROBJECT_ActionName(target));
                auto& prompt=usePrompt.emplace();prompt.target=target;prompt.name=name?name:"";prompt.action=action&&*action?action:"Use";
#ifdef _WIN32
                if(key)prompt.key=icarus::movie::EngineMenu::nameOfKey(key);
#else
                if(key)prompt.key=SDL_GetScancodeName(SDL_Scancode(key));
#endif
                if(menuSmoke&&!std::strcmp(menuSmoke,"prompt")&&menuWorldFrames==20)std::fprintf(stderr,"Prompt smoke: visible '%s' for %x\n",((prompt.key.empty()?"":"["+prompt.key+"] ")+prompt.action).c_str(),target.object);
                }
#endif
                if(inputSystem.IsKeyPressed(cdc::Input_Action))UBEROBJECT_Use(target);
            }
#if ENABLE_IMGUI
            else if(camera.walks&&(camera.cover.CanEnter()||camera.cover.CanRoundCorner()||camera.cover.CanSwap())&&settings.value("ShowPrompts")&&mouseLook&&!typing&&!gamePaused&&!mainMenuActive&&!usesKeypad&&!GAME_IsHudHidden()&&!GAME_GetFade()&&showsHud(HudPart::UsePrompt)){
                const auto code=mouseKeyboard->keybinds.keybinds[camera.cover.CanEnter()?cdc::Keyboard_Cover:cdc::Keyboard_Jump].keycode[0];
                char name[80]{};
#ifdef _WIN32
                if(code==VK_RBUTTON)std::snprintf(name,sizeof(name),"RMB"); // mouse buttons have no name in Windows
                else if(code==VK_LBUTTON)std::snprintf(name,sizeof(name),"LMB");
                else if(code==VK_MBUTTON)std::snprintf(name,sizeof(name),"MMB");
                else if(code)GetKeyNameTextA(LONG(MapVirtualKeyW(code,MAPVK_VK_TO_VSC)<<16),name,sizeof(name));
#else
                if(code)std::snprintf(name,sizeof(name),"%s",SDL_GetScancodeName(SDL_Scancode(code)));
#endif
                const bool corner=camera.cover.CanRoundCorner(),swap=camera.cover.CanSwap();
                const char* text=camera.cover.CanEnter()?localstr_get(13346):corner&&swap?localstr_get(13741):localstr_get(corner?13742:13743);
                const std::string hint=(name[0]?"["+std::string(name)+"] ":"")+(text&&*text?text:camera.cover.CanEnter()?"Take Cover":corner?"Round Corner":"Swap Cover");
                const ImVec2 size=ImGui::CalcTextSize(hint.c_str());auto* list=ImGui::GetForegroundDrawList();
                const ImVec2 point{(viewport.Width-size.x)/2,viewport.Height*.60f};
                list->AddRectFilled({point.x-10,point.y-6},{point.x+size.x+10,point.y+size.y+6},IM_COL32(0,0,0,210),4);
                list->AddText(point,IM_COL32(255,200,80,255),hint.c_str());
            }
#endif
            // Who is addressed answers. Retail has the same key for that
            if(!found&&!typing&&!CINEMATIC_GetView()&&!GAME_IsPlayerLocked()&&mouseLook&&!gamePaused&&!mainMenuActive&&inputSystem.IsKeyPressed(cdc::Input_Action)){
                auto* player=PlayerPair::s_pair?PlayerPair::s_pair->getPlayer():nullptr;
                BARK_TalkTo(player?player->instance:nullptr,camera.cameraPosition,direction);
            }
            if(!typing&&!gamePaused&&!mainMenuActive&&inputSystem.IsKeyPressed(cdc::Input_Jump))CINEMATIC_Skip(); // Space, as for videos
            const bool commentaryKey=!typing&&mouseLook&&!gamePaused&&!mainMenuActive&&inputSystem.IsKeyPressed(cdc::Input_TriggerCommentary);
            if(commentaryKey)BRIEFING_Trigger();
            if(gamePaused||mainMenuActive||!startupUnit)WEAPON_Pause(),ENEMY_Pause();
            if(!smoke&&!gamePaused&&!mainMenuActive&&startupUnit){
                static const bool weaponSmoke=std::getenv("ICARUS_WEAPON_SMOKE");
                const bool armed=!typing&&mouseLook&&!usesKeypad&&!CINEMATIC_GetView()&&!GAME_IsPlayerLocked();
                const auto axis=[&](int i){return cdc::Vector{viewMatrix.m[0][i],viewMatrix.m[1][i],viewMatrix.m[2][i],0.f};};
                WEAPON_Update(gameTrackerX.seconds,{camera.cameraPosition,direction,axis(0),axis(1),std::tan(renderViewport.fov*.5f)*renderViewport.aspect,camera.getMovement()},
                    {armed&&(camera.cover.IsOut()?camera.cover.Fires():inputSystem.IsKeyPressed(cdc::Input_WeaponFire)),armed&&inputSystem.IsKeyPressed(cdc::Input_WeaponReload),armed&&inputSystem.IsKeyPressed(cdc::Input_WeaponHolster),armed&&camera.cover.MayFire()&&inputSystem.IsKeyDown(cdc::Input_WeaponFire)});
                if(weaponSmoke&&icarus::video::active())icarus::video::skip();
                else if(weaponSmoke&&!videoInput){
                    if(!mouseLook){mouseLook=true;mouseKeyboard->setCursorGrab(true);}
                    const auto result=WEAPON_SmokeUpdate({camera.cameraPosition,direction,axis(0),axis(1),0.f},{
                        [&](const cdc::Vector& eyes,float yaw,float pitch){camera.walks=false;uiact.camTeleport(eyes,yaw);camera.cameraRotation.x=pitch;},
                        [&](bool down){
#ifdef _WIN32
                            mouseKeyboard->vkeys[VK_LBUTTON]=down;
#else
                            SDL_Event event{};event.type=down?SDL_EVENT_MOUSE_BUTTON_DOWN:SDL_EVENT_MOUSE_BUTTON_UP;event.button.windowID=SDL_GetWindowID(reinterpret_cast<SDL_Window*>(window));
                            event.button.button=SDL_BUTTON_LEFT;event.button.down=down;event.button.clicks=1;SDL_PushEvent(&event);
#endif
                        }});
                    if(result!=WeaponSmoke::Running){exitCode=result!=WeaponSmoke::Passed;std::fprintf(stderr,"Weapon smoke: %s\n",exitCode?"failed":"passed");goto end;}
                }
            }
            if(auto* player=PlayerPair::s_pair?PlayerPair::s_pair->getPlayer():nullptr)player->triggersCommentary=commentaryKey;
            if(menuSmoke&&!std::strcmp(menuSmoke,"prompt")&&menuWorldFrames==40){promptLost=!found;if(!promptLost){std::fprintf(stderr,"Prompt smoke: stale target after leaving range\n");exitCode=1;goto end;}std::fprintf(stderr,"Prompt smoke: hidden after leaving range\n");}

		}
		INSTANCE_ProcessAll(&gameTrackerX);
		OBJECTPARTICLES_Update(gameTrackerX.seconds);
		UpdateScriptSounds();
		{
			const cdc::Vector3 feet = camera.getFeet();
			auto *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
			UpdateScriptClocks(gameTrackerX.seconds);
			UpdateScriptSensors(player ? player->instance : nullptr, feet, gameTrackerX.seconds);
			UpdateTriggerVolumes(player ? player->instance : nullptr, feet);
			BARK_Update(gameTrackerX.seconds);
			Subtitles::Get().Update(gameTrackerX.seconds);
			UpdateLookAtPlayer(player ? player->instance : nullptr, cdc::Vector{feet.x, feet.y, feet.z, 0.f}, camera.cameraPosition, gameTrackerX.seconds);
			OCCUPATION_Update();
			ENEMY_Update(player ? player->instance : nullptr, cdc::Vector{feet.x, feet.y, feet.z, 0.f}, camera.cameraPosition,
				camera.walks && camera.walker.grounded && !camera.crouches ? camera.getMovement().speed : 0.f, gameTrackerX.seconds);
			PATROL_Update(gameTrackerX.seconds);
			MOVEMENT_Update(player && player->instance, cdc::Vector{feet.x, feet.y, feet.z, 0.f}, gameTrackerX.seconds);
		}

		cdc::G2Instance_UpdateAllAnimComponents(gameTrackerX.seconds * 30.f);
		INSTANCE_MoveAll(&gameTrackerX);
		INSTANCE_AdditionalCollideAll(&gameTrackerX);
		cdc::G2Instance_BuildAllTransforms(); // this will evaluate animations
		COLLISION_InstancesMoved();
		SceneLayer::Update(); // this will create SceneEntities for Instances that don't have any yet

		cdc::PCDX11RenderTarget *tempRenderTarget = nullptr;

		if (dc->antiAliasing > 0 && !pointlessCopy) {
			tempRenderTarget = static_cast<cdc::PCDX11RenderTarget*>(renderDevice->dx11_createRenderTarget(
				100, 100, DXGI_FORMAT_B8G8R8A8_UNORM, 0x18, cdc::kTextureClass2D));
			tempRenderTarget->getRenderTexture11()->createRenderTargetView();
		}

		// Everything above depends on where the player looks, only what is seen and heard on the cinematic
		cdc::Vector eyes = camera.cameraPosition;
#if ENABLE_IMGUI
		if (mainMenuActive)
			deviceScreen.ResetCamera();
#endif
		const cdc::Matrix aimMatrix = viewMatrix;
		bool fromPlayer = !mainMenuActive && !CINEMATIC_GetView(); // and not in front of a keypad
		if (const CinematicView *cinematic = mainMenuActive ? nullptr : CINEMATIC_GetView()) {
			viewMatrix = cinematic->matrix;
			eyes = cinematic->position;
			renderViewport.fov = cinematic->VerticalFov(renderViewport.aspect);
#if ENABLE_IMGUI
			deviceScreen.ResetCamera();
		} else if (!mainMenuActive) {
			deviceScreen.Update(gamePaused ? 0.f : float(frameSeconds));
			if (deviceScreen.Camera().IsAway()) {
				const CinematicView shown = deviceScreen.Camera().View({viewMatrix, eyes, SCREEN_HorizontalFov(renderViewport.fov, renderViewport.aspect)});
				viewMatrix = shown.matrix;
				eyes = shown.position;
				fromPlayer = false;
				renderViewport.fov = shown.VerticalFov(renderViewport.aspect);
			}
#endif
		}
		if (fromPlayer && !editorMode)
			WEAPON_MoveEyes(viewMatrix, eyes);
		const cdc::Vector calmEyes = eyes; // the arms do not follow the pushes of shots
		if (fromPlayer && !editorMode)
			WEAPON_ShakeCamera(viewMatrix, eyes);

		renderDevice->resetRenderLists(1.f/60);
		renderDevice->beginRenderList(nullptr);
		cdc::OrthonormalInverse3x4(&renderViewport.viewMatrix, viewMatrix);
		auto *scene = renderDevice->createSubScene( // CommonScene::CommonScene creates the projectMatrix
			&renderViewport,
			tempRenderTarget ? tempRenderTarget : renderContext->renderTarget2C,
			renderContext->depthBuffer,
			nullptr,
			nullptr);
		scene->viewMatrix = viewMatrix;

		cdc::g_microphone.m_viewMatrix = viewMatrix;
		cdc::g_microphone.m_position = eyes;
		cdc::SFXMARKER_ProcessAllMarkers();

		cdc::CullingFrustum cullingFrustum;
		cullingFrustum.Set(renderViewport);

		cdc::Matrix bottleWorldMatrix = bottleTranslate * bottleScale;

		cdc::PCDX11MatrixState lightMatrixState(renderDevice);
		lightMatrixState.resize(1);
		auto *lightWorldMatrix = reinterpret_cast<cdc::Matrix*>(lightMatrixState.poseData->getMatrix(0));
		*lightWorldMatrix = lightScaleTranslate;

		// add drawables to the scene
		scene->m_clearColor = 0x002a2a2a;
		// float lightAccumulation[4] = {0.9f, 0.9f, 0.9f, 1.0f};
		float lightAccumulation[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // alpha determines which objects get the outline for interactables

		renderDevice->clearRenderTarget(2, /*mask=*/ 0x2000, 0.0f, lightAccumulation, 1.0f, 0); // deferred shading buffer
		static_cast<cdc::PCDX11RenderModelInstance*>(lightRenderModelInstance)->baseMask = 0x2000; // deferred lighting
		lightRenderModelInstance->recordDrawables(&lightMatrixState);
		// static_cast<cdc::PCDX11RenderModelInstance*>(bottleRenderModelInstance)->baseMask = 0x1002; // normals & composite
		// bottleRenderModelInstance->recordDrawables(&bottleMatrixState);

		static_cast<cdc::PCDX11RenderModelInstance*>(rmiDrawable.rmi)->baseMask = 0x1002; // normals & composite

		std::vector<std::unique_ptr<RMIDrawableBase>> recycleRMI;

		auto putObject = [&](cdc::PCDX11RenderModel *renderModel, cdc::Matrix& instanceMatrix, uint32_t objFamily, void *extraData) {
			RMIDrawableBase *selectedRmiDrawable = &rmiDrawable;
			if (renderModel) {
				// printf("%p %s\n", renderModel, typeid(*(cdc::RenderMesh*)renderModel).name());
				// printf("%p\n", renderModel->getMesh());

				// printf("%f %f %f\n", instanceMatrix.m[3][0], instanceMatrix.m[3][1], instanceMatrix.m[3][2]);

				if (renderModel) {
					if (objFamily == 0x50) {
						auto *deferredExtraData = (DeferredRenderingExtraData*)extraData;
						// patch all materials (even though this render model is shared between instances)
						for (uint32_t i = 0; i < renderModel->numPrimGroups; i++)
							renderModel->tab0Ext128Byte[i].material = static_cast<cdc::PCDX11Material*>(deferredExtraData->material);

					} else if (objFamily == 0x5b) {
						auto *lensFlareExtraData = (LensFlareAndCoronaExtraData*)extraData;
						// patch all materials (even though this render model is shared between instances)
						if (lensFlareExtraData->material)
							for (uint32_t i = 0; i < renderModel->numPrimGroups; i++)
								renderModel->tab0Ext128Byte[i].material = static_cast<cdc::PCDX11Material*>(lensFlareExtraData->material);
					}
				}

				selectedRmiDrawable = new RMIDrawableBase(renderModel);
				auto *rmi = static_cast<cdc::CommonRenderModelInstance*>(selectedRmiDrawable->rmi);
				if (objFamily == 0x50) {
					auto *deferredExtraData = (DeferredRenderingExtraData*)extraData;
					if (deferredExtraData->lightRatherThanCorona)
						rmi->baseMask = 0x2000; // deferred lighting
					else
						rmi->baseMask = coronasPass;
					hackCalcInstanceParams(deferredExtraData, &instanceMatrix, rmi->accessInstanceData()->instanceParams);

					// patch textures
					if (deferredExtraData->texture[0]) rmi->SetInstanceTexture(0, 0, deferredExtraData->texture[0]);
					if (deferredExtraData->texture[1]) rmi->SetInstanceTexture(0, 1, deferredExtraData->texture[1]);
					if (deferredExtraData->texture[2]) rmi->SetInstanceTexture(0, 2, deferredExtraData->texture[2]);
					if (deferredExtraData->texture[3]) rmi->SetInstanceTexture(0, 3, deferredExtraData->texture[3]);

				} else if (objFamily == 0x5b) {
					rmi->baseMask = 0x100A; // normals, composite, translucent, for now
					auto *lensFlareExtraData = (LensFlareAndCoronaExtraData*)extraData;
					hackCalcInstanceParams(lensFlareExtraData, &instanceMatrix, /*invView*/ &renderViewport.viewMatrix, rmi->accessInstanceData()->instanceParams);

					// patch textures
					if (lensFlareExtraData->texture[0]) rmi->SetInstanceTexture(0, 0, lensFlareExtraData->texture[0]);
					if (lensFlareExtraData->texture[1]) rmi->SetInstanceTexture(0, 1, lensFlareExtraData->texture[1]);
					if (lensFlareExtraData->texture[2]) rmi->SetInstanceTexture(0, 2, lensFlareExtraData->texture[2]);
					if (lensFlareExtraData->texture[3]) rmi->SetInstanceTexture(0, 3, lensFlareExtraData->texture[3]);

				} else {
					cdc::Vector4 pos {
						instanceMatrix.m[3][0],
						instanceMatrix.m[3][1],
						instanceMatrix.m[3][2],
						1.0f
					};
					cdc::Vector4 viewPos = viewMatrix * pos;
					bool closeEnough = sqrt(cdc::Dot3(viewPos, viewPos)) < 2000.0f;

					if (extraData && closeEnough) {
						// assume this is an interactable object, give it an outline
						rmi->accessInstanceData()->instanceParams[0] = {0.069f, 0.f, 0.f, 0.f};
						rmi->baseMask = 0x300A; // normals, deferred, composite, translucent. this is further narrowed down by CommonMaterial::SetRenderPasses
					} else {
						// IMF without outline
						rmi->accessInstanceData()->instanceParams[0] = {0.969f, 0.f, 0.f, 0.f};
						rmi->baseMask = 0x100A; // normals, composite, translucent. this is further narrowed down by CommonMaterial::SetRenderPasses
					}
				}
				recycleRMI.emplace_back(selectedRmiDrawable);
			}

			bool visible = true;
			if (useFrustumCulling) {
				cdc::BasicCullingVolume cullingVolume;
				selectedRmiDrawable->GetBoundingVolume(&cullingVolume);
				cullingVolume.Transform(instanceMatrix);
				visible = cdc::Intersects(cullingVolume, cullingFrustum);
			}

			if (visible)
				selectedRmiDrawable->draw(&instanceMatrix, 0.0f);
			return visible;
		};

		struct ButtonItem {
			dtp::Intro *intro = nullptr;
			cdc::IRenderTerrain *renderTerrain = nullptr;
			Instance *instance = nullptr;
			dtp::IMFRef *imfRef = nullptr;
		};

		struct FloatingButton {
			cdc::Vector4 pos;
			std::string label;
			ButtonItem item;
			cdc::Vector worldPos {}; // only after projection
		};

		std::vector<FloatingButton> fbs {
			// {{modelTranslation.x, modelTranslation.y, modelTranslation.z, 1}, "alc_beer_bottle_a", {}},
			// {{0, 0, 0, 1}, "origin", {}}
		};

		// all the other objects
		for (auto& unit : StreamTracker) {
			if (!unit.used)
				continue;
			cdc::Level *level = unit.level;
			if (!level)
				continue;

			uint32_t numIntros = level->admdData->numObjects;
			dtp::Intro *intros = level->admdData->objects;
			uint32_t numIMFRefs = level->admdData->numIMFRefs;
			dtp::IMFRef *imfrefs = level->admdData->imfrefs;

			for (uint32_t i=unit.introShowRange[0]; i<numIntros && i<unit.introShowRange[1] && editorMode; i++) {
				dtp::Intro &intro = intros[i];
				float s = 1.f;
				cdc::Matrix instanceMatrix = {
					s*intro.scale[0], 0, 0, 0,
					0, s*intro.scale[1], 0, 0,
					0, 0, s*intro.scale[2], 0,
					intro.position[0], intro.position[1], intro.position[2], 1
				};
				cdc::Matrix rotationMatrix; rotationMatrix.Build_XYZOrder(intro.rotation);
				instanceMatrix = instanceMatrix * rotationMatrix;
				if (intro.objectListIndex == 0)
					continue;
				cdc::Object *object = (cdc::Object*)objectSection->GetBasePointer(objectSection->FindResource(intro.objectListIndex));
				if (!object)
					continue;

				const char *name = cdc::objectName(intro.objectListIndex); // TODO: name = object->name;
				if (name)
					fbs.push_back(FloatingButton{
						{intro.position[0], intro.position[1], intro.position[2], 1},
						name,
						{.intro=&intro}
					});

				if (object->numModels == 0)
					continue;
				if (cdc::objects[object->trackerID].debugHide)
					continue;

				struct ObjProp {
					uint16_t version;
					uint16_t family;
					uint16_t id;
					uint16_t type;
				};
				auto *objProp = (ObjProp*) object->data;
				uint32_t objFamily = 0;
				if (objProp && objProp->id == 0xb00b)
					objFamily = objProp->family;

				auto *renderModel = (cdc::PCDX11RenderModel*)object->models[0]->renderMesh;
				void *extraData = STREAM_GetIntroExtraData(&intro, objFamily);
				if (!extraData && (objFamily == 0x50 || objFamily == 0x5b))
					continue; // these can't be drawn without
				putObject(renderModel, instanceMatrix, objFamily, extraData);
			}

			const auto firstImf = static_cast<uint32_t>(std::max(0, unit.imfShowRange[0]));
			const auto endImf = std::min(numIMFRefs, static_cast<uint32_t>(std::max(0, unit.imfShowRange[1])));
			bool pendingImfs = false;
			for (uint32_t i = firstImf; i < endImf; ++i) {
				dtp::IMFRef &ref = imfrefs[i];
				if (ref.m_imfDRMName && ref.m_pResolveObject == nullptr) {
					char path[256];
					cdc::GameShell::LOAD_IMFFileName(path, ref.m_imfDRMName);
					ref.m_pResolveObject = cdc::ResolveObject::create(
						path,
						nullptr, nullptr, nullptr,
						nullptr,
						nullptr,
						nullptr,
						0,
						cdc::FileRequest::NORMAL);
					pendingImfs = true;
				}
			}
			if (pendingImfs) cdc::archiveFileSystem_default->processAll();
			if (&unit == startupUnit) sceneryDrawn = 0;
			for (uint32_t i = firstImf; i < endImf; ++i) {
				dtp::IMFRef &ref = imfrefs[i];
				if (showIntroButtonsIMF && ref.m_imfDRMName && strrchr(ref.m_imfDRMName, '\\'))
					fbs.push_back(FloatingButton{
						{ref.m_transform.m[3][0],
						 ref.m_transform.m[3][1],
						 ref.m_transform.m[3][2],
						 1},
						strrchr(ref.m_imfDRMName, '\\')+1,
						{.imfRef=&ref}
					});
				if (isLoaded(ref.m_pResolveObject) || ref.m_imfDRMName == nullptr) {
					//printf("%d %04x %s ", i, ref.dtpID, ref.m_imfDRMName);
					dtp::IntermediateMesh *im = cdc::GetIMFPointerFromId(ref.dtpID);
					if (im && im->m_type != cdc::IMFType_TerrainInstance) {
						//printf("%p ", im);
						cdc::RenderMesh *model = im->pRenderModel;
						//printf("%p\n", model);
						const bool drawn = putObject(static_cast<cdc::PCDX11RenderModel*>(model), ref.m_transform, 0, nullptr);
						if (&unit == startupUnit && model && drawn) ++sceneryDrawn;
					}
				}
			}
		}


		if (!editorMode) {
			for (Instance *instance : InstanceManager::s_instances) {
				const char *name = instance->object ? cdc::objectName(instance->object->dword14) : "no object";
				fbs.push_back({
					{instance->position.x, instance->position.y, instance->position.z, 1},
					name,
					nullptr,
					nullptr,
					instance
				});
			}
		}

		// single bottle at origin

		// rmiDrawable.draw(&bottleWorldMatrix, 0.0f);

		// sceneCube->setMatrix(bottleWorldMatrix);

		// primState.m_pWorldMatrix = &bottleWorldMatrix;
		// renderDevice->recordDrawable(&ngaPrim, /*mask=*/ 0x1002, /*addToParent=*/ 0); // normals & composite

		cdc::PrimitiveContext primContext(/*isTransient=*/true, renderDevice);
		primContext.m_passes = 0x1002;
		primState.m_pWorldMatrix = &bottleWorldMatrix;
		*primContext.m_pWriteState = primState;
		renderDevice->DrawIndexedPrimitive(&primContext,
			/*startIndex=*/ 0,
			/*numPrims=*/   bottleRenderModel->primGroups[0].triangleCount,
			/*sortZ=*/      0.f);

		renderViewport.hackNoCulling = !useFrustumCulling;

		if (!editorMode)
			g_scene->RenderWithoutCellTracing(renderViewport);
		if (!smoke && !editorMode && startupUnit && !mainMenuActive && !CINEMATIC_GetView() && !GAME_IsPlayerHidden())
			WEAPON_Draw(fromPlayer ? aimMatrix : viewMatrix, calmEyes, fromPlayer);
		if ((!smoke || std::getenv("ICARUS_SCENE_EFFECTS")) && !editorMode && startupUnit && !mainMenuActive)
			OBJECTPARTICLES_Draw(viewMatrix, eyes);

		{
			// draw red/green/blue X/Y/Z lines
			cdc::LineVertex lineVerts[6] = {
				{  0.f,   0.f,   0.f, 0xff0000ff},
				{100.f,   0.f,   0.f, 0xff0000ff},
				{  0.f,   0.f,   0.f, 0xff00ff00},
				{  0.f, 100.f,   0.f, 0xff00ff00},
				{  0.f,   0.f,   0.f, 0xffff0000},
				{  0.f,   0.f, 100.f, 0xffff0000}
			};
			renderDevice->DrawLineList(&cdc::identity4x4, lineVerts, 3, 0);
		}

		if (auto i = uiact.selectedInstance; i && i->introData && i->objectFamilyId == TriggerVolumeExtraData::family) {
			auto *data = static_cast<const TriggerVolumeExtraData*>(i->introData);
			const bool sphere = data->shape == TriggerVolumeExtraData::SPHERE;

			float x = sphere ? data->radius : data->halfSize[0];
			float y = sphere ? data->radius : data->halfSize[1];
			float z = sphere ? data->radius : data->halfSize[2];

			// draw red/green/blue X/Y/Z lines
			cdc::LineVertex lineVerts[24] = {
				{ -x, -y, -z, 0xff0000ff}, {  x, -y, -z, 0xff0000ff},
				{ -x, -y,  z, 0xff0000ff}, {  x, -y,  z, 0xff0000ff},
				{ -x,  y, -z, 0xff0000ff}, {  x,  y, -z, 0xff0000ff},
				{ -x,  y,  z, 0xff0000ff}, {  x,  y,  z, 0xff0000ff},

				{ -x, -y, -z, 0xff00ff00}, { -x,  y, -z, 0xff00ff00},
				{ -x, -y,  z, 0xff00ff00}, { -x,  y,  z, 0xff00ff00},
				{  x, -y, -z, 0xff00ff00}, {  x,  y, -z, 0xff00ff00},
				{  x, -y,  z, 0xff00ff00}, {  x,  y,  z, 0xff00ff00},

				{ -x, -y, -z, 0xffff0000}, { -x, -y,  z, 0xffff0000},
				{ -x,  y, -z, 0xffff0000}, { -x,  y,  z, 0xffff0000},
				{  x, -y, -z, 0xffff0000}, {  x, -y,  z, 0xffff0000},
				{  x,  y, -z, 0xffff0000}, {  x,  y,  z, 0xffff0000},
			};

			cdc::Matrix m;
			m.Build_XYZOrder(i->rotation.vec128);
			m.m[3][0] = i->position.x;
			m.m[3][1] = i->position.y;
			m.m[3][2] = i->position.z;

			renderDevice->DrawLineList(&m, lineVerts, 12, 0);
		}

		auto putTerrain = [&](cdc::IRenderTerrain *renderTerrain, cdc::Matrix& instanceMatrix, bool cullParts = false) {

			auto rtiIt = renderTerrainInstances.find(renderTerrain);
			if (rtiIt == renderTerrainInstances.end())
				return;
			cdc::CommonRenderTerrainInstance *rti = rtiIt->second.get();

			bool visible = true;
			if (useFrustumCulling) {
				cdc::IRenderTerrain::Node *nodes = renderTerrain->GetNodes();
				cdc::Vector3 center{nodes->center[0], nodes->center[1], nodes->center[2]};
				cdc::Vector3 extents{nodes->extents[0], nodes->extents[1], nodes->extents[2]};

				cdc::CullingBox box;
				box.SetFromCenterAndExtents(center, extents);

				cdc::BasicCullingVolume cullingVolume;
				cullingVolume.m_data.box = box;
				cullingVolume.m_type = cdc::kVolumeBox;

				cullingVolume.Transform(instanceMatrix);
				visible = cdc::Intersects(cullingVolume, cullingFrustum);
			}

			if (visible) {
				cdc::IRenderTerrain::Node *nodes = renderTerrain->GetNodes();
				fbs.push_back(FloatingButton{
						{nodes->center[0], nodes->center[1], nodes->center[2], 1},
						"[render terrain]",
						{.renderTerrain=renderTerrain}
					});
				static_cast<cdc::PCDX11RenderTerrain*>(renderTerrain)->hackDraw(rti, &instanceMatrix, cullParts && useFrustumCulling ? &cullingFrustum : nullptr);
			}
		};

		// draw cells
		for (auto& unit : StreamTracker) {
			if (!unit.used)
				continue;

			cdc::Level *level = unit.level;
			if (!level)
				continue;

			cdc::CellGroupData *cellGroupData = level->pSceneData;
			if (!cellGroupData)
				continue;

			const bool background = unit.coreUnit; // a whole city in one terrain
			for (auto *list : {cellGroupData->void_terrain_maybe, cellGroupData->exterior_terrain_maybe})
				for (uint32_t i=0; list && drawCellMeshes && i < list->numTerrains; i++)
					putTerrain(list->terrains[i].pTerrain, cdc::identity4x4, background);

			uint32_t numCells = cellGroupData->header->numTotalCells;
			for (uint32_t i=0; i < numCells; i++) {
				cdc::CellData *cell = cellGroupData->cells[i];

				// draw streamgroup meshes
				if (cell->pHeader && drawStreamGroups) {
					cdc::CellStreamGroupData *streamgroup = cell->pHeader->streamGroup50;
					if (streamgroup && streamgroup->resolveObject && isLoaded(streamgroup->resolveObject)) {
						dtp::IntermediateMesh *im = cdc::GetIMFPointerFromId(cell->pHeader->streamGroupDtp54);
						if (im && im->m_type == cdc::IMFType_TerrainInstance) {
							auto *rt = (cdc::IRenderTerrain *)im->pRenderModel;
							putTerrain(rt, cdc::identity4x4);
						}
					}
				}

				// draw renderterrain
				if (cell->pTerrainData && drawCellMeshes) {
					cdc::IRenderTerrain *rt = cell->pTerrainData->pTerrain;
					putTerrain(rt, cdc::identity4x4, background);
				}

				// draw rendermesh (these are for occlusion culling only, presumably)
				if (cell->renderMesh && drawCellBoxes) {
					auto *cellRMIDrawable = new RMIDrawableBase(cell->renderMesh);
					recycleRMI.emplace_back(cellRMIDrawable);
					auto *rmi = static_cast<cdc::PCDX11RenderModelInstance*>(cellRMIDrawable->rmi);
					rmi->baseMask = 0x1002; // normals & composite
					rmi->accessInstanceData()->instanceParams[0] = { // assign a distinguishable color for this cell
						halton[i].x,
						halton[i].y,
						halton[i].z,
						1.0f
					};
					cellRMIDrawable->draw(&cdc::identity4x4, 0.0f);
				}
			}
		}

		static_cast<cdc::PCDX11Scene*>(scene)->debugShowTempBuffer = showTempBuffer;

		renderDevice->finishScene();

		PPManager::s_instance->fallbackVarPassTex = ppEffects;
		PPManager::s_instance->resetActiveSets();
		for (uint32_t i=0; i<std::size(pptoggles); i++)
			if (pptoggles[i].active)
				PPManager::s_instance->addActiveSet(pptoggles[i].set, 1.0f);


		ApplyGlobalParams((cdc::Vector*)scene->globalState.m_aParams, &globalDatabase->globalParamInit);

		for (StreamUnit &unit : StreamTracker) {
			if (!unit.used)
				continue;

			if (unit.level == nullptr || unit.coreUnit) // the level decides, not its scenarios
				continue;
			if (unit.level->unitData == nullptr)
				continue;
			if (unit.level->unitData->postprocessing == nullptr)
				continue;

			if (!useFallbackParams)
				ApplyGlobalParams(
					(cdc::Vector*)scene->globalState.m_aParams,
					&unit.level->unitData->postprocessing->globalParamInit);

			if (unit.level->unitData->postprocessing->ppactiveset == nullptr)
				continue;

			PPManager::s_instance->addActiveSet(unit.level->unitData->postprocessing->ppactiveset, 1.0f);
			break;
		}


		PPManager::s_instance->run(
			scene->renderTarget, // renderDevice->getSceneRenderTarget(),
			nullptr, // particle RT
			renderContext->renderTarget2C,
			scene->depthBuffer, // renderDevice->getSceneDepthBuffer(),
			&renderViewport
		);

		auto imguiScene = renderDevice->createSubScene(
			&renderViewport,
			renderContext->renderTarget2C,
			renderContext->depthBuffer,
			nullptr,
			nullptr);
		if (!smoke)
			renderDevice->recordDrawable(&imGuiDrawable, /*mask=*/ 0x100, /*addToParent=*/ 0);
		renderDevice->finishScene();
		imguiScene->debugName = "imgui";

		renderDevice->endRenderList();

		std::vector<StreamUnit*> removeInstancesAfterRender;
		std::vector<StreamUnit*> unloadAfterRender;

#if ENABLE_IMGUI
		if (ImGui::BeginMainMenuBar())
		{
			ImGui::SetNextItemShortcut(ImGuiMod_Alt | ImGuiKey_W, ImGuiInputFlags_RouteGlobal);
			if (ImGui::BeginMenu("Windows")) {
				if (!loadedSarifHQ && ImGui::MenuItem("Load det_sarifhq_rail_tutorial")) {
					loadedSarifHQ = true;
					Gameloop::InitiateLevelLoad("det_sarifhq_rail_tutorial", nullptr);
					cdc::getDefaultFileSystem()->processAll();
				}
				if (ImGui::MenuItem("Show drawables")) { showDrawablesWindow = true; }
				// if (ImGui::MenuItem("Show filesystem")) { showFilesystemWindow = true; }
				if (ImGui::MenuItem("Show objects")) { showObjectsWindow = true; }
				ImGui::SetNextItemShortcut(ImGuiKey_D);
				if (ImGui::MenuItem("Show DRMs", "D")) { showDRMWindow = true; }
				ImGui::SetNextItemShortcut(ImGuiKey_U);
				if (ImGui::MenuItem("Show units", "U")) { showUnitsWindow = true; }
				ImGui::SetNextItemShortcut(ImGuiKey_L);
				if (ImGui::MenuItem("Show loaded units", "L")) { showLoadedUnitsWindow = true; }
				if (ImGui::MenuItem("Show strings")) { showStringsWindow = true; }
				if (ImGui::MenuItem("Show logic inputs")) { showLogicInputs = true; }
				if (ImGui::MenuItem("Show scaleform strings")) { showScaleformStringsWindow = true; }
				if (ImGui::MenuItem("Show animations")) { showAnimationsWindow = true; }
				if (ImGui::MenuItem("Show post-processing")) { showPostProcessingWindow = true; }
				if (ImGui::MenuItem("Play penthouse music")) { penthouse_music(); }
				if (ImGui::MenuItem("I never asked for this")) { howDoYouHandleAllOfThis(); }
				if (ImGui::MenuItem("Man getting bit by an alligator")) { chomp(); }
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Editor")) {
				// editorMode off: show cdc::Scene, render Instances (doesn't support lights/culling currently)
				// editorMode on:  hide cdc::Scene, render cdc::Intros directly
				if (ImGui::MenuItem("Editor mode", nullptr, editorMode)) { editorMode = !editorMode; }
				if (ImGui::MenuItem("Intro Buttons", nullptr, showIntroButtons)) { showIntroButtons = !showIntroButtons; }
				if (ImGui::MenuItem("Intro Buttons IMF", nullptr, showIntroButtonsIMF)) { showIntroButtonsIMF = !showIntroButtonsIMF; }
				if (ImGui::MenuItem("Walk", "N", camera.walks)) { camera.walks = !camera.walks; }
				if (ImGui::MenuItem("Disable SFX", nullptr, cdc::neverInsideSfxPerimeter)) { cdc::neverInsideSfxPerimeter = !cdc::neverInsideSfxPerimeter; }
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Language")) {
				language_t vo = localstr_get_voice_language();
				if (ImGui::MenuItem("English", nullptr, vo == language_english))  { localstr_set_language(language_english,   language_default); }
				if (ImGui::MenuItem("French",  nullptr, vo == language_french))   { localstr_set_language(language_french,    language_default); }
				if (ImGui::MenuItem("Italian", nullptr, vo == language_italian))  { localstr_set_language(language_italian,   language_default); }
				if (ImGui::MenuItem("German",  nullptr, vo == language_german))   { localstr_set_language(language_german,    language_default); }
				if (ImGui::MenuItem("Spanish", nullptr, vo == language_spanish))  { localstr_set_language(language_spanish,   language_default); }
				if (ImGui::MenuItem("Polish",  nullptr, vo == language_polish))   { localstr_set_language(language_polish,    language_default); }
				if (ImGui::MenuItem("Russian", nullptr, vo == language_russian))  { localstr_set_language(language_russian,   language_default); }

				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Game")) {
				if (ImGui::MenuItem("Augmentations")) { showAugmentations = true; }
				if (ImGui::MenuItem("Inventory")) { showInventory = true; }
				if (ImGui::MenuItem("Objectives")) { showObjectivesWindow = true; }
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Rendering")) {
				if (ImGui::MenuItem("Capture frame")) {
					selectedCapture = captures.size();
					captures.push_back({renderDevice->captureRenderLists(), renderDevice->renderList_current});
				}
				ImGui::Separator();
				if (ImGui::MenuItem("Frustum Culling", nullptr, useFrustumCulling)) { useFrustumCulling = !useFrustumCulling; }

				if (ImGui::MenuItem("Streamgroups ", nullptr, drawStreamGroups)) { drawStreamGroups = !drawStreamGroups; }
				if (ImGui::MenuItem("Cell Meshes", nullptr, drawCellMeshes)) { drawCellMeshes = !drawCellMeshes; }
				if (ImGui::MenuItem("Cell Boxes", nullptr, drawCellBoxes)) { drawCellBoxes = !drawCellBoxes; }
				if (ImGui::MenuItem("Fallback GlobalParams", nullptr, useFallbackParams)) { useFallbackParams = !useFallbackParams; }
				ImGui::Separator();
				if (ImGui::MenuItem("Off",         nullptr, dc->antiAliasing == 0)) { dc->antiAliasing = 0; }
				if (ImGui::MenuItem("FXAA Low",    nullptr, dc->antiAliasing == 2)) { dc->antiAliasing = 2; }
				if (ImGui::MenuItem("FXAA Medium", nullptr, dc->antiAliasing == 3)) { dc->antiAliasing = 3; }
				if (ImGui::MenuItem("FXAA High",   nullptr, dc->antiAliasing == 4)) { dc->antiAliasing = 4; }
				if (ImGui::MenuItem("MLAA",        nullptr, dc->antiAliasing == 5)) { dc->antiAliasing = 5; }
				ImGui::Separator();
				if (ImGui::MenuItem("Normal Buffer", nullptr, showTempBuffer == 11)) { showTempBuffer = 11; }
				if (ImGui::MenuItem("Light Buffer", nullptr, showTempBuffer == 12)) { showTempBuffer = 12; }
				if (ImGui::MenuItem("Final Buffer", nullptr, showTempBuffer == -1)) { showTempBuffer = -1; }
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Postprocessing")) {
				if (ImGui::MenuItem("Show active")) { showPostProcessingWindow = true; }
				ImGui::Separator();
				for (uint32_t i=0; i<std::size(pptoggles); i++) {
					if (pptoggles[i].set)
						ImGui::MenuItem(pptoggles[i].name, nullptr, &pptoggles[i].active);
				}
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Popups")) {
				buildPopupsMenu();
				ImGui::EndMenu();
			}
			SRMUSIC_buildMenu();
			if (mouseLook)
				ImGui::Text("Press TAB or ESC to release cursor");
			else if (io.WantCaptureKeyboard) {
				ImGui::TextDisabled("Press TAB to grab cursor");
			} else
				ImGui::Text("Press TAB to grab cursor");
			ImGui::EndMainMenuBar();
		}

		// Behind the subtitles, menus and videos. TODO: retail's quad has an alpha of at most 128, taken as opaque
		if (!mainMenuActive && GAME_GetFade() > 0.f) {
			const ImGuiViewport *view = ImGui::GetMainViewport();
			ImGui::GetBackgroundDrawList()->AddRectFilled(view->Pos, {view->Pos.x + view->Size.x, view->Pos.y + view->Size.y},
				IM_COL32(0, 0, 0, int(GAME_GetFade() * 255.f + .5f)));
		}

		if (BriefingOption options[4]; !gamePaused && !mainMenuActive && BRIEFING_GetOptions(options)) {
			const ImGuiViewport *view = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos({view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .7f}, ImGuiCond_Always, {.5f, .5f});
			ImGui::SetNextWindowBgAlpha(.6f);
			if (ImGui::Begin("briefingoptions", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs)) {
				static constexpr const char *places[] {"Right", "Up", "Left", "Down"};
				for (uint32_t place : {1u, 2u, 0u, 3u})
					if (auto& option = options[place]; option.exists)
						ImGui::TextColored(option.active ? ImVec4(1, .8f, .3f, 1) : ImVec4(1, 1, 1, 1), "[%s] %s", places[place], option.active ? option.text : option.label);
				ImGui::TextDisabled("Choose with the arrow keys, then press Enter");
			}
			ImGui::End();
		}

		if (!gamePaused && !mouseLook && showIntroButtons) {

			std::vector<FloatingButton> fbs2;

			for (auto& fb : fbs) {
				cdc::Vector4 viewPos = viewMatrix * fb.pos;
				cdc::Vector4 projPos = scene->projectMatrix * viewPos;
				projPos.x /= projPos.w;
				projPos.y /= projPos.w;
				projPos.z /= projPos.w;

				if (viewPos.z >= 0 && viewPos.z < 5000.0f)
					fbs2.push_back({projPos, (std::string&&) fb.label, fb.item, fb.pos});
			}

			std::sort(fbs2.begin(), fbs2.end(), [](FloatingButton const &a, FloatingButton const &b) {
				return a.pos.z > b.pos.z;
			});

			uint32_t i=0;
			for (auto& fb : fbs2) {
				ImGuiWindowFlags window_flags =
					ImGuiWindowFlags_NoBackground |
					ImGuiWindowFlags_NoDecoration |
					ImGuiWindowFlags_AlwaysAutoResize |
					ImGuiWindowFlags_NoSavedSettings |
					ImGuiWindowFlags_NoFocusOnAppearing |
					ImGuiWindowFlags_NoNav |
					ImGuiWindowFlags_NoMove;
				const ImGuiViewport* viewport = ImGui::GetMainViewport();
				ImVec2 window_pos = {
					0.5f * viewport->Size.x * ( fb.pos.x + 1.0f),
					0.5f * viewport->Size.y * (-fb.pos.y + 1.0f)
				};
				ImVec2 window_pos_pivot = {0.5f, 0.5f};
				ImGui::SetNextWindowPos(window_pos, ImGuiCond_Always, window_pos_pivot);
				bool open=true;
				char name[128];
				// this ensures that objects at the same position are packed into the same window.
				// ImGui keeps every window it has seen, so the name must not change with the camera
				snprintf(name, 128, "fb%f,%f,%f", fb.worldPos.x, fb.worldPos.y, fb.worldPos.z);
				auto& fbit = fb.item;
				if (ImGui::Begin(name, &open, window_flags)) {
					ImGui::PushID((void*)(
						uintptr_t(fbit.intro) |
						uintptr_t(fbit.renderTerrain) |
						uintptr_t(fbit.instance) |
						uintptr_t(fbit.imfRef)));
					if (ImGui::Button(fb.label.c_str())) {
						if (fbit.intro)
							uiact.select(fbit.intro);
						else if (fbit.renderTerrain)
							uiact.select(fbit.renderTerrain);
						else if (fbit.instance)
							uiact.select(fbit.instance);
						else if (fbit.imfRef)
							uiact.select(fbit.imfRef);
					}
					ImGui::PopID();
				}
				ImGui::End();
			}
		}
		fbs.clear();

		imGuiDrawable.lastMinuteAdditions = [&]() {
			if (showDrawablesWindow) {
				cdc::PCDX11RenderDevice::RenderList *xlist = captures[selectedCapture].second;
				if (!xlist)
					xlist = renderDevice->renderList_processing;
				ImGui::Begin("Scene drawables", &showDrawablesWindow);
				ImGui::BeginChild("capture list", ImVec2(0, 150), true);
				for (uint32_t i = 0; i < captures.size(); i++) {
					ImGui::PushID(i);
					const char *name = i ? "capture" : "live";
					if (ImGui::Selectable(name, i == selectedCapture)) {
						selectedCapture = i;
						renderDevice->revisitRenderLists(captures[i].first);
					}
					ImGui::PopID();
				}
				ImGui::EndChild();

				ImGui::Text("Note: 'Capture frame' is in main menu for now");
				// doesn't work within lastMinuteAdditions
				// if (ImGui::Button("Capture frame")) {
				// 	selectedCapture = captures.size();
				// 	captures.push_back({renderDevice->captureRenderLists(), scene});
				// }

				for (auto it=xlist->drawableList.first; it; it = it->next) {
					if (auto *xscene = dynamic_cast<cdc::PCDX11Scene*>(it->drawable)) {
						if (ImGui::TreeNodeEx(xscene->debugName.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
							// buildUI(xscene->drawableListsAndMasks);
							buildUI(uiact, &renderDevice->renderPasses, xscene->drawableListsAndMasks);
							ImGui::TreePop();
						}
						// buildUI(xscene);
					} else
						buildUI(uiact, it->drawable, /*funcSetIndex=*/ 0);
				}
				ImGui::End();
			}
		};
		imGuiDrawable.renderImGui = true;
		if (mainMenuActive) {
			if (movieMenu->active()) {
                ++titleFrames;
				movieMenu->draw(menuSmoke ? 1.0 / 30.0 : frameSeconds);
				if (menuSmoke) {
					unsigned key = 0;
					if ((!std::strcmp(menuSmoke, "newgame") || firstLevelTrace || pauseSmoke || !std::strcmp(menuSmoke,"prompt")||journalSmoke) && (titleFrames == 60 || titleFrames == 90)) key = VK_RETURN;
					if (!std::strcmp(menuSmoke, "exit")) { if (menuFrames == 60) key = VK_UP; if (menuFrames == 90) key = VK_RETURN; }
					if (!std::strcmp(menuSmoke, "back")) { if (menuFrames == 60 || menuFrames == 150) key = VK_RETURN; if (menuFrames == 90) key = VK_ESCAPE; if (menuFrames == 120) key = VK_UP; }
					if (key) { movieMenu->message(WM_KEYDOWN, key, 0); movieMenu->message(WM_KEYUP, key, 0); }
				}
			}
			else mainMenuInstance.buildUI();
		}
        if (!mainMenuActive && startupUnit && !smoke) {
            if(!hudAttempted){
                hudAttempted=true;hudReticle=std::make_unique<icarus::movie::EngineMenu>();
                if(!hudReticle->initialize(renderDevice->getD3DDeviceContext(),false,87499,&settings))hudReticle.reset();
                hudHealth=std::make_unique<icarus::movie::EngineMenu>();
                if(!hudHealth->initialize(renderDevice->getD3DDeviceContext(),false,87489,&settings))hudHealth.reset();
                hudSubtitles=std::make_unique<icarus::movie::EngineMenu>();
                if(!hudSubtitles->initialize(renderDevice->getD3DDeviceContext(),false,87504,&settings))hudSubtitles.reset();
                hudUse=std::make_unique<icarus::movie::EngineMenu>();
                if(!hudUse->initialize(renderDevice->getD3DDeviceContext(),false,87501,&settings))hudUse.reset();
            }
            if(const auto* health=HEALTH_Of(PlayerPair::s_pair?PlayerPair::s_pair->getPlayer()->instance:nullptr);health&&!gamePaused&&!GAME_IsHudHidden()&&!GAME_GetFade()&&showsHud(HudPart::Health)){
                bool movieShown=false;
                if(hudHealth&&hudHealth->setHealth(health->Base(),health->Extra(),health->MaxExtra())){
                    const auto values=PLAYER_GetEnergyValues();const auto& energy=PlayerPair::s_pair->getPlayer()->energy;
                    hudHealth->setEnergy(energy.FullCells(values),energy.InCell(values),values.cells,values.pointsPerCell);
                    hudHealth->draw(frameSeconds);
                    movieShown=hudHealth->active();
                    if(movieShown&&!healthHudReported&&std::getenv("ICARUS_HEALTH_HUD_SMOKE")){
                        std::fprintf(stderr,"Health HUD: movie active with base=%.1f extra=%.1f max_extra=%.1f\n",health->Base(),health->Extra(),health->MaxExtra());
                        healthHudReported=true;
                    }
                }
                if(!movieShown){
                    char text[32];std::snprintf(text,sizeof(text),"Health %d",int(std::ceil(health->Total())));
                    const auto* view=ImGui::GetMainViewport();
                    ImGui::GetBackgroundDrawList()->AddText({view->WorkPos.x+30,view->WorkPos.y+view->WorkSize.y-50},health->IsLow()?IM_COL32(255,90,60,255):IM_COL32(255,200,90,255),text);
                }
            }
            if(!gamePaused&&!GAME_IsHudHidden()&&!GAME_GetFade()&&!usesKeypad&&hudReticle&&settings.value("ShowReticle")&&showsHud(HudPart::Reticle))hudReticle->draw(frameSeconds);
            if(WeaponHud weapon;!gamePaused&&!GAME_IsHudHidden()&&!GAME_GetFade()&&!usesKeypad&&!CINEMATIC_GetView()&&showsHud(HudPart::Weapon)&&WEAPON_GetHud(weapon)){
                // Not the authored HUD: rounds in the lower right corner, and four lines as far apart as shots go
                const auto* view=ImGui::GetMainViewport();auto* list=ImGui::GetBackgroundDrawList();
                char text[48];std::snprintf(text,sizeof(text),weapon.reloading?"Reloading  %u / %u":"%u / %u",weapon.loaded,weapon.reserve);
                if(weapon.endless)std::snprintf(text,sizeof(text),weapon.reloading?"Reloading  %u":"%u",weapon.loaded);
                list->AddText({view->WorkPos.x+view->WorkSize.x-30-ImGui::CalcTextSize(text).x,view->WorkPos.y+view->WorkSize.y-50},weapon.loaded?IM_COL32(255,200,90,255):IM_COL32(255,90,60,255),text);
                if(settings.value("ShowReticle")&&showsHud(HudPart::Reticle)){
                    const ImVec2 middle=view->GetCenter();const float gap=3+weapon.spread*view->Size.x*.5f;
                    for(const ImVec2 way:{ImVec2{1,0},ImVec2{-1,0},ImVec2{0,1},ImVec2{0,-1}})
                        list->AddLine({middle.x+way.x*gap,middle.y+way.y*gap},{middle.x+way.x*(gap+8),middle.y+way.y*(gap+8)},IM_COL32(255,200,90,220),2);
                }
            }
        }
        if(usePrompt){
            // The right and upper edge in the picture of what can be used, 0x80D4B0
            const auto& target=usePrompt->target;
            double right=-1,top=2;
            for(unsigned corner=0;corner<8;++corner){
                const cdc::Vector4 point {corner&1?target.max.x:target.min.x,corner&2?target.max.y:target.min.y,corner&4?target.max.z:target.min.z,1.f};
                const cdc::Vector4 inView=viewMatrix*(target.matrix*point);
                if(inView.z<=0)continue; // behind the camera
                const cdc::Vector4 shown=scene->projectMatrix*inView;
                if(!(shown.w>0))continue;
                right=std::max(right,double(shown.x/shown.w+1)/2);top=std::min(top,double(1-shown.y/shown.w)/2);
            }
            if(right<0||top>1){right=.5;top=.5;}
            if(hudUse&&hudUse->setSelection(usePrompt->name,usePrompt->key,usePrompt->action,right,top))hudUse->draw(frameSeconds);
            if(!hudUse||!hudUse->active()){
                const std::string hint=(usePrompt->key.empty()?std::string():"["+usePrompt->key+"] ")+usePrompt->action;
                const auto* view=ImGui::GetMainViewport();const ImVec2 size=ImGui::CalcTextSize(hint.c_str());auto* list=ImGui::GetForegroundDrawList();
                const ImVec2 point{view->Pos.x+(view->Size.x-size.x)/2,view->Pos.y+view->Size.y*.60f};
                list->AddRectFilled({point.x-10,point.y-6},{point.x+size.x+10,point.y+size.y+6},IM_COL32(0,0,0,210),4);
                list->AddText(point,IM_COL32(255,200,80,255),hint.c_str());
            }
        }
        // The keypad or reader that the player uses. The world goes on behind it
        const ObjectScreen* screen=mainMenuActive?nullptr:SCREEN_Get();
        if(keypadMovie&&(!screen||keypadOwner!=std::make_pair(screen->object,screen->section))){
            deviceScreen.Close();keypadMovie.reset();mouseKeyboard->setCursorGrab(mouseLook);
        }
        const bool nextMovie=keypadMovie&&keypadShows!=screen->movie; // of the same device, the camera stays
        if(nextMovie){deviceScreen.SetImage(nullptr);keypadMovie.reset();}
        if(screen&&!gamePaused){
            uint32_t trigger=0;
            const auto owner=std::make_pair(screen->object,screen->section);
#ifdef _WIN32
            if(!keypadMovie){
                keypadOwner=owner;keypadShows=screen->movie;keypadMovie=std::make_unique<icarus::movie::EngineMenu>();
                if(keypadMovie->initialize(renderDevice->getD3DDeviceContext(),false,0,&settings,nullptr,screen)){
                    mouseKeyboard->setCursorGrab(false);
                    if((nextMovie&&deviceScreen.IsOpen())||(screen->IsOnDevice()&&deviceScreen.Open(renderDevice,screen->object,screen->section,SCREEN_HorizontalFov(renderViewport.fov,renderViewport.aspect))))
                        keypadMovie->showInWorld([&](float x,float y,float uv[2]){return deviceScreen.Point(renderViewport.aspect,x,y,uv);});
                }
            }
            keypadMovie->draw(frameSeconds);
            deviceScreen.SetImage(keypadMovie->image());
            trigger=keypadMovie->screenTrigger;
            if(!trigger&&(!keypadMovie->active()||CINEMATIC_GetView()||GAME_IsPlayerLocked()||deadSeconds>0.f))trigger=SCREEN_ClosedTrigger(screen->kind);
#else
            trigger=SCREEN_ClosedTrigger(screen->kind); // TODO: the movies get no input here
#endif
            if(trigger){
                deviceScreen.Close();keypadMovie.reset();mouseKeyboard->setCursorGrab(mouseLook);
                UBEROBJECT_LeaveScreen(owner.first,owner.second,trigger);
            }
        }
#ifdef _WIN32
        // A watched one stays until it is over, others as long as they are offered
        if(const bool watched=tutorial&&tutorial->IsWatched();!watched){
            const uint32_t offered=mainMenuActive?0:TUTORIAL_Get();
            if(tutorial&&tutorial->Id()!=offered)tutorial.reset();
            if(!tutorial&&offered&&!gamePaused){
                tutorial=TutorialHud::Open(renderDevice->getD3DDeviceContext(),&settings,mouseKeyboard->keybinds,offered);
                if(!tutorial)TUTORIAL_Done();
            }
        }
        if(tutorial){
            const bool watched=tutorial->IsWatched();
            if(watched)icarus::video::update(frameSeconds); // the sequencer does that while the game goes on
            if(watched||(!gamePaused&&!usesKeypad&&!CINEMATIC_GetView()&&!GAME_IsHudHidden()&&!GAME_GetFade()))tutorial->Draw(frameSeconds);
            if(tutorial->IsClosed()){tutorial.reset();TUTORIAL_Done();if(watched)gamePaused=false;}
        }
#endif
        // Also in cinematics and over a black picture
        if(!mainMenuActive&&!gamePaused){
            const std::string subtitle=settings.value("Subtitle")?Subtitles::Get().Text():std::string();
            if(hudSubtitles&&hudSubtitles->setSubtitle(subtitle))hudSubtitles->draw(frameSeconds);
            if(!hudSubtitles||!hudSubtitles->active())drawPlainSubtitle(subtitle);
        }
		if(gamePaused&&objectivesOpen&&!objectivesFallback&&objectivesMovie){
            objectivesMovie->draw(menuSmoke?1./30:frameSeconds);
            if(!objectivesMovie->active()){
                std::string reason=objectivesMovie->failureReason();objectivesMovie.reset();objectivesFallback=true;
                std::fprintf(stderr,"Missions screen failed; using debug journal: %s\n",reason.empty()?"render or input failed":reason.c_str());
                if(journalSmoke){exitCode=1;goto end;}
            }
        }
		if (gamePaused && !objectivesOpen && pauseMovie) {
			pauseMovie->draw(menuSmoke ? 1./30 : frameSeconds);
			if (pauseSmoke) {
                ++pauseTestFrames;
                auto press=[&](unsigned key){pauseMovie->message(WM_KEYDOWN,key,0);pauseMovie->message(WM_KEYUP,key,0);};
                if(!std::strcmp(menuSmoke,"pause")){if(pauseTestFrames==60)press(VK_RETURN);}
                else if(!std::strcmp(menuSmoke,"pause-mouse")){
                    auto click=[&](double x,double y){auto size=ImGui::GetMainViewport()->Size;double scale=std::min(size.x/1280.,size.y/720.);int px=int(std::lround((size.x-1280*scale)/2+x*scale)),py=int(std::lround((size.y-720*scale)/2+y*scale));intptr_t position=MAKELPARAM(px,py);pauseMovie->message(WM_MOUSEMOVE,0,position);pauseMovie->message(WM_LBUTTONDOWN,MK_LBUTTON,position);pauseMovie->message(WM_LBUTTONUP,0,position);};
                    if(pauseTestFrames==60)press(VK_UP);
                    if(pauseTestFrames==90||pauseTestFrames==150)press(VK_RETURN);
                    if(pauseTestFrames==120)click(705,414);
                    if(pauseTestFrames==180)click(575,414);
                }
                else if(!std::strcmp(menuSmoke,"pause-cancel")){
                    if(pauseTestFrames==60)press(VK_UP);
                    if(pauseTestFrames==90||pauseTestFrames==150)press(VK_RETURN);
                    if(pauseTestFrames==120||pauseTestFrames==180||pauseTestFrames==210)press(VK_ESCAPE);
                }else {
                    if(pauseTestFrames==60){press(VK_UP);if(!std::strcmp(menuSmoke,"pause-title"))press(VK_UP);}
                    if(pauseTestFrames==90||pauseTestFrames==120)press(VK_RETURN);
                }
            }
			if (pauseMovie->resumeRequested || !pauseMovie->active()) { gamePaused=false; mouseLook=true; mouseKeyboard->setCursorGrab(true);if(pauseSmoke){++pauseRounds;pauseTestFrames=0;std::fprintf(stderr,"Menu smoke: resumed pause round %u\n",pauseRounds);} }
		}
        if(objectivesOpen&&objectivesFallback&&objectivesView.draw(objectiveManager)){
            objectivesOpen=false;gamePaused=false;mouseLook=objectivesPreviousMouseLook;mouseKeyboard->setCursorGrab(mouseLook);
        }
		if (showFilesystemWindow) {
			// TODO
		}
		if (showObjectsWindow) {
			ImGui::Begin("Objects", &showObjectsWindow);
			cdc::buildObjectsUI(uiact);
			ImGui::End();
		}
		if (uiact.selectedModel || uiact.selectedRenderTerrain || uiact.selectedMaterial) {
			bool showModelWindow = true;
			ImGui::Begin("Model", &showModelWindow);
			ImGui::PushID("model or terrain");
			if (uiact.selectedModel) {
				auto *model = static_cast<cdc::PCDX11RenderModel*>(uiact.selectedModel);
				auto *nppg = model->getTab0Ext16();
				auto *ppg = model->getTab0Ext128();
				ImGui::Text("# model batches = %d", model->numModelBatches);
				ImGui::Text("# prim groups = %d", model->numPrimGroups);
				ImGui::Text("# bones = %d", model->getBoneCount());
				uint32_t pg = 0;
				uint32_t anyVis = 0;
				uint32_t anyHid = 0;
				for (uint32_t i = 0; i < model->numModelBatches; i++) {
					cdc::ModelBatch *batch = &model->modelBatches[i];
					ImGui::Text("batch %d", i);
					uiact.origin((void*)batch);
					for (uint32_t j = 0; j < batch->tab0EntryCount_30; j++, pg++) {
						ImGui::PushID(pg);
						ImGui::Text("  group %d", pg);
						cdc::PrimGroup *group = &model->primGroups[pg];
						uiact.origin((void*)group);
						ImGui::SameLine();
						ImGui::Text(": flags %02x dword20 %08x passMask", group->flags, group->dword20); ImGui::SameLine();
						UIPassMask(nppg[pg].mask8); ImGui::SameLine();
						ImGui::Text(" %d tris", group->triangleCount); ImGui::SameLine();
						if (ImGui::SmallButton("vertexdecl/material")) {
							uiact.select(batch);
							uiact.select((cdc::VertexDecl*)batch->format);
							uiact.select(group->material);
						}
						bool& hidden = ppg[pg].hide;
						ImGui::SameLine();
						if (ImGui::SmallButton(hidden ? "show" : "hide")) { hidden = !hidden; }
						if (group->dword20 < 32) {
							if (hidden)
								anyHid |= 1 << group->dword20;
							else
								anyVis |= 1 << group->dword20;
						}
						ImGui::PopID();
					}
				}
				ImGui::PushID("bydword20");
				for (uint32_t i=0; i<32; i++) {
					uint32_t b = (1<<i);
					if ((anyVis | anyHid) & b) {
						ImGui::PushID(i);
						ImGui::Text("groups with dword20=%x", i);
						bool action = (anyHid & b) == 0;
						ImGui::SameLine();
						if (ImGui::SmallButton(action ? "hide all" : "show all")) {
							for (uint32_t pg=0; pg<model->numPrimGroups; pg++)
								if (model->primGroups[pg].dword20 == i)
									ppg[pg].hide = action;
						}
						ImGui::PopID();
					}
				}
				ImGui::PopID();
			} else if (uiact.selectedRenderTerrain) {
				auto *terrain = static_cast<cdc::PCDX11RenderTerrain*>(uiact.selectedRenderTerrain);
				ImGui::PushID("vb");
				uint32_t numVertexBuffers = terrain->m_pHeader->numVertexBuffers;
				ImGui::Text("# vb = %d", numVertexBuffers);
				for (uint32_t i = 0; i < numVertexBuffers; i++) {
					cdc::RenderTerrainVertexBuffer *buffer = &terrain->m_pVertexBuffers[i];
					ImGui::PushID(i);
					ImGui::Text("buffer %d: %d vertices, buffer=%p", i, buffer->numVertices, buffer->pPrimaryVertexBuffer);
					ImGui::PopID();
				}
				ImGui::PopID();
				ImGui::PushID("g");
				uint32_t numGroups = terrain->m_pHeader->numGroups;
				ImGui::Text("# groups = %d", numGroups);
				for (uint32_t i = 0; i < numGroups; i++) {
					ImGui::PushID(i);
					cdc::RenderTerrainGroup *group = &terrain->m_pGroups[i];
					ImGui::Text("group %d passes", i);
					uiact.origin((void*)group);
					ImGui::SameLine();
					UIPassMask(group->renderPasses);
					ImGui::SameLine();
					if (ImGui::SmallButton("vertexdecl/material")) {
						cdc::RenderTerrainVertexBuffer *group_vb = &terrain->m_pVertexBuffers[group->vbIndex];
						uiact.select(group_vb->pVertexDecl);
						uiact.select(group->m_pMaterial);
					}
					bool hidden = group->flags & 0x8000; // HACK
					ImGui::SameLine();
					if (ImGui::SmallButton(hidden ? "show" : "hide"))
						group->flags ^= 0x8000;
					ImGui::PopID();
				}
				ImGui::PopID();
			}
			ImGui::PopID();
			if (uiact.selectedMaterial) {
				ImGui::Separator();
				ImGui::PushID("material");
				// auto *material = static_cast<cdc::PCDX11Material*>(uiact.selectedMaterial);
				auto *material = static_cast<cdc::CommonMaterial*>(uiact.selectedMaterial);
				ImGui::Text("material %p (id %x)", material, material->GetId());
				uiact.origin((void*)material);

				ImGui::Text("  mask "); ImGui::SameLine();
				UIPassMask(material->GetRenderPassMask(/*fading=*/false)); ImGui::SameLine();
				ImGui::Text("/"); ImGui::SameLine();
				UIPassMask(material->GetRenderPassMask(/*fading=*/true));

				ImGui::Text("  blendMode"); ImGui::SameLine();
				UIBlendMode(material->GetBlendMode(), material->materialBlob->renderTargetWriteMask); ImGui::SameLine();
				ImGui::Text("rtmask %01x",
					material->materialBlob->renderTargetWriteMask);

				std::vector<cdc::TextureMap*> textures;
				std::unordered_set<cdc::TextureMap*> seenTextures;
				seenTextures.insert(nullptr); // never record a null

				for (uint32_t i = 0; i < 16; i++) {
					ImGui::PushID(i);
					auto *submat = material->materialBlob->subMat4C[i];
					if (submat) {
						ImGui::Text("submaterial %d: %p", i, submat);
						uiact.origin((void*)submat);
						ImGui::SameLine();
						if (ImGui::SmallButton("show"))
							uiact.select(submat);
						ImGui::SameLine();
						if (submat->shaderVertex)
							ImGui::Text(" VS");
						else
							ImGui::TextDisabled(" VS");
						ImGui::SameLine();
						if (submat->shaderPixel)
							ImGui::Text(" PS");
						else
							ImGui::TextDisabled(" PS");
						if (i == 3) { ImGui::SameLine(); ImGui::Text("opaque"); }
						if (i == 7) { ImGui::SameLine(); ImGui::Text("normals"); }
						if (i == 8) { ImGui::SameLine(); ImGui::Text("translucent/deferred light"); }

						cdc::MaterialTexRef *texref = submat->psTextureRef;
						for (uint32_t i = 0; i < submat->psRefIndexEndA; i++) {
							auto *tex = texref[i].tex;
							if (tex && seenTextures.insert(tex).second)
								textures.push_back(tex);
						}
					}
					ImGui::PopID();
				}
				ImGui::PopID();

				// texture previews (all submaterials)
				for (cdc::TextureMap *tex : textures) {
					auto *srv = static_cast<cdc::PCDX11Texture*>(tex)->createShaderResourceView2();
					ImGui::Image(srv, ImVec2(64, 64));
					uiact.origin(tex);
					ImGui::SameLine();
				}
				ImGui::NewLine();
			}
			if (uiact.selectedSubMaterial) {
				ImGui::Separator();
				ImGui::PushID("submaterial");
				cdc::MaterialBlobSub *submat = uiact.selectedSubMaterial;
				ImGui::Text("submaterial %p", submat);
				uiact.origin((void*)submat);

				uint8_t psRefIndexEnd = 0;
				psRefIndexEnd = std::max<uint8_t>(psRefIndexEnd, submat->psRefIndexEndA);
				psRefIndexEnd = std::max<uint8_t>(psRefIndexEnd, submat->psRefIndexBeginB);
				psRefIndexEnd = std::max<uint8_t>(psRefIndexEnd, submat->psRefIndexBeginB + submat->psRefIndexCountB);
				cdc::MaterialTexRef *texref = submat->psTextureRef;

				ImGui::Indent();
				for (uint32_t i = 0; i < psRefIndexEnd; i++) {
					bool g0 = i < submat->psRefIndexEndA;
					bool g1 = i >= submat->psRefIndexEndA && i < submat->psRefIndexBeginB;
					bool g2 = i >= submat->psRefIndexBeginB && i < submat->psRefIndexBeginB + submat->psRefIndexCountB;
					auto *srv = texref[i].tex ? static_cast<cdc::PCDX11Texture*>(texref[i].tex)->createShaderResourceView() : 0;
					ImGui::Text("texref %d: slot %d %s %p %p",
						i,
						texref[i].slotIndex,
						g0 ? "normal" :
						g1 ? "global" :
						g2 ? "instnc" :
						"unused",
						texref[i].tex,
						srv);
					if (g1 || g2) {
						ImGui::SameLine();
						ImGui::Text("0x%x+%d",
							texref[i].fallbackIndex & ~0x1f,
							texref[i].fallbackIndex & 0x1f);
						if (g1) {
							ImGui::SameLine();
							ImGui::Text("(%s)", scene->drawableListsAndMasks->renderPasses->bufferNames[
								texref[i].fallbackIndex & 0x1f]);
						}
					}
				}
				ImGui::Unindent();

				// texture previews (single submaterial)
				for (uint32_t i = 0; i < submat->psRefIndexEndA; i++) {
					auto *srv = texref[i].tex ? static_cast<cdc::PCDX11Texture*>(texref[i].tex)->createShaderResourceView2() : 0;
					if (i)
						ImGui::SameLine();
					ImGui::Image(srv, ImVec2(64, 64));
					uiact.origin(texref[i].tex);
				}

				ImGui::Text("vs cb4 %d..%d", submat->vsBufferFirstRow, submat->vsBufferFirstRow + submat->vsBufferNumRows);
				ImGui::Text("ps cb4 %d..%d", submat->psBufferFirstRow, submat->psBufferFirstRow + submat->psBufferNumRows);

				static bool weirdFlag = false;
				ImGui::Checkbox("???", &weirdFlag);
				uint32_t forbiddenBit = weirdFlag ? 2 : 4;

				if (ImGui::BeginTable("attribs", 2)) {
					ImGui::TableSetupColumn("VD");
					ImGui::TableSetupColumn("VS");
					ImGui::TableHeadersRow();
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					if (auto* vertexDecl = uiact.selectedVertexDecl) {
						std::vector<D3D11_INPUT_ELEMENT_DESC> elems(vertexDecl->numAttr);
						MakeD3DVertexElements(elems.data(), vertexDecl->attrib, vertexDecl->numAttr, false);
						for (uint32_t i = 0; i < vertexDecl->numAttr; i++)
							ImGui::Text("%08x %s %d",
								vertexDecl->attrib[i].attribKind,
								elems[i].SemanticName,
								elems[i].SemanticIndex);
					} else
						ImGui::Text("no VD");
					ImGui::TableSetColumnIndex(1);
					if (cdc::ShaderInputSpec *inputSpec = submat->vsLayout[0]) { // other indices?
						for (uint32_t i = 0; i < inputSpec->numAttribs; i++) {
							auto& at = inputSpec->attr[i];
							if (at.field_A & forbiddenBit)
								continue;
							ImGui::Text("[%d] %08x", i, at.attribKindA);
							if (at.nextAttribIndex != 0xffffffff) {
								ImGui::SameLine();
								ImGui::Text(" -> [%d]", at.nextAttribIndex);
							}
						}
						// TODO: extract logic from PCDX11StreamDeclCache::buildStreamDecl to
						//       determine which VertexDecl attrib this connects to
					} else
						ImGui::Text("no VS");
					ImGui::EndTable();
				}
				ImGui::PopID();
			}
			ImGui::End();
			if (!showModelWindow) {
				uiact.select((cdc::RenderMesh*)nullptr);
				uiact.select((cdc::IMaterial*)nullptr);
			}
		}

		ImGuiIO& io = ImGui::GetIO();
		ImGuizmo::SetRect(0, 0, io.DisplaySize.x, io.DisplaySize.y);
		auto manipulate = [&](cdc::Matrix& m) {
			ImGuizmo::Manipulate(
				(float*)viewMatrix.m,
				(float*)scene->projectMatrix.m,
				ImGuizmo::TRANSLATE,
				ImGuizmo::WORLD,
				(float*)m.m);
		};

		if (uiact.selectedIntro) {
			bool showWindow = true;
			ImGui::Begin("Intro", &showWindow);
			ImGui::Text("%p", uiact.selectedIntro);
			buildUI(uiact, uiact.selectedIntro);
			ImGui::End();
			if (!showWindow)
				uiact.select((dtp::Intro*)nullptr);
		}
		if (uiact.selectedIMFRef) {
			if (uiact.selectedIMFRef == uiact.selectedMovable)
				manipulate(uiact.selectedIMFRef->m_transform);

			bool showWindow = true;
			ImGui::Begin("IMFRef", &showWindow);
			ImGui::Text("%p", uiact.selectedIMFRef);
			ImGui::Text("debug name: %s", uiact.selectedIMFRef->m_debugName);
			ImGui::End();
			if (!showWindow)
				uiact.select((dtp::IMFRef*)nullptr);
		}
		if (uiact.selectedInstance) {
			if (uiact.selectedInstance == uiact.selectedMovable) {
				Instance *instance = uiact.selectedInstance;
				auto& tc = instance->GetTransformComponent();
				cdc::Matrix *matrices = tc.m_matrix;
				dtp::Model *model = uiact.selectedInstance->GetMeshComponent().GetModel();
				uint32_t numMatrices = model ? model->GetNumSegments() : 1;
				if (tc.GetNotAnimated() || numMatrices <= 1)
					manipulate(matrices[0]);
				else {
					// translation gizmo
					cdc::Matrix delta;
					ImGuizmo::PushID(0);
					ImGuizmo::Manipulate(
						(float*)viewMatrix.m,
						(float*)scene->projectMatrix.m,
						ImGuizmo::TRANSLATE,
						ImGuizmo::WORLD,
						(float*)matrices[-1].m,
						(float*)delta.m);
					ImGuizmo::PopID();
					if (delta != cdc::identity4x4) {
						instance->position.x += delta.m[3][0];
						instance->position.y += delta.m[3][1];
						instance->position.z += delta.m[3][2];
					}

					// rotation gizmos
					if (instance->enableOverridePose)
						for (uint32_t i=0; i<numMatrices; i++) {
							ImGuizmo::PushID(i+1);
							ImGuizmo::Manipulate(
								(float*)viewMatrix.m,
								(float*)scene->projectMatrix.m,
								ImGuizmo::ROTATE,
								ImGuizmo::LOCAL,
								(float*)matrices[i].m,
								(float*)delta.m);
							ImGuizmo::PopID();

							if (delta != cdc::identity4x4) {
								auto j = model->GetSegmentList()[i].parent;
								cdc::Matrix parentInverse;
								cdc::OrthonormalInverse3x4(&parentInverse, matrices[j]);
								instance->overridePose[i] = parentInverse * matrices[i];
							}
						}
				}
				if (auto *instanceDrawable = uiact.selectedInstance->instanceDrawable)
					static_cast<cdc::InstanceDrawable*>(instanceDrawable)->AddToDirtyList();
			}

			bool showWindow = true;
			ImGui::Begin("Instance", &showWindow);
			if (HealthSystem *health = HEALTH_Of(uiact.selectedInstance)) {
				ImGui::Text("Health %.1f of %.0f%s%s", health->Total(), health->Max(),
					health->IsDead() ? ", dead" : health->IsUnconscious() ? ", unconscious" : "", health->invulnerable ? ", cannot be hurt" : "");
				if (ImGui::Button("Hurt")) HEALTH_Damage(uiact.selectedInstance, 25.f, 0);
				ImGui::SameLine();
				if (ImGui::Button("Heal")) health->Heal(25.f);
				ImGui::SameLine();
				if (ImGui::Button("Kill")) HEALTH_Kill(uiact.selectedInstance, HealthSystem::PlainKill);
			}
			if (uiact.selectedInstance->objectFamilyId == 0x53) {
				const cdc::Vector3 feet = camera.getFeet();
				const cdc::Vector here {feet.x, feet.y, feet.z, 0.f};
				if (ImGui::Button("Walk to me")) MOVEMENT_WalkTo(uiact.selectedInstance, here);
				ImGui::SameLine();
				if (ImGui::Button("Turn to me")) MOVEMENT_TurnTo(uiact.selectedInstance, here);
				ImGui::SameLine();
				if (ImGui::Button("Stop")) MOVEMENT_Stop(uiact.selectedInstance);
			}
			buildUI(uiact, uiact.selectedInstance);
			ImGui::End();
			if (!showWindow)
				uiact.select((Instance*)nullptr);
		}
		if (uiact.selectedScriptType) {
			bool showWindow = true;
			ImGui::Begin("Script Type", &showWindow);
			Decompile(uiact, *uiact.selectedScriptType);
			ImGui::End();
			if (!showWindow)
				uiact.select((cdc::ScriptType*)nullptr);
		}
		drmexplorer.draw(uiact, &showDRMWindow);
		if (showUnitsWindow) {
			ImGui::Begin("Units", &showUnitsWindow);
			if (ImGui::Shortcut(ImGuiKey_Escape))
				showUnitsWindow = false;
			buildUnitsUI(uiact);
			ImGui::End();
		}
		if (showLoadedUnitsWindow) {
			ImGui::Begin("Loaded units", &showLoadedUnitsWindow);
			for (StreamUnit &unit : StreamTracker) {
				if (!unit.used)
					continue;
				ImGui::PushID(unit.name);
				ImGui::Text("%s", unit.name);
				auto scriptId = unit.level && unit.level->unitData ? unit.level->unitData->m_scriptTypeID : 0;
				if (auto *ty = (cdc::ScriptType*)cdc::g_resolveSections[8]->GetBasePointer(scriptId)) {
					ImGui::SameLine();
					if (ImGui::SmallButton("Unit Type"))
						uiact.select(ty);
				}
				ImGui::DragInt2("visible intros", unit.introShowRange);
				ImGui::DragInt2("visible IMFs", unit.imfShowRange);
				if (ImGui::Button("Remove all instances")) {
					removeInstancesAfterRender.push_back(&unit);
				}
				ImGui::SameLine();
				if (ImGui::Button("Unload")) {
					unloadAfterRender.push_back(&unit);
				}
				ImGui::PopID();
			}
			bool anyLoaded = false;
			for (auto &unit : StreamTracker) {
				if (!unit.used)
					continue;

				anyLoaded = true;

				cdc::Level *level = unit.level;
				ImGui::Text("unit %s level %p", unit.name, level);
				if (!level) {
					ImGui::Text("not loaded");
					continue;
				}

				ImGui::PushID(unit.name);

				if (cdc::CellGroupData *cellGroupData = level->pSceneData) {
					auto *playerCell = static_cast<cdc::SceneCell*>(
						unit.sceneCellGroup->GetCellFromPoint((cdc::Vector3&)camera.cameraPosition, false));
					ImGui::PushID("cells");
					uint32_t numCells = cellGroupData->header->numTotalCells;
					for (uint32_t i=0; i < numCells; i++) {
						cdc::CellData *cell = cellGroupData->cells[i];
						ImVec4 color = {halton[i].x, halton[i].y, halton[i].z, 1.0f};
						bool insideCell = playerCell && playerCell->m_pCellData == cell;
						ImGui::TextColored(color, "%s %i: %s", insideCell ? "--->" : "cell", i, cell->pHeader->name);
						// RenderTerrain at cell->pTerrainData->pTerrain
						// RenderMesh at cell->renderMesh (for visibility)
						ImGui::SameLine();
						ImGui::PushID(i);
						if (ImGui::SmallButton("Teleport to")) {
							float *center = cell->pHeader->vec10;
							uiact.camTeleport({ center[0], center[1], center[2] });
						}

						// buttons for renderterrain
						if (cell->pTerrainData && cell->pTerrainData->pTerrain) {
							cdc::IRenderTerrain *rt = cell->pTerrainData->pTerrain;
							ImGui::SameLine();
							if (ImGui::SmallButton("embedded terrain"))
								uiact.select(rt);
						}

						// buttons for stream group
						if (cell->pHeader &&
							cell->pHeader->streamGroup50 &&
							cell->pHeader->streamGroup50->streamFileName)
						{
							cdc::CellStreamGroupData *streamgroup = cell->pHeader->streamGroup50;
							ImGui::SameLine();
							dtp::IntermediateMesh *im = nullptr;
							if (streamgroup->resolveObject && isLoaded(streamgroup->resolveObject)) {
								im = cdc::GetIMFPointerFromId(cell->pHeader->streamGroupDtp54);
								if (!im) {
									ImGui::Text("dtp not loaded");
								} else if (im->m_type == cdc::IMFType_TerrainInstance) {
									auto *rt = (cdc::IRenderTerrain *)im->pRenderModel;
									bool isLoaded = renderTerrainInstances.find(rt) != renderTerrainInstances.end();
									ImGui::BeginDisabled(isLoaded == false);
									if (ImGui::SmallButton("stream terrain"))
										uiact.select(rt);
									ImGui::EndDisabled();
								} else {
									ImGui::Text("dtp->m_type=%d", (int)im->m_type);
								}
								ImGui::SameLine();
							}
							ImGui::Text("(streamgroup %s, dtp %x)", streamgroup->streamFileName, cell->pHeader->streamGroupDtp54);
							if (im)
								uiact.origin(im);
						}

						ImGui::PopID();
					}
					ImGui::PopID();
				}

				auto *admd = level->admdData;
				ImGui::PushID("sfxmarkers");
				for (uint32_t i=0; i < admd->m_SfxMarkerCount; i++) {
					dtp::sfxmarker *marker = admd->m_ppSfxMarkers[i];
					ImGui::Text("  [%3d] sfxmarker %f %f %f (%d %s)",
						i, marker->position.x, marker->position.y, marker->position.z,
						marker->numSounds, marker->numSounds==1 ? "sound" : "sounds");
					ImGui::SameLine();
					ImGui::PushID(i);
					if (ImGui::SmallButton("Teleport to")) {
						uiact.camTeleport(marker->position);
					}
					ImGui::PopID();
					if (true) {
						if (marker->numSounds && marker->soundHandles[0].isSet()) {
							ImGui::SameLine();
							if (ImGui::SmallButton("Stop")) {
								marker->soundHandles[0]->End((cdc::SoundTypes::EndType)0);
							}
						}
						ImGui::Indent();
						for (uint32_t j=0; j < marker->numTriggers; j++) {
							auto& trigger = marker->triggers[j];
							if (trigger.condition == 0)
								ImGui::Text("trigger %d: Init", j);
							else {
								ImGui::Text("trigger %d: %s radius=%f dist=%f breached=%d count=%d",
									j, trigger.condition == 1 ? "Enter" : "Exit",
									trigger.conditionData.radius,
									trigger.conditionData.lastDistance,
									(int)trigger.conditionData.bBreached,
									(int)trigger.conditionData.nCountFired);
							}
						}
						ImGui::Unindent();
						for (uint32_t j=0; j < marker->numSounds; j++) {
							dtp::SoundPlex *plex = marker->soundData[j];
							std::function<void(cdc::SoundHandle)> onPlay = [&](cdc::SoundHandle sh) {
								auto& c3d = sh->controls3d;
								c3d.playbackType = 0x101;
								c3d.position[0] = marker->position.x;
								c3d.position[1] = marker->position.y;
								c3d.position[2] = marker->position.z;
								marker->soundHandles[0] = sh;
							};
							buildUI(plex, &onPlay, /*indent=*/ "    ");
						}
					}
				}
				ImGui::PopID();

				ImGui::PushID("intros");
				for (uint32_t i=0; i < admd->numObjects; i++) {
					auto &intro = admd->objects[i];
					auto oid = intro.objectListIndex;
					auto name = (oid == 0 || oid >= cdc::g_objectManager->objectList->count)
						? "???" : cdc::objectName(intro.objectListIndex);
					ImGui::Text("  [%3d] intro %s (%d) %d/0x%x",
						i, name, oid, intro.uniqueID, intro.uniqueID);
					ImGui::PushID(i);
					ImGui::SameLine();
					if (ImGui::SmallButton("Teleport to")) {
						uiact.camTeleport({
							intro.position[0],
							intro.position[1],
							intro.position[2]});
					}
					ImGui::SameLine();
					if (ImGui::SmallButton("Details"))
						uiact.select(&intro);
					ImGui::PopID();
				}
				ImGui::PopID();

				ImGui::PopID();
			}
			if (!anyLoaded)
				ImGui::Text("no units");
			ImGui::End();
		}
		if (showStringsWindow) {
			if (ImGui::Begin("Strings", &showStringsWindow)) {
				ImGuiListClipper clipper;
				clipper.Begin(localstr_get_count());
				while (clipper.Step())
					for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
						ImGui::Text("%5d %s", i, localstr_get(i));
			}
			ImGui::End();
		}
		if (showLogicInputs) {
			ImGui::Begin("Logic Inputs", &showLogicInputs);
			logicinput_build_ui(uiact);
			ImGui::End();
		}
		if (showScaleformStringsWindow) {
			if (ImGui::Begin("Scaleform strings", &showScaleformStringsWindow)) {
				for (auto [string, i] : scaleformStringMap)
					ImGui::Text("%40s : %s", string.c_str(), localstr_get(i));
			}
			ImGui::End();
		}
		if (showAnimationsWindow) {
			if (ImGui::Begin("Animations", &showAnimationsWindow)) {
				cdc::ANITRACKER_BuildUI(uiact);
			}
			ImGui::End();
		}
		if (showObjectivesWindow) {

			if (ImGui::Begin("Objectives", &showObjectivesWindow)) {
				if (ImGui::BeginListBox("##missions", ImVec2(300, -FLT_MIN))) {
					for (Mission *mission : objectiveManager.m_missions) {
						std::string label;
						label += std::string(mission->getName());
						label += " (";
						label += mission->getState();
						label += ")";
						if (ImGui::Selectable(label.c_str(), selectedMission == mission))
							selectedMission = mission;
					}
					ImGui::EndListBox();
				}
				ImGui::SameLine();
				ImGui::BeginGroup();
				if (selectedMission) {
					ImGui::TextWrapped("%s", selectedMission->getDescription());
					ImGui::Separator();
					// make a copy in case the list is modified during iteration
					std::vector<Objective*> primaryObjectives(
						selectedMission->m_primaryObjectives.begin(),
						selectedMission->m_primaryObjectives.end());

					for (auto objective : primaryObjectives) {
						ImGui::PushID(objective);
						ImGui::Text("%s", objective->getName());
						if (objective->isInState(ObjectiveState::kNotAssigned)) {
							ImGui::SameLine(); if (ImGui::SmallButton("Begin")) { objective->stateTransition(ObjectiveState::kInProgress, true); }
						} else if (objective->isInState(ObjectiveState::kInProgress)) {
							ImGui::SameLine(); if (ImGui::SmallButton("Cancel")) { objective->stateTransition(ObjectiveState::kCancelled, true); }
							ImGui::SameLine(); if (ImGui::SmallButton("Complete")) { objective->stateTransition(ObjectiveState::kCompleted, true); }
							ImGui::SameLine(); if (ImGui::SmallButton("Fail")) { objective->stateTransition(ObjectiveState::kFailed, true); }
							ImGui::SameLine(); if (ImGui::SmallButton("Delete")) { objective->stateTransition(ObjectiveState::kDeleted, true); }
							uint32_t numLocators = 0;
							auto *locators = objective->getLocators(numLocators);
							for (uint32_t i=0; i<numLocators; i++) {
								ImGui::Text("Locator [%d:%08x] %f %f %f", i,
									locators[i].uiLocatorId,
									locators[i].position.x,
									locators[i].position.y,
									locators[i].position.z);
							}
						} else {
							ImGui::SameLine();
							ImGui::Text("(%s)", objective->getState());
						}
						ImGui::TextWrapped("%s", objective->getDescription());
						ImGui::Text("\n");
						ImGui::PopID();
					}
					/*ImGui::Separator();
					for (auto objective : selectedMission->m_secondaryObjectives) {
						ImGui::TextWrapped("%s\n%s\n",
							objective->getName(),
							objective->getDescription());
					}*/
				}
				ImGui::EndGroup();
			}
			ImGui::End();
		}
		if (showPostProcessingWindow) {
			if (ImGui::Begin("Post-processing", &showPostProcessingWindow)) {
				PPManager::s_instance->buildUI(uiact);
			}
			ImGui::End();
		}
		if (showAugmentations) {
			if (ImGui::Begin("Augmentations", &showAugmentations)) {
				for (auto i=0u; i<kUpgradeCount; i++) {
					auto *upgrade = augmentationSystem.upgrades[i];
					if (typeid(*upgrade) == typeid(UpgradeDescriptor_uint32)) {
						auto *upgrade_uint32 = static_cast<UpgradeDescriptor_uint32*>(upgrade);
						ImGui::DragInt(upgrade->getName(), (int*)&upgrade_uint32->m_uint);
					}
					else if (typeid(*upgrade) == typeid(UpgradeDescriptor_bool8)) {
						auto *upgrade_bool8 = static_cast<UpgradeDescriptor_bool8*>(upgrade);
						ImGui::Checkbox(upgrade->getName(), &upgrade_bool8->m_bool);
					}
					else if (typeid(*upgrade) == typeid(UpgradeDescriptor_float)) {
						auto *upgrade_float = static_cast<UpgradeDescriptor_float*>(upgrade);
						ImGui::DragFloat(upgrade->getName(), &upgrade_float->m_float);
					}
				}
			}
			ImGui::End();
		}
		if (showInventory) {
			if (ImGui::Begin("Inventory", &showInventory)) {
				ImGui::Text("%d free cells", inventoryContainer.totalFreeCells());

				ImVec2 topLeft = ImGui::GetCursorPos();
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
				uint32_t gridScale = 40;
				uint32_t gap = 2;

				ImGui::Dummy(ImVec2 { 6.f*gridScale, 6.f*gridScale });

				for (InventorySlot *slot : inventoryContainer.collectAllSlots()) {
					uint32_t dtpId = slot->dtpId;
					auto *pickup = (dtp::Pickup*)cdc::g_resolveSections[7]->GetBasePointer(dtpId);
					uint32_t textureId = slot->transpose ? pickup->texture8 : pickup->texture10;
					if (pickup->width && pickup->height && textureId) {
						auto *resource = (cdc::RenderResource*)cdc::g_resolveSections[5]->GetBasePointer(textureId);
						if (auto tex = dynamic_cast<cdc::PCDX11Texture*>(resource)) {
							ImGui::PushID(1000 * gridScale*slot->x + gridScale*slot->y);
							ImGui::SetCursorPos(ImVec2 {
								topLeft.x + gridScale*slot->x,
								topLeft.y + gridScale*slot->y});
							ImVec2 size(
								gridScale * pickup->width - gap,
								gridScale * pickup->height - gap);
							if (slot->transpose)
								std::swap(size.x, size.y);
							if (ImGui::ImageButton("", tex->createShaderResourceView2(), size)) {
								/* could do something here */
							}
							ImGui::PopID();
						}
					}
				}

				ImGui::PopStyleVar();
				ImGui::SetCursorPos(ImVec2 { topLeft.x, topLeft.y + 6*gridScale });

				for (InventorySlot *slot : inventoryContainer.collectAllSlots()) {
					uint32_t dtpId = slot->dtpId;
					auto *pickup = (dtp::Pickup*)cdc::g_resolveSections[7]->GetBasePointer(dtpId);
					ImGui::Text("%d x [%05x] %s (%dx%d, category %d) -> %x",
						slot->count,
						dtpId,
						localstr_get(pickup->nameStringIndex),
						pickup->width,
						pickup->height,
						pickup->category,
						pickup->dtpId48);
				}
			}
			ImGui::End();
			if (ImGui::Begin("Shop", &showInventory)) {
				for (uint32_t dtpId : pickupDatabase) {
					auto *pickup = cdc::getDtp<dtp::Pickup>(dtpId);
					if (!pickup) continue;
					ImGui::PushID(dtpId);
					if (ImGui::SmallButton("+10")) {
						inventoryContainer.add(dtpId, 10, nullptr, nullptr);
					}
					ImGui::SameLine();
					if (ImGui::SmallButton("+1")) {
						inventoryContainer.add(dtpId, 1, nullptr, nullptr);
					}
					ImGui::SameLine();
					ImGui::Text("[%05x] %s (%dx%d, category %d) -> %x",
						dtpId,
						localstr_get(pickup->nameStringIndex),
						pickup->width,
						pickup->height,
						pickup->category,
						pickup->dtpId48);
					ImGui::PopID();
				}
			}
			ImGui::End();
		}
		buildPopupsUI();
		if (smoke) ImGui::EndFrame();
#else
		if (const ObjectScreen *screen = SCREEN_Get()) // nothing can draw it
			UBEROBJECT_LeaveScreen(screen->object, screen->section, SCREEN_ClosedTrigger(screen->kind));
#endif

		icarus::video::draw();
		renderDevice->drawRenderLists();
		if (displaySmoke && menuFrames == 59 &&
		    !reportSceneFrame(baseDevice, baseDeviceContext, renderContext->renderTarget2C->getTextureResource(), 900)) {
			exitCode = 1; goto end;
		}
#if ENABLE_IMGUI
		if (!displayAdjustmentFailed) {
			std::string adjustmentError;
			if (!displayAdjustment.apply(baseDevice, baseDeviceContext, renderContext->frameBuffer,
			                             settings.value("Brightness"), settings.value("Contrast"), adjustmentError)) {
				std::fprintf(stderr, "Display adjustment: %s\n", adjustmentError.c_str());
				displayAdjustmentFailed = true;
			}
		}
#endif
		if (displaySmoke && menuFrames == 59 &&
		    !reportSceneFrame(baseDevice, baseDeviceContext, renderContext->renderTarget2C->getTextureResource(), 901)) {
			exitCode = 1; goto end;
		}
		if (menuSmoke) {
			++menuFrames;
#if ENABLE_IMGUI
			if (mainMenuActive && !movieMenu->active()) { std::fprintf(stderr, "Menu smoke: movie failed\n"); exitCode = 1; goto end; }
#endif
#if ENABLE_IMGUI
            if(journalSmoke&&objectivesOpen){
                ++journalFrames;
                if(!gamePaused||mouseLook){exitCode=1;goto end;}
                if(journalRounds==1&&journalFrames==29&&std::getenv("ICARUS_MISSION_SMOKE_KEYBOARD")){
                    // The details start with the top row, and Down goes to the row below it.
                    if(!objectivesMovie){std::fprintf(stderr,"Mission keyboard smoke: the missions screen failed\n");exitCode=1;goto end;}
                    const auto rows=objectivesMovie->missionRowTitles();
                    const auto selected=objectivesMovie->missionDetailText();
                    auto shows=[](const std::string& text,const std::string& title){return !title.empty()&&text.find(title+'\n')!=std::string::npos;};
                    if(rows.size()<2||!shows(missionKeyboardInitial,rows[0])||shows(missionKeyboardInitial,rows[1])||!shows(selected,rows[1])){std::fprintf(stderr,"Mission keyboard smoke: Down did not go from the first row to the second\n");exitCode=1;goto end;}
                    std::fprintf(stderr,"Mission keyboard smoke: Down went from the first row to the second\n");
                }
                if(journalFrames==30){if(!reportSceneFrame(baseDevice,baseDeviceContext,renderContext->renderTarget2C->getTextureResource(),300+journalRounds)){exitCode=1;goto end;}if(const char* capture=std::getenv("ICARUS_SCENE_CAPTURE")){const auto path=std::string(capture)+".movie."+std::to_string(journalRounds)+".ppm";std::string captureError;if(!objectivesMovie->capturePreview(path,captureError)){std::fprintf(stderr,"Mission movie capture: %s\n",captureError.c_str());exitCode=1;goto end;}}}
            }
            if(journalSmoke&&journalRounds==2&&!objectivesOpen&&menuWorldFrames>=30){std::fprintf(stderr,"Journal smoke: bound-key and Escape cycles passed\n");goto end;}
            if(pauseSmoke&&gamePaused&&pauseMovie&&pauseMovie->confirmationShowing()&&pauseTestFrames==110)
                if(!reportSceneFrame(baseDevice,baseDeviceContext,renderContext->renderTarget2C->getTextureResource(),200+titleReturns*10+pauseRounds)){exitCode=1;goto end;}
#endif
			if(menuFrames==120)std::fprintf(stderr,"Settings smoke: horizontal FOV %.0f, vertical %.6f, mouse %.3f/%.3f, subtitle %.0f, bus gains %.3f/%.3f/%.3f\n",settings.value("FOV"),renderViewport.fov,settings.mouseGain(false),settings.mouseGain(true),settings.value("Subtitle"),cdc::AudioBusGain(cdc::AudioBus::Effects),cdc::AudioBusGain(cdc::AudioBus::Music),cdc::AudioBusGain(cdc::AudioBus::Dialog));
			if (menuFrames == 60 || menuFrames == 120 || (!std::strcmp(menuSmoke,"prompt")&&menuFrames==140)) {
				if (!reportSceneFrame(baseDevice, baseDeviceContext, renderContext->renderTarget2C->getTextureResource(), menuFrames)) { exitCode = 1; goto end; }
			}
			if (!std::strcmp(menuSmoke, "idle") && menuFrames == (bootVideoSmoke ? 240u : 120u)) {
				if (bootVideoSmoke && icarus::video::active()) { std::fprintf(stderr, "Video smoke: boot logo did not finish\n"); exitCode = 1; }
				std::fprintf(stderr, "Menu smoke: idle playback passed\n"); goto end;
			}
			#if ENABLE_IMGUI
            if (!mainMenuActive && startupUnit && menuSmoke && pauseSmoke && !gamePaused && menuWorldFrames==5+pauseRounds*10 && pauseRounds<2 && !pauseTestFrames) {
                pauseMovie=std::make_unique<icarus::movie::EngineMenu>();gamePaused=pauseMovie->initialize(renderDevice->getD3DDeviceContext(),true,0,&settings);
                if(!gamePaused){exitCode=1;goto end;}mouseLook=false;mouseKeyboard->setCursorGrab(false);
                std::fprintf(stderr,"Menu smoke: pause opened\n");
            }
#endif
            if (!mainMenuActive && startupUnit && !gamePaused){
                ++menuWorldFrames;
                if(firstLevelTrace&&(menuWorldFrames==1||menuWorldFrames%60==0)){
                    size_t missions=0,objectives=0,scenarios=0;
                    for(auto* mission:objectiveManager.m_missions)if(mission&&mission->m_state!=ObjectiveState::kNotAssigned&&mission->m_state!=ObjectiveState::kDeleted){++missions;for(auto* objective:mission->m_primaryObjectives)if(objective&&!objective->isInState(ObjectiveState::kNotAssigned))++objectives;for(auto* objective:mission->m_secondaryObjectives)if(objective&&!objective->isInState(ObjectiveState::kNotAssigned))++objectives;}
                    for(auto* scenario:SCENARIO_GetAll())if(scenario&&scenario->active)++scenarios;
                    const auto feet=camera.getFeet();std::fprintf(stderr,"First-level frame=%u seconds=%.2f map=%s feet=%.1f,%.1f,%.1f assigned_missions=%zu assigned_objectives=%zu active_scenarios=%zu\n",menuWorldFrames,menuWorldFrames/30.f,sceneName,feet.x,feet.y,feet.z,missions,objectives,scenarios);
                }
				if(menuWorldFrames==(fullVideoSmoke?900u:firstLevelTrace?600u:90u)){if(!firstLevelTrace&&!std::strcmp(menuSmoke,"prompt")&&(!promptFound||!promptLost)){exitCode=1;goto end;}if(firstLevelTrace){if(!reportSceneFrame(baseDevice,baseDeviceContext,renderContext->renderTarget2C->getTextureResource(),600)){exitCode=1;goto end;}if(traceWalkEnabled&&!traceWalkReached){const auto feet=camera.getFeet();std::fprintf(stderr,"First-level walk stopped short x=%.1f y=%.1f target=%.1f,%.1f\n",feet.x,feet.y,traceTargetX,traceTargetY);}}std::fprintf(stderr,"Menu smoke: loaded %s and ran %u world frames\n",sceneName,menuWorldFrames);if(fullVideoSmoke){std::fprintf(stderr,"Video smoke: opening video did not finish\n");exitCode=1;}goto end;}
            }
			if (pauseSmoke && titleReturns==2 && mainMenuActive && titleFrames==60) { std::fprintf(stderr,"Menu smoke: two title/restart cycles passed\n");goto end;}
            if (menuFrames >= (fullVideoSmoke?1200u:firstLevelTrace?900u:pauseSmoke?900u:360u)) { std::fprintf(stderr, "Menu smoke: action timed out\n"); exitCode = 1; goto end; }
		}

		static const bool weaponCapture = std::getenv("ICARUS_WEAPON_SMOKE") && std::getenv("ICARUS_SCENE_CAPTURE");
		if (weaponCapture && startupUnit && !icarus::video::active()) {
			static uint32_t frames = 0;
			if (++frames % 150 == 0 && frames <= 1500)
				reportSceneFrame(baseDevice, baseDeviceContext, renderContext->renderTarget2C->getTextureResource(), frames);
		}

		if (smoke && ++smokeFrames == smokeFrameLimit) {
			if (!reportSceneFrame(baseDevice, baseDeviceContext, renderContext->renderTarget2C->getTextureResource(), smokeLoads + 1))
				exitCode = 1;
			const auto *admd = startupUnit->level->admdData;
			uint32_t meshRefs = 0, animated = 0, markerSounds = 0;
			for (uint32_t i = 0; i < admd->numIMFRefs; ++i)
				if (const auto *mesh = cdc::GetIMFPointerFromId(admd->imfrefs[i].dtpID); mesh && mesh->pRenderModel)
					++meshRefs;
			for (const auto *instance : InstanceManager::s_instances)
				if (instance->animComponentV2 && instance->animComponentV2->graphOutput) ++animated;
			for (uint32_t i = 0; i < admd->m_SfxMarkerCount; ++i) {
				const auto *marker = admd->m_ppSfxMarkers[i];
				if (!marker || !marker->soundHandles) continue;
				for (uint32_t j = 0; j < marker->numSounds; ++j)
					if (marker->soundHandles[j].isSet() && *marker->soundHandles[j]) ++markerSounds;
			}
			std::fprintf(stderr, "Scene smoke runtime: IMF references with meshes %u/%u, animated instances %u, active marker sounds %u\n",
				meshRefs, admd->numIMFRefs, animated, markerSounds);
			if (showScenery)
				std::fprintf(stderr, "Scene smoke scenery drawn: %u/%u\n", sceneryDrawn, admd->numIMFRefs);
			reportSceneResources(*renderDevice, "loaded", smokeLoads + 1);
			recycleRMI.clear();
			renderTerrainInstances.clear();
			OBJECTPARTICLES_LeaveLevel();
			SEQUENCER_Destroy();
			SCENARIO_Destroy();
			STREAM_DumpUnit(startupUnit, false);
			if (masterUnit)
				STREAM_DumpUnit(masterUnit, false);
			masterUnit = nullptr;
			STREAM_FreeResources();
			startupUnit = nullptr;
			smokeFrames = 0;
			reportSceneResources(*renderDevice, "unloaded", smokeLoads + 1);
			if (exitCode || ++smokeLoads == smokeCycles) goto end;
		}

		///////////////////////////////////////////////////////////////////////////////////////////

		renderContext->present();

		for (auto unit: removeInstancesAfterRender)
			STREAM_RemoveInstancesWithIDInInstanceList(unit, /*DoSave=*/false);
		if (!unloadAfterRender.empty()) renderTerrainInstances.clear();
		for (auto unit: unloadAfterRender)
			STREAM_DumpUnit(unit, /*DoSave=*/false);
		STREAM_FreeResources(); // called through RenderG2_EndScene in DXHR

	}
end:
	WEAPON_LeaveLevel();
	OBJECTPARTICLES_LeaveLevel();
	icarus::video::shutdown();
#if ENABLE_IMGUI
	deviceScreen.Close();
	FrameImages<ID3D11ShaderResourceView>::Get().Clear();
#endif
    if(!settingsStore.flush())std::fprintf(stderr,"Settings save: %s\n",settingsStore.error.c_str());
#if ENABLE_IMGUI 
	ImGui_ImplDX11_Shutdown();
#ifdef _WIN32
	ImGui_ImplWin32_Shutdown();
#else
	ImGui_ImplSDL3_Shutdown();
#endif
	ImGui::DestroyContext();
#endif

	// maybe it's bad to bypass ObjectManager
	globalLoadingResolveObject->Release();
	emailDatabase->Release();
	ireaderDatabase->Release();
	obj5->Release();
	obj4->Release();
	obj3->Release();

	delete lightRenderModelInstance;
	cdc::releaseObject(lightIndex);
	cdc::releaseObject(bottleIndex);

	return exitCode;
}

void ImGuiDrawable::draw(uint32_t funcSetIndex, IRenderDrawable *other) {
#if ENABLE_IMGUI
	if (renderImGui) {
		if (lastMinuteAdditions)
			lastMinuteAdditions();
		ImGui::Render();
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	} else {
		ImGui::EndFrame();
	}
#endif
	if (scaleformDraw)
		scaleformDraw();
}
