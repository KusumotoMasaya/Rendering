#include "core/ImGuiManager.h"

#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/Window.h"
#include "core/Rain.h"
#include "third_party/imgui/imgui.h"
#include "third_party/imgui/imgui_impl_dx12.h"
#include "third_party/imgui/imgui_impl_win32.h"
#include "third_party/imgui/ImGuizmo.h"

#include "core/ToneMapper.h"
#include <core/DeferredLighter.h>
#include <core/VolumetricFogger.h>
#include <core/Bloomer.h>
#include <core/Reflector.h>
#include <core/GlobalIlluminator.h>
#include <core/DLSS.h>
#include "Serialization/LightsSerializer.h"
#include "Serialization/SettingsSerializer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include <DirectXTex.h>
#include <wincodec.h>

using namespace DirectX;

namespace
{
	//============================================================
	// Scene の ImGui::Image 矩形（スクリーン座標）
	//============================================================
	static ImVec2 gSceneImageMin = ImVec2(0, 0);
	static ImVec2 gSceneImageMax = ImVec2(0, 0);
	static bool   gHasSceneImageRect = false;

	//============================================================
	// ライト選択状態（ファイル内グローバル）
	//============================================================
	static int gSelPoint = 0;
	static int gSelSpot = 0;

	//============================================================
	// ImGuizmo 状態（ファイル内グローバル）
	//============================================================
	static bool                 gUseGizmo = true;
	static ImGuizmo::OPERATION  gGizmoOp = ImGuizmo::TRANSLATE;
	static ImGuizmo::MODE       gGizmoMode = ImGuizmo::WORLD;

	//============================================================
	// SceneWindow から触るためのライト配列とカメラ（ファイル内グローバル）
	//============================================================
	static std::vector<PointLight>* gPointLights = nullptr;
	static std::vector<SpotLight>* gSpotLights = nullptr;
	static DirectionalLight* gDirLight = nullptr;
	static AmbientLight* gAmbLight = nullptr;

	static XMMATRIX gCameraView;
	static XMMATRIX gCameraProj;
	static bool     gHasCamera = false;

	static std::string gLightsStatus;
	static bool gLightsStatusIsError = false;
	static std::string gSettingsStatus;
	static bool gSettingsStatusIsError = false;
	static bool gRequestCapture = false;
	static std::string gCaptureStatus;
	static bool gCaptureStatusIsError = false;

	static std::string BuildCaptureFilename()
	{
		const auto now = std::chrono::system_clock::now();
		std::time_t time = std::chrono::system_clock::to_time_t(now);
		std::tm localTime{};
	#if defined(_WIN32)
		localtime_s(&localTime, &time);
	#else
		localtime_r(&time, &localTime);
	#endif
		std::ostringstream oss;
		oss << "render_"
			<< std::put_time(&localTime, "%Y%m%d_%H%M%S")
			<< ".png";
		return oss.str();
	}

	static std::string HrToString(HRESULT hr)
	{
		char* msg = nullptr;
		FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
					   nullptr, hr, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
					   (LPSTR)&msg, 0, nullptr);

		std::ostringstream oss;
		oss << "hr=0x" << std::hex << (uint32_t)hr;
		if (msg) { oss << " (" << msg << ")"; LocalFree(msg); }
		return oss.str();
	}

	static bool SaveRenderTargetToPng(
		const DX12::RenderTarget& renderTarget,
		const std::wstring& path,
		std::string& errorMessage)
	{
		DirectX::ScratchImage captured;

		auto& commandQueue = DX12::Renderer::GetCommandQueue();
		HRESULT hr = DirectX::CaptureTexture(
			commandQueue.Get().Get(),
			renderTarget,
			false,
			captured,
			D3D12_RESOURCE_STATE_RENDER_TARGET,
			D3D12_RESOURCE_STATE_RENDER_TARGET);

		if (FAILED(hr))
		{
			errorMessage = std::string("CaptureTexture 失敗: ") + HrToString(hr);
			return false;
		}

		const DirectX::Image* img = captured.GetImage(0, 0, 0);
		if (!img || !img->pixels)
		{
			errorMessage = "CaptureTexture は成功したが Image が空";
			return false;
		}

		hr = DirectX::SaveToWICFile(
			*img,
			DirectX::WIC_FLAGS_NONE,
			GUID_ContainerFormatPng,
			path.c_str(),
			&GUID_WICPixelFormat24bppBGR);

		if (FAILED(hr))
		{
			errorMessage = std::string("SaveToWICFile 失敗: ") + HrToString(hr);
			return false;
		}

		return true;
	}

	enum class GizmoTarget
	{
		None,
		Point,
		Spot,
		Directional,
	};

	static GizmoTarget gGizmoTarget = GizmoTarget::Point;

	//============================================================
	// ImGuizmo 用変換（行優先）
	//============================================================
	static void ToGuizmoMat(CXMMATRIX m, float out16[16])
	{
		XMFLOAT4X4 t;
		XMStoreFloat4x4(&t, m);
		std::memcpy(out16, &t, sizeof(float) * 16);
	}

	static XMMATRIX FromGuizmoMat(const float in16[16])
	{
		XMFLOAT4X4 t;
		std::memcpy(&t, in16, sizeof(float) * 16);
		return XMLoadFloat4x4(&t);
	}

	static XMMATRIX MakeRotFromForward(XMVECTOR forward)
	{
		forward = XMVector3Normalize(forward);
		XMVECTOR up = XMVectorSet(0, 1, 0, 0);

		float d = std::fabs(XMVectorGetX(XMVector3Dot(forward, up)));
		if (d > 0.99f) up = XMVectorSet(0, 0, 1, 0);

		// LookTo は View 行列なので、逆がワールド回転相当
		XMMATRIX view = XMMatrixLookToLH(XMVectorZero(), forward, up);
		return XMMatrixInverse(nullptr, view);
	}

	static void ClampSel(int& sel, int count)
	{
		if (count <= 0) { sel = 0; return; }
		if (sel < 0) sel = 0;
		if (sel >= count) sel = count - 1;
	}
}

