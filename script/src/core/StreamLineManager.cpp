#include "core/StreamLineManager.h"
#include <sl.h>
#include "core/directx/DX12Renderer.h"

#pragma comment(lib, "sl.interposer.lib")

bool StreamLineManager::Initialize()
{
	auto& device = DX12::Renderer::GetDevice();
	auto& swapChain = DX12::Renderer::GetSwapChain();

    sl::Preferences pref{};
    sl::Feature features[] = { sl::kFeatureDLSS };
    pref.showConsole = false;
    pref.logLevel = sl::LogLevel::eVerbose;
    pref.featuresToLoad    = features;
    pref.numFeaturesToLoad = _countof(features);

    pref.projectId = "rendering";
    pref.applicationId = 0;
    pref.flags |=
        sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseFrameBasedResourceTagging;
    pref.renderAPI = sl::RenderAPI::eD3D12;

    if (SL_FAILED(res, slInit(pref))) return false;
    
    return true;
}