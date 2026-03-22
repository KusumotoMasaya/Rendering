#pragma once
#include "core/Camera.h"
#include "core/Light.h"
#include "core/directx/DX12Object.h"
#include "core/Interior.h"
#include <DirectXMath.h>
#include <vector>

using namespace DirectX;

class Scene
{
private:
    inline static Camera camera;

    inline static constexpr float RenderScale = 0.5f;
    inline static UINT renderWidth;
	inline static UINT renderHeight;
	inline static UINT outputWidth;
	inline static UINT outputHeight;
    inline static UINT frameIndex;
    inline static float elapsedTime;

    struct CBData
    {
        UINT renderWidth;
        UINT renderHeight;
        UINT outputWidth;
        UINT outputHeight;
        UINT frameIndex;
        float deltaTime;
        float elapsedTime;
        float padding = 0.0f;
    };

    inline static DX12::ConstantBuffer<CBData> cbData;

    inline static UINT MaxPointLightCount = 128;
    inline static UINT MaxSpotLightCount = 128;
    inline static std::vector<PointLight> pointLights{ MaxPointLightCount };
    inline static std::vector<SpotLight> spotLights{ MaxSpotLightCount };
    inline static DirectionalLight directionalLight;
    inline static AmbientLight ambientLight;
    inline static DX12::DynamicShaderResource<PointLight> pointLightBuffer;
    inline static DX12::DynamicShaderResource<SpotLight> spotLightBuffer;
    inline static DX12::ConstantBuffer<DirectionalLight::SRData> directionalLightBuffer;
    inline static DX12::ConstantBuffer<AmbientLight> ambientLightBuffer;
    inline static DX12::RenderTarget hiZTexture;
    inline static DX12::StaticShaderResource<Interior> interiorBuffer;

    inline static DX12::CommandAllocator commandAllocators[BackBufferCount];
    inline static DX12::CommandList commandLists[BackBufferCount];

    inline static DX12::RenderTarget albedoTarget;
    inline static DX12::RenderTarget normalTarget;
    inline static DX12::RenderTarget emissiveTarget;
    inline static DX12::RenderTarget motionVectorTarget;
    inline static DX12::RenderTarget depthTarget;

    inline static DX12::DepthStencil depthStencil;

public:
    static bool Initialize();
    static void Update(UINT backBufferIndex);
    static void SetupDirectionalLightResources(DirectionalLight& light);

	static UINT GetRenderWidth() { return renderWidth; }
	static UINT GetRenderHeight() { return renderHeight; }
	static UINT GetOutputWidth() { return outputWidth; }
	static UINT GetOutputHeight() { return outputHeight; }
    static UINT GetFrameIndex() { return frameIndex; }

    static const DX12::ConstantBuffer<CBData>& GetCBData() { return cbData; }

    static DX12::StaticShaderResource<Interior>& GetInteriorBuffer() { return interiorBuffer; }
    static DX12::RenderTarget& GetHiZTexture() { return hiZTexture; }

    static DX12::RenderTarget& GetAlbedoTarget() { return albedoTarget; }
    static DX12::RenderTarget& GetNormalTarget() { return normalTarget; }
    static DX12::RenderTarget& GetEmissiveTarget() { return emissiveTarget; }
    static DX12::RenderTarget& GetMotionVectorTarget() { return motionVectorTarget; }
    static DX12::RenderTarget& GetDepthTarget() { return depthTarget; }

	static DX12::DepthStencil& GetDepthStencil() { return depthStencil; }

    static const Camera& GetCamera() { return camera; };
    static Camera& GetCameraMutable() { return camera; }
    static const std::vector<PointLight>& GetPointLights() { return pointLights; }
    static const std::vector<SpotLight>& GetSpotLights() { return spotLights; }
    static DirectionalLight& GetDirectionalLight() { return directionalLight; }
    static AmbientLight& GetAmbientLight() { return ambientLight; }
    static const DX12::DynamicShaderResource<PointLight>& GetPointLightBuffer() { return pointLightBuffer; }
    static const DX12::DynamicShaderResource<SpotLight>& GetSpotLightBuffer() { return spotLightBuffer; }
    static const DX12::ConstantBuffer<DirectionalLight::SRData>& GetDirectionalLightBuffer() { return directionalLightBuffer; }
    static const DX12::ConstantBuffer<AmbientLight>& GetAmbientLightBuffer() { return ambientLightBuffer; }
};