bool ImGuiManager::Initialize()
{
	auto& device = DX12::Renderer::GetDevice();
	auto& resDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	auto& rtvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	auto& swapChain = DX12::Renderer::GetSwapChain();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

	ImGui::StyleColorsDark();

	if (!ImGui_ImplWin32_Init(Window::GetHandle()))
		return false;

	ImGui_ImplDX12_InitInfo initInfo = {};
	initInfo.Device = device;
	initInfo.CommandQueue = DX12::Renderer::GetCommandQueue();
	initInfo.NumFramesInFlight = BackBufferCount;
	initInfo.RTVFormat = swapChain.GetDesc().Format;
	initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
	initInfo.SrvDescriptorHeap = resDescHeap;

	initInfo.LegacySingleSrvCpuDescriptor =
		D3D12_CPU_DESCRIPTOR_HANDLE{
		resDescHeap.GetStartCPUHandle().ptr +
		device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) *
		resDescHeap.GetOffset()
	};

	initInfo.LegacySingleSrvGpuDescriptor =
		D3D12_GPU_DESCRIPTOR_HANDLE{
		resDescHeap.GetStartGPUHandle().ptr +
		device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) *
		resDescHeap.GetOffset()
	};

	if (!ImGui_ImplDX12_Init(&initInfo))
		return false;

#pragma warning(push)
#pragma warning(disable:4996)
	DX12::Renderer::GetDescriptorHeap().StepOffset(); // [[deprecated]] 回避
#pragma warning(pop)

	const float fontSize = ceil(static_cast<float>(Window::GetHeight()) * 0.02f);
	io.Fonts->AddFontFromFileTTF(
		"assets/font/SourceHanCodeJP-Medium.otf",
		fontSize,
		nullptr,
		io.Fonts->GetGlyphRangesJapanese()
	);

	FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 0.0f };
	if (!imguiTarget.Create(
		L"ImGuiTarget",
		device,
		swapChain.GetDesc().Format,
		Scene::GetOutputWidth(),
		Scene::GetOutputHeight(),
		clearColor
	)) return false;

	if (!rtvDescHeap.Allocate(imguiTarget)) return false;


	return isInitialized = true;
}

void ImGuiManager::NewFrame()
{
	ImGui_ImplDX12_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
	ImGuizmo::BeginFrame();

	constexpr ImVec4 Blue = ImVec4(0.0f, 0.5f, 1.0f, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_TitleBg, Blue);
	ImGui::PushStyleColor(ImGuiCol_TitleBgActive, Blue);
	ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, Blue);
}

