#include "Serialization/SettingsSerializer.h"

#include "Serialization/JsonIO.h"
#include "Serialization/SettingsData.h"

#include "core/Bloomer.h"
#include "core/GlobalIlluminator.h"
#include "core/Reflector.h"
#include "core/Rain.h"
#include "core/Scene.h"
#include "core/ToneMapper.h"
#include "core/VolumetricFogger.h"

#include <array>
#include <DirectXMath.h>

namespace
{
    using namespace DirectX;

    std::array<float, 4> ToArray(const XMFLOAT4& v)
    {
        return { v.x, v.y, v.z, v.w };
    }

    std::array<float, 3> ToArray(const XMFLOAT3& v)
    {
        return { v.x, v.y, v.z };
    }

    XMFLOAT4 ToFloat4(const std::array<float, 4>& v)
    {
        return XMFLOAT4{ v[0], v[1], v[2], v[3] };
    }

    XMFLOAT3 ToFloat3(const std::array<float, 3>& v)
    {
        return XMFLOAT3{ v[0], v[1], v[2] };
    }

    Serialization::BloomerParamsData FromBloomer()
    {
        const auto p = Bloomer::GetParameterData();
        Serialization::BloomerParamsData data;
        data.intensity = p.intensity;
        data.threshold = p.threshold;
        data.softThreshold = p.softThreshold;
        return data;
    }

    void ApplyToBloomer(const Serialization::BloomerParamsData& data)
    {
        Bloomer::ParameterData p;
        p.intensity = data.intensity;
        p.threshold = data.threshold;
        p.softThreshold = data.softThreshold;
        Bloomer::ApplyParameterData(p);
    }

    Serialization::ToneMapperParamsData FromToneMapper()
    {
        const auto p = ToneMapper::GetParameterData();
        Serialization::ToneMapperParamsData data;
        data.exposureEV = p.exposureEV;
        return data;
    }

    void ApplyToToneMapper(const Serialization::ToneMapperParamsData& data)
    {
        ToneMapper::ParameterData p;
        p.exposureEV = data.exposureEV;
        ToneMapper::ApplyParameterData(p);
    }

    Serialization::GlobalIlluminatorParamsData FromGlobalIlluminator()
    {
        const auto p = GlobalIlluminator::GetParameterData();
        Serialization::GlobalIlluminatorParamsData data;
        data.stepSize = p.stepSize;
        data.maxDistance = p.maxDistance;
        data.thickness = p.thickness;
        data.tMin = p.tMin;
        data.maxSteps = p.maxSteps;
        data.normalOffset = p.normalOffset;
        data.giIntensity = p.giIntensity;
        data.rayMissFallback = p.rayMissFallback;
        data.temporalAlpha = p.temporalAlpha;
        data.temporalDepthThreshold = p.temporalDepthThreshold;
        return data;
    }

    void ApplyToGlobalIlluminator(const Serialization::GlobalIlluminatorParamsData& data)
    {
        GlobalIlluminator::ParameterData p;
        p.stepSize = data.stepSize;
        p.maxDistance = data.maxDistance;
        p.thickness = data.thickness;
        p.tMin = data.tMin;
        p.maxSteps = data.maxSteps;
        p.normalOffset = data.normalOffset;
        p.giIntensity = data.giIntensity;
        p.rayMissFallback = data.rayMissFallback;
        p.temporalAlpha = data.temporalAlpha;
        p.temporalDepthThreshold = data.temporalDepthThreshold;
        GlobalIlluminator::ApplyParameterData(p);
    }

    Serialization::VolumetricFoggerParamsData FromVolumetricFogger()
    {
        const auto p = VolumetricFogger::GetParameterData();
        Serialization::VolumetricFoggerParamsData data;
        data.density = p.density;
        data.anisoG = p.anisoG;
        data.maxDistance = p.maxDistance;
        data.scatteringScale = p.scatteringScale;
        data.steps = p.steps;
        data.densityScatter = p.densityScatter;
        data.densityAbsorb = p.densityAbsorb;
        data.noiseWorldScale = p.noiseWorldScale;
        data.noiseStrength = p.noiseStrength;
        data.noiseTimeScale = p.noiseTimeScale;
        data.windDirection = ToArray(p.windDirection);
        data.windStrength = p.windStrength;
        return data;
    }

    void ApplyToVolumetricFogger(const Serialization::VolumetricFoggerParamsData& data)
    {
        VolumetricFogger::ParameterData p;
        p.density = data.density;
        p.anisoG = data.anisoG;
        p.maxDistance = data.maxDistance;
        p.scatteringScale = data.scatteringScale;
        p.steps = data.steps;
        p.densityScatter = data.densityScatter;
        p.densityAbsorb = data.densityAbsorb;
        p.noiseWorldScale = data.noiseWorldScale;
        p.noiseStrength = data.noiseStrength;
        p.noiseTimeScale = data.noiseTimeScale;
        p.windDirection = ToFloat3(data.windDirection);
        p.windStrength = data.windStrength;
        VolumetricFogger::ApplyParameterData(p);
    }

