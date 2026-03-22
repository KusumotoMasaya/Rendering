#pragma once
#include "core/directx/DX12Object.h"
#include "core/Light.h"

class ImGuiManager
{
private:
	inline static bool isInitialized = false;
    inline static DX12::RenderTarget imguiTarget;

public:
	static bool Initialize();
	static void NewFrame();
        static void SceneWindow();
        static void LightsWindow(
                std::vector<PointLight>& pl,
                std::vector<SpotLight>& sl,
                DirectionalLight& dl,
                AmbientLight& al,
                CXMMATRIX cameraView,
                CXMMATRIX cameraProj
        );
	static void BeginSettingsWindow();
	static void EndSettingsWindow();
	static void CaptureSceneIfRequested(const DX12::RenderTarget& renderTarget);
	static DX12::RenderTarget& Render(UINT backBufferIndex, DX12::CommandList& commandList);
	static void Finalize();
};