void ImGuiManager::SceneWindow()
{
	// このフレームの SceneRect をリセット（Image を描いた時だけ true になる）
	gHasSceneImageRect = false;

	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

	ImGui::SetNextWindowBgAlpha(1.0f);
	ImGui::SetNextWindowPos(ImVec2(0, 0));
	ImGui::SetNextWindowSize(ImVec2(
		static_cast<float>(Window::GetWidth()) * (2.0f / 3.0f),
		static_cast<float>(Window::GetHeight()) * (2.0f / 3.0f) + ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.y
	));

	if (ImGui::Begin("Scene", nullptr,
		ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoScrollbar |
		ImGuiWindowFlags_NoBringToFrontOnFocus))
	{
		auto DrawTarget = [&](D3D12_GPU_DESCRIPTOR_HANDLE srv, ImVec2 size)
		{
			ImGui::Image(srv.ptr, size);

			// Scene の Image 矩形を保存（スクリーン座標）
			gSceneImageMin = ImGui::GetItemRectMin();
			gSceneImageMax = ImGui::GetItemRectMax();
			gHasSceneImageRect = true;
		};

		const ImVec2 imgSize(
			static_cast<float>(Window::GetWidth()) * (2.0f / 3.0f),
			static_cast<float>(Window::GetHeight()) * (2.0f / 3.0f)
		);

		if (ImGui::BeginTabBar("SceneTabs"))
		{
			if (ImGui::BeginTabItem("Albedo"))
			{
				DrawTarget(
					Scene::GetAlbedoTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Normal"))
			{
				DrawTarget(
					Scene::GetNormalTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Emissive"))
			{
				DrawTarget(
					Scene::GetEmissiveTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("MotionVector"))
			{
				DrawTarget(
					Scene::GetMotionVectorTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Depth"))
			{
				DrawTarget(
					Scene::GetDepthTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Lighting"))
			{
				DrawTarget(
					DeferredLighter::GetLightingTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("RawIlluminate"))
			{
				DrawTarget(
					GlobalIlluminator::GetRawIlluminateTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Denoised"))
			{
				DrawTarget(
					GlobalIlluminator::GetDenoisedTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("GIHistory"))
			{
				DrawTarget(
					GlobalIlluminator::GetHistoryTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("QuaterBlur"))
			{
				DrawTarget(
					GlobalIlluminator::GetQuarterBlurTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("HalfBlur"))
			{
				DrawTarget(
					GlobalIlluminator::GetHalfBlurTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Reflect"))
			{
				DrawTarget(
					Reflector::GetReflectTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("DLSS"))
			{
				DrawTarget(
					DLSS::GetDLSSTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("FogVolume"))
			{
				DrawTarget(
					VolumetricFogger::GetFogVolumeTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Fog"))
			{
				DrawTarget(
					VolumetricFogger::GetFogTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Scratch"))
			{
				DrawTarget(
					Bloomer::GetScratchTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Bloom"))
			{
				DrawTarget(
					Bloomer::GetBloomTarget().GetSRVGPUHandle(),
					imgSize
				);
				ImGui::EndTabItem();
			}

			static bool first = true;
			ImGuiTabItemFlags tmFlags = first ? ImGuiTabItemFlags_SetSelected : 0;
			if (ImGui::BeginTabItem("ToneMapping", nullptr, tmFlags))
			{
				DrawTarget(
					ToneMapper::GetToneMappingTarget().GetSRVGPUHandle(),
					ImVec2(Window::GetWidth() * (2.0f / 3.0f), Window::GetHeight() * (2.0f / 3.0f))
				);
				ImGui::EndTabItem();
			}
			first = false;

			ImGui::EndTabBar();
		}

		if (gUseGizmo && gHasSceneImageRect && gHasCamera)
		{
			float view16[16], proj16[16];
			ToGuizmoMat(gCameraView, view16);
			ToGuizmoMat(gCameraProj, proj16);

			ImGuizmo::SetOrthographic(false);
			ImGuizmo::SetDrawlist(); // 現在の "Scene" ウィンドウの DrawList
			ImGuizmo::SetRect(
				gSceneImageMin.x,
				gSceneImageMin.y,
				gSceneImageMax.x - gSceneImageMin.x,
				gSceneImageMax.y - gSceneImageMin.y
			);

			switch (gGizmoTarget)
			{
			case GizmoTarget::Point:
				// ---- Point（Translate）
				if (gPointLights && !gPointLights->empty())
				{
					ClampSel(gSelPoint, (int)gPointLights->size());
					PointLight& L = (*gPointLights)[gSelPoint];

					XMMATRIX m = XMMatrixTranslation(L.position.x, L.position.y, L.position.z);
					float obj16[16];
					ToGuizmoMat(m, obj16);

					ImGuizmo::Manipulate(view16, proj16, ImGuizmo::TRANSLATE, gGizmoMode, obj16);

					if (ImGuizmo::IsUsing())
					{
						XMMATRIX out = FromGuizmoMat(obj16);
						XMFLOAT4X4 o; XMStoreFloat4x4(&o, out);
						L.position = XMFLOAT3(o._41, o._42, o._43);
					}
				}
				break;

			case GizmoTarget::Spot:
				// ---- Spot（Translate / Rotate）
				if (gSpotLights && !gSpotLights->empty())
				{
					ClampSel(gSelSpot, (int)gSpotLights->size());
					SpotLight& L = (*gSpotLights)[gSelSpot];

					XMVECTOR dir = XMVector3Normalize(XMLoadFloat3(&L.direction));
					if (XMVectorGetX(XMVector3LengthSq(dir)) < 1e-12f)
						dir = XMVectorSet(0, -1, 0, 0);

					XMMATRIX rot = MakeRotFromForward(dir);
					XMVECTOR q = XMQuaternionRotationMatrix(rot);
					XMVECTOR t = XMLoadFloat3(&L.position);

					XMMATRIX m = XMMatrixAffineTransformation(
						XMVectorSet(1, 1, 1, 0),
						XMVectorZero(),
						q,
						t
					);

					float obj16[16];
					ToGuizmoMat(m, obj16);

					ImGuizmo::OPERATION op =
						(gGizmoOp == ImGuizmo::ROTATE) ? ImGuizmo::ROTATE : ImGuizmo::TRANSLATE;

					ImGuizmo::Manipulate(view16, proj16, op, gGizmoMode, obj16);

					if (ImGuizmo::IsUsing())
					{
						XMMATRIX out = FromGuizmoMat(obj16);

						XMVECTOR sV, rQ, tV;
						if (XMMatrixDecompose(&sV, &rQ, &tV, out))
						{
							XMStoreFloat3(&L.position, tV);

							// ローカル +Z をスポット方向にする
							XMVECTOR fwd = XMVectorSet(0, 0, 1, 0);
							XMVECTOR newDir = XMVector3Normalize(XMVector3Rotate(fwd, rQ));
							XMStoreFloat3(&L.direction, newDir);
						}
					}
				}
				break;

			case GizmoTarget::Directional:
				// ---- Directional（Rotateのみ）
				if (gDirLight)
				{
					DirectionalLight& L = *gDirLight;

					XMVECTOR dir = XMVector3Normalize(XMLoadFloat3(&L.srData.direction));
					if (XMVectorGetX(XMVector3LengthSq(dir)) < 1e-12f)
						dir = XMVectorSet(0, -1, 0, 0);

					// Directional は位置が無いので「カメラ前方に仮のピボット」を置く
					XMMATRIX invView = XMMatrixInverse(nullptr, gCameraView);
					XMFLOAT4X4 iv; XMStoreFloat4x4(&iv, invView);
					XMVECTOR camPos = XMVectorSet(iv._41, iv._42, iv._43, 1.0f);
					XMVECTOR camFwd = XMVector3Normalize(XMVectorSet(iv._31, iv._32, iv._33, 0.0f));
					XMVECTOR pivot = camPos + camFwd * 5.0f;

					XMMATRIX rot = MakeRotFromForward(dir);
					XMMATRIX m = rot * XMMatrixTranslationFromVector(pivot);

					float obj16[16];
					ToGuizmoMat(m, obj16);

					ImGuizmo::Manipulate(view16, proj16, ImGuizmo::ROTATE, gGizmoMode, obj16);

					if (ImGuizmo::IsUsing())
					{
						XMMATRIX out = FromGuizmoMat(obj16);

						XMVECTOR sV, rQ, tV;
						if (XMMatrixDecompose(&sV, &rQ, &tV, out))
						{
							XMVECTOR fwd = XMVectorSet(0, 0, 1, 0);
							XMVECTOR newDir = XMVector3Normalize(XMVector3Rotate(fwd, rQ));
							XMStoreFloat3(&L.srData.direction, newDir);
						}
					}
				}
				break;

			case GizmoTarget::None:
			default:
				// 何もしない
				break;
			}
		}
	}

	ImGui::End();
	ImGui::PopStyleVar();
}

//============================================================
// LightsWindow（UIのみ。Gizmo 操作は SceneWindow 側で実行）
//============================================================
void ImGuiManager::LightsWindow(
	std::vector<PointLight>& pl,
	std::vector<SpotLight>& sl,
	DirectionalLight& dl,
	AmbientLight& al,
	CXMMATRIX cameraView,
	CXMMATRIX cameraProj
)
{
	// SceneWindow からアクセスするためにグローバルへ保存
	gPointLights = &pl;
	gSpotLights = &sl;
	gDirLight = &dl;
	gAmbLight = &al;
	gCameraView = cameraView;
	gCameraProj = cameraProj;
	gHasCamera = true;

	// ホットキー
	if (ImGui::IsKeyPressed(ImGuiKey_W)) gGizmoOp = ImGuizmo::TRANSLATE;
	if (ImGui::IsKeyPressed(ImGuiKey_E)) gGizmoOp = ImGuizmo::ROTATE;
	if (ImGui::IsKeyPressed(ImGuiKey_R)) gGizmoOp = ImGuizmo::SCALE; // Spot UI 側では Scale は無効化している

	ImGui::SetNextWindowBgAlpha(1.0f);
	ImGui::SetNextWindowPos(ImVec2(
		0,
		static_cast<float>(Window::GetHeight()) * (2.0f / 3.0f)
		+ ImGui::GetFrameHeight() * 2.0f
		+ ImGui::GetStyle().ItemSpacing.y
	));
	ImGui::SetNextWindowSize(ImVec2(
		Window::GetWidth() * (2.0f / 3.0f),
		Window::GetHeight()
		- (static_cast<float>(Window::GetHeight()) * (2.0f / 3.0f)
		   + ImGui::GetFrameHeight() * 2.0f
		   + ImGui::GetStyle().ItemSpacing.y)
	));

	if (ImGui::Begin("Lights", nullptr,
					 ImGuiWindowFlags_NoCollapse |
					 ImGuiWindowFlags_NoResize |
					 ImGuiWindowFlags_NoMove |
					 ImGuiWindowFlags_NoScrollbar))
	{
		const char* lightsPath = "JSON/lights.json";
		if (ImGui::Button("保存##LightsSave"))
		{
			std::string err;
			if (Serialization::SaveLights(lightsPath, pl, sl, dl, al, err))
			{
				gLightsStatus = "lights.json に保存しました";
				gLightsStatusIsError = false;
			}
			else
			{
				gLightsStatus = "lights.json の保存に失敗: " + err;
				gLightsStatusIsError = true;
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("変更破棄##LightsLoad"))
		{
			std::string err;
			if (Serialization::LoadLights(lightsPath, pl, sl, dl, al, err))
			{
				gLightsStatus = "lights.json を読み込みました";
				gLightsStatusIsError = false;
				ClampSel(gSelPoint, (int)pl.size());
				ClampSel(gSelSpot, (int)sl.size());
			}
			else
			{
				gLightsStatus = "lights.json の読み込みに失敗: " + err;
				gLightsStatusIsError = true;
			}
		}

		if (!gLightsStatus.empty())
		{
			ImVec4 color = gLightsStatusIsError ? ImVec4(1.0f, 0.3f, 0.3f, 1.0f)
				: ImVec4(0.4f, 1.0f, 0.4f, 1.0f);
			ImGui::TextColored(color, "%s", gLightsStatus.c_str());
		}

		ImGui::Separator();

		if (ImGui::BeginTabBar("LightsTabs"))
		{
			//============================================================
			// Point
			//============================================================
			if (ImGui::BeginTabItem("Point"))
			{
				gGizmoTarget = GizmoTarget::Point;

				ClampSel(gSelPoint, (int)pl.size());

				ImGui::BeginChild("PointLeft", ImVec2(260, 0), true);
				{
					if (ImGui::Button("Add##Point", ImVec2(-1, 0)))
					{
						pl.emplace_back(
							XMFLOAT3(0.0f, 2.0f, 0.0f),
							10.0f,
							XMFLOAT3(1.0f, 1.0f, 1.0f),
							1.0f
						);
						gSelPoint = (int)pl.size() - 1;
					}

					ImGui::BeginDisabled(pl.empty());
					if (ImGui::Button("Duplicate##Point", ImVec2(-1, 0)))
					{
						pl.emplace_back(pl[gSelPoint]);
						gSelPoint = (int)pl.size() - 1;
					}
					ImGui::EndDisabled();

					ImGui::BeginDisabled(pl.empty());
					if (ImGui::Button("Remove##Point", ImVec2(-1, 0)))
					{
						pl.erase(pl.begin() + gSelPoint);
						ClampSel(gSelPoint, (int)pl.size());
					}
					ImGui::EndDisabled();

					ImGui::Separator();
					if (pl.empty())
					{
						ImGui::TextUnformatted("No point lights.");
					}
					else
					{
						for (int i = 0; i < (int)pl.size(); ++i)
						{
							char label[64];
							std::snprintf(label, sizeof(label), "PointLight %d", i);
							if (ImGui::Selectable(label, gSelPoint == i))
								gSelPoint = i;
						}
					}
				}
				ImGui::EndChild();

				ImGui::SameLine();

				ImGui::BeginChild("PointRight", ImVec2(0, 0), true);
				{
					ImGui::SeparatorText("Gizmo");
					ImGui::Checkbox("Use Gizmo", &gUseGizmo);
					ImGui::SameLine();
					if (ImGui::RadioButton("World", gGizmoMode == ImGuizmo::WORLD)) gGizmoMode = ImGuizmo::WORLD;
					ImGui::SameLine();
					if (ImGui::RadioButton("Local", gGizmoMode == ImGuizmo::LOCAL)) gGizmoMode = ImGuizmo::LOCAL;

					ImGui::BeginDisabled(true);
					bool t = true;
					ImGui::RadioButton("Translate (W)", t);
					ImGui::EndDisabled();

					if (!pl.empty())
					{
						PointLight& L = pl[gSelPoint];

						ImGui::SeparatorText("Transform");
						bool changed = false;
						changed |= ImGui::DragFloat3("position", &L.position.x, 0.05f);
						changed |= ImGui::DragFloat("radius", &L.radius, 0.05f, 0.001f, 100000.0f, "%.3f");

						ImGui::SeparatorText("Light");
						ImGui::ColorEdit3("color", &L.color.x);
						ImGui::SliderFloat("intensity", &L.intensity, 0.00f, 1000.0f, "%.3f");
					}
					else
					{
						ImGui::TextUnformatted("Select/Add a point light.");
					}
				}
				ImGui::EndChild();

				ImGui::EndTabItem();
			}

			//============================================================
			// Spot
			//============================================================
			if (ImGui::BeginTabItem("Spot"))
			{
				gGizmoTarget = GizmoTarget::Spot;

				ClampSel(gSelSpot, (int)sl.size());

				ImGui::BeginChild("SpotLeft", ImVec2(260, 0), true);
				{
					if (ImGui::Button("Add##Spot", ImVec2(-1, 0)))
					{
						sl.emplace_back(
							XMFLOAT3(0.0f, 3.0f, 0.0f),
							25.0f,
							XMFLOAT3(0.0f, -1.0f, 0.0f),
							std::cos(XMConvertToRadians(20.0f)),
							XMFLOAT3(1.0f, 1.0f, 1.0f),
							1.0f
						);
						gSelSpot = (int)sl.size() - 1;
					}

					ImGui::BeginDisabled(sl.empty());
					if (ImGui::Button("Duplicate##Spot", ImVec2(-1, 0)))
					{
						sl.emplace_back(sl[gSelSpot]);
						gSelSpot = (int)sl.size() - 1;
					}
					ImGui::EndDisabled();

					ImGui::BeginDisabled(sl.empty());
					if (ImGui::Button("Remove##Spot", ImVec2(-1, 0)))
					{
						sl.erase(sl.begin() + gSelSpot);
						ClampSel(gSelSpot, (int)sl.size());
					}
					ImGui::EndDisabled();

					ImGui::Separator();
					if (sl.empty())
					{
						ImGui::TextUnformatted("No spot lights.");
					}
					else
					{
						for (int i = 0; i < (int)sl.size(); ++i)
						{
							char label[64];
							std::snprintf(label, sizeof(label), "SpotLight %d", i);
							if (ImGui::Selectable(label, gSelSpot == i))
								gSelSpot = i;
						}
					}
				}
				ImGui::EndChild();

				ImGui::SameLine();

				ImGui::BeginChild("SpotRight", ImVec2(0, 0), true);
				{
					ImGui::SeparatorText("Gizmo");
					ImGui::Checkbox("Use Gizmo", &gUseGizmo);

					ImGui::SameLine();
					if (ImGui::RadioButton("World", gGizmoMode == ImGuizmo::WORLD)) gGizmoMode = ImGuizmo::WORLD;
					ImGui::SameLine();
					if (ImGui::RadioButton("Local", gGizmoMode == ImGuizmo::LOCAL)) gGizmoMode = ImGuizmo::LOCAL;

					if (ImGui::RadioButton("Translate (W)", gGizmoOp == ImGuizmo::TRANSLATE)) gGizmoOp = ImGuizmo::TRANSLATE;
					ImGui::SameLine();
					if (ImGui::RadioButton("Rotate (E)", gGizmoOp == ImGuizmo::ROTATE)) gGizmoOp = ImGuizmo::ROTATE;
					ImGui::SameLine();
					ImGui::BeginDisabled(true);
					bool s = false; ImGui::RadioButton("Scale (R)", s);
					ImGui::EndDisabled();

					if (!sl.empty())
					{
						SpotLight& L = sl[gSelSpot];

						ImGui::SeparatorText("Transform");
						bool changed = false;
						changed |= ImGui::DragFloat3("position", &L.position.x, 0.05f);
						changed |= ImGui::DragFloat("radius", &L.radius, 0.05f, 0.001f, 100000.0f, "%.3f");

						ImGui::SeparatorText("Direction / Cone");
						changed |= ImGui::DragFloat3("direction", &L.direction.x, 0.01f);

						float outerDeg = XMConvertToDegrees(std::acos(std::clamp(L.cosOuterAngle, -1.0f, 1.0f)));
						if (ImGui::SliderFloat("Angle (deg)", &outerDeg, 0.1f, 179.0f, "%.2f"))
						{
							L.cosOuterAngle = std::cos(XMConvertToRadians(outerDeg));
							changed = true;
						}

						ImGui::SeparatorText("Light");
						ImGui::ColorEdit3("color", &L.color.x);
						ImGui::SliderFloat("intensity", &L.intensity, 0.00f, 1000.0f, "%.3f");
					}
					else
					{
						ImGui::TextUnformatted("Select/Add a spot light.");
					}
				}
				ImGui::EndChild();

				ImGui::EndTabItem();
			}

			//============================================================
			// Directional
			//============================================================
			if (ImGui::BeginTabItem("Directional"))
			{
				gGizmoTarget = GizmoTarget::Directional;

				ImGui::BeginChild("DirRight", ImVec2(0, 0), true);
				{
					ImGui::SeparatorText("Gizmo");
					ImGui::Checkbox("Use Gizmo", &gUseGizmo);
					ImGui::SameLine();
					if (ImGui::RadioButton("World", gGizmoMode == ImGuizmo::WORLD)) gGizmoMode = ImGuizmo::WORLD;
					ImGui::SameLine();
					if (ImGui::RadioButton("Local", gGizmoMode == ImGuizmo::LOCAL)) gGizmoMode = ImGuizmo::LOCAL;

					ImGui::BeginDisabled(true);
					bool rr = true; ImGui::RadioButton("Rotate (E)", rr);
					ImGui::EndDisabled();

					DirectionalLight& L = dl;

					ImGui::SeparatorText("Light");
					ImGui::DragFloat3("direction", &L.srData.direction.x, 0.01f);
					ImGui::ColorEdit3("color", &L.srData.color.x);
					ImGui::SliderFloat("intensity", &L.srData.intensity, 0.00f, 1000.0f, "%.3f");

					if (ImGui::Button("Normalize Direction##Dir", ImVec2(-1, 0)))
					{
						XMVECTOR d = XMVector3Normalize(XMLoadFloat3(&L.srData.direction));
						XMStoreFloat3(&L.srData.direction, d);
					}

					ImGui::SeparatorText("CSM (Read Only)");
					for (UINT c = 0; c < CascadeCount; ++c)
					{
						const Cascade& cs = L.srData.cascades[c];
						char hdr[64];
						std::snprintf(hdr, sizeof(hdr), "Cascade %u", c);
						if (ImGui::TreeNode(hdr))
						{
							ImGui::Text("splitNear: %.3f", cs.splitNear);
							ImGui::Text("splitFar : %.3f", cs.splitFar);
							ImGui::TreePop();
						}
					}
				}
				ImGui::EndChild();

				ImGui::EndTabItem();
			}

			//============================================================
			// Ambient
			//============================================================
			if (ImGui::BeginTabItem("Ambient"))
			{
				gGizmoTarget = GizmoTarget::None;

				ImGui::BeginChild("AmbRight", ImVec2(0, 0), true);
				{
					AmbientLight& L = al;

					ImGui::SeparatorText("Light");
					ImGui::ColorEdit3("color", &L.color.x);
					ImGui::SliderFloat("intensity", &L.intensity, 0.00f, 1000.0f, "%.3f");

					ImGui::SeparatorText("Gizmo");
					ImGui::TextUnformatted("Ambient は位置/向きが無いので ImGuizmo 対象外。");
				}
				ImGui::EndChild();

				ImGui::EndTabItem();
			}

			ImGui::EndTabBar();
		}

		ImGui::End();
	}
}

void ImGuiManager::BeginSettingsWindow()
{
        ImGui::SetNextWindowBgAlpha(1.0f);
        ImGui::SetNextWindowPos(ImVec2(Window::GetWidth() * (2.0f / 3.0f), 0.0f));
        ImGui::SetNextWindowSize(ImVec2(Window::GetWidth() * (1.0f / 3.0f), static_cast<float>(Window::GetHeight())));
        ImGui::Begin("Settings", nullptr,
                                 ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoScrollbar);

        const float windowRight = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x;
        const float buttonWidth = ImGui::CalcTextSize("PNG出力").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        const float buttonX = windowRight - buttonWidth - ImGui::GetStyle().WindowPadding.x;
        ImGui::SetCursorPosX(buttonX - ImGui::GetWindowPos().x);
        if (ImGui::Button("PNG出力"))
        {
                gRequestCapture = true;
                gCaptureStatus = "PNG 出力を要求しました";
                gCaptureStatusIsError = false;
        }

        if (!gCaptureStatus.empty())
        {
                ImVec4 color = gCaptureStatusIsError ? ImVec4(1.0f, 0.3f, 0.3f, 1.0f)
                                                     : ImVec4(0.4f, 1.0f, 0.9f, 1.0f);
                ImGui::TextColored(color, "%s", gCaptureStatus.c_str());
        }

        const char* settingsPath = "JSON/settings.json";
        if (ImGui::Button("保存##SettingsSave"))
        {
                std::string err;
                if (Serialization::SaveSettings(settingsPath, err))
                {
                        gSettingsStatus = "settings.json に保存しました";
                        gSettingsStatusIsError = false;
                }
                else
                {
                        gSettingsStatus = "settings.json の保存に失敗: " + err;
                        gSettingsStatusIsError = true;
                }
        }
        ImGui::SameLine();
        if (ImGui::Button("変更破棄##SettingsLoad"))
        {
                std::string err;
                if (Serialization::LoadSettings(settingsPath, err))
                {
                        gSettingsStatus = "settings.json を読み込みました";
                        gSettingsStatusIsError = false;
                }
                else
                {
                        gSettingsStatus = "settings.json の読み込みに失敗: " + err;
                        gSettingsStatusIsError = true;
                }
        }

        if (!gSettingsStatus.empty())
        {
                ImVec4 color = gSettingsStatusIsError ? ImVec4(1.0f, 0.3f, 0.3f, 1.0f)
                                                      : ImVec4(0.4f, 1.0f, 0.4f, 1.0f);
                ImGui::TextColored(color, "%s", gSettingsStatus.c_str());
        }

        const Camera& camera = Scene::GetCamera();
        const XMFLOAT3 eye = camera.GetEyePosition();
        const XMFLOAT3 focus = camera.GetFocusPosition();
        ImGui::SeparatorText("Camera");
        if (ImGui::Button("カメラ保存##CameraSave"))
        {
                std::string err;
                if (Serialization::SaveCameraSettings(settingsPath, err))
                {
                        gSettingsStatus = "camera を settings.json に保存しました";
                        gSettingsStatusIsError = false;
                }
                else
                {
                        gSettingsStatus = "camera の保存に失敗: " + err;
                        gSettingsStatusIsError = true;
                }
        }
        ImGui::Text("position: %.3f, %.3f, %.3f", eye.x, eye.y, eye.z);
        ImGui::Text("focus: %.3f, %.3f, %.3f", focus.x, focus.y, focus.z);

        ImGui::Separator();

        ImGui::BeginTabBar("SettingTabs");
}

void ImGuiManager::EndSettingsWindow()
{
        ImGui::EndTabBar();
	ImGui::End();
}

void ImGuiManager::CaptureSceneIfRequested(const DX12::RenderTarget& renderTarget)
{
        if (!gRequestCapture)
        {
                return;
        }

        gRequestCapture = false;

        namespace fs = std::filesystem;
        fs::path outputDir("output");
        std::error_code ec;
        fs::create_directories(outputDir, ec);
        if (ec)
        {
                gCaptureStatus = "出力フォルダの作成に失敗: " + ec.message();
                gCaptureStatusIsError = true;
                return;
        }

        fs::path outputPath = outputDir / BuildCaptureFilename();
        std::string errorMessage;
        if (SaveRenderTargetToPng(renderTarget, outputPath.wstring(), errorMessage))
        {
                gCaptureStatus = "PNG 出力完了: " + outputPath.string();
                gCaptureStatusIsError = false;
        }
        else
        {
                gCaptureStatus = "PNG 出力失敗: " + errorMessage;
                gCaptureStatusIsError = true;
        }
}

DX12::RenderTarget& ImGuiManager::Render(UINT backBufferIndex, DX12::CommandList& commandList)
{
	auto& cl = commandList;

	ImGui::PopStyleColor(3);

	DX12::ResourceBarriers bs;
	bs += DX12::ResourceBarriers::Transition(imguiTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
	if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

	UINT outputWidth = Scene::GetOutputWidth();
	UINT outputHeight = Scene::GetOutputHeight();
	D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<FLOAT>(outputWidth), static_cast<FLOAT>(outputHeight), 0.0f, 1.0f };
	D3D12_RECT scissorRect{ 0, 0, static_cast<LONG>(outputWidth), static_cast<LONG>(outputHeight) };
	cl->RSSetViewports(1, &viewport);
	cl->RSSetScissorRects(1, &scissorRect);
	cl->OMSetRenderTargets(1, &imguiTarget.GetRTVCPUHandle(), false, nullptr);
	cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());

	ImGui::Render();
	ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cl);

	return imguiTarget;
}

void ImGuiManager::Finalize()
{
	if (!isInitialized) return;

	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
}