    Serialization::RainParamsData FromRain()
    {
        const auto p = Rain::GetParameterData();
        Serialization::RainParamsData data;
        data.amount = p.amount;
        data.spawnWidth = p.spawnWidth;
        data.spawnDepth = p.spawnDepth;
        data.spawnHeight = p.spawnHeight;
        data.fallSpeed = p.fallSpeed;
        data.gravity = ToArray(p.gravity);
        data.collisionBias = p.collisionBias;
        data.streakWidth = p.streakWidth;
        data.streakLengthBase = p.streakLengthBase;
        data.streakLengthScale = p.streakLengthScale;
        data.alphaScale = p.alphaScale;
        data.colorScale = p.colorScale;
        data.envAlphaScale = p.envAlphaScale;
        data.envColorScale = p.envColorScale;
        data.envTintR = p.envTintR;
        data.envTintG = p.envTintG;
        data.envTintB = p.envTintB;
        data.windDirection = ToArray(p.windDirection);
        data.windStrength = p.windStrength;
        return data;
    }

    void ApplyToRain(const Serialization::RainParamsData& data)
    {
        Rain::ParameterData p;
        p.amount = data.amount;
        p.spawnWidth = data.spawnWidth;
        p.spawnDepth = data.spawnDepth;
        p.spawnHeight = data.spawnHeight;
        p.fallSpeed = data.fallSpeed;
        p.gravity = ToFloat3(data.gravity);
        p.collisionBias = data.collisionBias;
        p.streakWidth = data.streakWidth;
        p.streakLengthBase = data.streakLengthBase;
        p.streakLengthScale = data.streakLengthScale;
        p.alphaScale = data.alphaScale;
        p.colorScale = data.colorScale;
        p.envAlphaScale = data.envAlphaScale;
        p.envColorScale = data.envColorScale;
        p.envTintR = data.envTintR;
        p.envTintG = data.envTintG;
        p.envTintB = data.envTintB;
        p.windDirection = ToFloat3(data.windDirection);
        p.windStrength = data.windStrength;
        Rain::ApplyParameterData(p);
    }

    Serialization::LightCompositorParamsData FromLightingCompositor()
    {
        const auto p = Reflector::GetParameterData();
        Serialization::LightCompositorParamsData data;
        data.thickness = p.thickness;
        data.stride = p.stride;
        data.traceMaxDist = p.traceMaxDist;
        data.strideGrowth = p.strideGrowth;
        data.strideMax = p.strideMax;
        data.edgeFadePixels = p.edgeFadePixels;
        data.distFadeStartNorm = p.distFadeStartNorm;
        data.distFadeEndNorm = p.distFadeEndNorm;
        data.maxSteps = p.maxSteps;
        data.binarySearchSteps = p.binarySearchSteps;
        return data;
    }

    void ApplyToLightingCompositor(const Serialization::LightCompositorParamsData& data)
    {
        Reflector::ParameterData p;
        p.thickness = data.thickness;
        p.stride = data.stride;
        p.traceMaxDist = data.traceMaxDist;
        p.strideGrowth = data.strideGrowth;
        p.strideMax = data.strideMax;
        p.edgeFadePixels = data.edgeFadePixels;
        p.distFadeStartNorm = data.distFadeStartNorm;
        p.distFadeEndNorm = data.distFadeEndNorm;
        p.maxSteps = data.maxSteps;
        p.binarySearchSteps = data.binarySearchSteps;
        Reflector::ApplyParameterData(p);
    }

    Serialization::CameraPositionsData FromCamera()
    {
        const Camera& camera = Scene::GetCamera();
        const XMFLOAT3 eye = camera.GetEyePosition();
        const XMFLOAT3 focus = camera.GetFocusPosition();
        Serialization::CameraPositionsData data;
        data.eye = ToArray(eye);
        data.focus = ToArray(focus);
        return data;
    }

    void ApplyToCamera(const Serialization::CameraPositionsData& data)
    {
        XMFLOAT3 eye = ToFloat3(data.eye);
        XMFLOAT3 focus = ToFloat3(data.focus);
        Camera& camera = Scene::GetCameraMutable();
        camera.SetPositions(eye, focus);
        camera.SyncMatrices();
    }
}

namespace Serialization
{
    bool SaveSettings(const std::string& path, std::string& errorMessage)
    {
        SettingsFileData data;
        data.bloomer = FromBloomer();
        data.toneMapper = FromToneMapper();
        data.volumetricFogger = FromVolumetricFogger();
        data.rain = FromRain();
        data.lightCompositor = FromLightingCompositor();
        data.globalIlluminator = FromGlobalIlluminator();
        data.camera = FromCamera();
        data.hasCamera = true;

        return SaveJson(path, "settings", data, errorMessage);
    }

    bool SaveCameraSettings(const std::string& path, std::string& errorMessage)
    {
        SettingsFileData data;
        std::string loadError;
        LoadJson(path, "settings", data, loadError);

        data.camera = FromCamera();
        data.hasCamera = true;

        return SaveJson(path, "settings", data, errorMessage);
    }

    bool LoadSettings(const std::string& path, std::string& errorMessage)
    {
        SettingsFileData data;
        if (!LoadJson(path, "settings", data, errorMessage))
        {
            return false;
        }

        ApplyToBloomer(data.bloomer);
        ApplyToToneMapper(data.toneMapper);
        ApplyToVolumetricFogger(data.volumetricFogger);
        ApplyToRain(data.rain);
        ApplyToLightingCompositor(data.lightCompositor);
        ApplyToGlobalIlluminator(data.globalIlluminator);
        if (data.hasCamera)
        {
            ApplyToCamera(data.camera);
        }
        return true;
    }
}
