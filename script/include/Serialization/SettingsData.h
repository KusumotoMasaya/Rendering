#pragma once

#include <array>
#include <cstdint>

#include <nlohmann/json.hpp>

namespace Serialization
{
    struct BloomerParamsData
    {
        float intensity = 0.8f;
        float threshold = 1.0f;
		float softThreshold = 0.5f;
    };

    struct ToneMapperParamsData
    {
        float exposureEV = -1.0f;
    };

    struct VolumetricFoggerParamsData
    {
        float density = 0.025f;
        float anisoG = 0.75f;
        float maxDistance = 400.0f;
        float scatteringScale = 1.0f;
        uint32_t steps = 64u;
        float densityScatter = 0.05f;
        float densityAbsorb = 0.01f;
        float noiseWorldScale = 0.03f;
        float noiseStrength = 0.60f;
        float noiseTimeScale = 1.00f;
        std::array<float, 3> windDirection = { 1.0f, 0.0f, 0.0f };
        float windStrength = 1.0f;

    };

    struct RainParamsData
    {
        float amount = 1.0f;
        float spawnWidth = 40.0f;
        float spawnDepth = 40.0f;
        float spawnHeight = 25.0f;
        float fallSpeed = 18.0f;
        std::array<float, 3> gravity = { 0.0f, -9.8f, 0.0f };
        float collisionBias = 0.05f;
        float streakWidth = 0.06f;
        float streakLengthBase = 0.3f;
        float streakLengthScale = 0.015f;
        float alphaScale = 1.5f;
        float colorScale = 1.0f;
        float envAlphaScale = 0.2f;
        float envColorScale = 0.2f;
        float envTintR = 0.6f;
        float envTintG = 0.7f;
        float envTintB = 0.85f;
        std::array<float, 3> windDirection = { 1.0f, 0.0f, 0.0f };
        float windStrength = 1.0f;
    };

    struct LightCompositorParamsData
    {
        float thickness = 0.05f;
        float stride = 0.15f;
        float traceMaxDist = 250.0f;
        float strideGrowth = 0.02f;
        float strideMax = 1.25f;
        float edgeFadePixels = 64.0f;
        float distFadeStartNorm = 0.70f;
        float distFadeEndNorm = 1.00f;
        uint32_t maxSteps = 384u;
        uint32_t binarySearchSteps = 5u;

    };

    struct GlobalIlluminatorParamsData
    {
        float stepSize = 0.2f;
        float maxDistance = 20.0f;
        float thickness = 0.1f;
        float tMin = 0.05f;
        uint32_t maxSteps = 64u;
        float normalOffset = 0.02f;
        float giIntensity = 1.0f;
        float rayMissFallback = 0.0f;
        float temporalAlpha = 0.1f;
        float temporalDepthThreshold = 0.1f;
    };

    struct CameraPositionsData
    {
        std::array<float, 3> eye = { 0.0f, 1.0f, 1.0f };
        std::array<float, 3> focus = { 0.0f, 0.0f, 0.0f };
    };

    struct SettingsFileData
    {
        BloomerParamsData bloomer;
        ToneMapperParamsData toneMapper;
        VolumetricFoggerParamsData volumetricFogger;
        RainParamsData rain;
        LightCompositorParamsData lightCompositor;
        GlobalIlluminatorParamsData globalIlluminator;
        CameraPositionsData camera;
        bool hasCamera = false;

    };

    inline void to_json(nlohmann::json& j, const BloomerParamsData& d)
    {
        j = nlohmann::json
        {
            {"intensity", d.intensity},
            {"threshold", d.threshold},
            {"softThreshold", d.softThreshold},
        };
    }

    inline void from_json(const nlohmann::json& j, BloomerParamsData& d)
    {
        j.at("intensity").get_to(d.intensity);
        j.at("threshold").get_to(d.threshold);
        j.at("softThreshold").get_to(d.softThreshold);
    }

    inline void to_json(nlohmann::json& j, const ToneMapperParamsData& d)
    {
        j = nlohmann::json
        {
            {"exposureEV", d.exposureEV}
        };
    }

    inline void from_json(const nlohmann::json& j, ToneMapperParamsData& d)
    {
        d.exposureEV = j.value("exposureEV", d.exposureEV);
    }

    inline void to_json(nlohmann::json& j, const VolumetricFoggerParamsData& d)
    {
        j = nlohmann::json
        {
            {"density", d.density},
            {"anisoG", d.anisoG},
            {"maxDistance", d.maxDistance},
            {"scatteringScale", d.scatteringScale},
            {"steps", d.steps},
            {"densityScatter", d.densityScatter},
            {"densityAbsorb", d.densityAbsorb},
            {"noiseWorldScale", d.noiseWorldScale},
            {"noiseStrength", d.noiseStrength},
            {"noiseTimeScale", d.noiseTimeScale},
            {"windDirection", d.windDirection},
            {"windStrength", d.windStrength}
        };
    }

    inline void from_json(const nlohmann::json& j, VolumetricFoggerParamsData& d)
    {
        j.at("density").get_to(d.density);
        j.at("anisoG").get_to(d.anisoG);
        j.at("maxDistance").get_to(d.maxDistance);
        j.at("scatteringScale").get_to(d.scatteringScale);
        j.at("steps").get_to(d.steps);
        d.densityScatter = j.value("densityScatter", d.densityScatter);
        d.densityAbsorb = j.value("densityAbsorb", d.densityAbsorb);
        d.noiseWorldScale = j.value("noiseWorldScale", d.noiseWorldScale);
        d.noiseStrength = j.value("noiseStrength", d.noiseStrength);
        d.noiseTimeScale = j.value("noiseTimeScale", d.noiseTimeScale);
        d.windDirection = j.value("windDirection", d.windDirection);
        d.windStrength = j.value("windStrength", d.windStrength);
    }

    inline void to_json(nlohmann::json& j, const RainParamsData& d)
    {
        j = nlohmann::json
        {
            {"amount", d.amount},
            {"spawnWidth", d.spawnWidth},
            {"spawnDepth", d.spawnDepth},
            {"spawnHeight", d.spawnHeight},
            {"fallSpeed", d.fallSpeed},
            {"gravity", d.gravity},
            {"collisionBias", d.collisionBias},
            {"streakWidth", d.streakWidth},
            {"streakLengthBase", d.streakLengthBase},
            {"streakLengthScale", d.streakLengthScale},
            {"alphaScale", d.alphaScale},
            {"colorScale", d.colorScale},
            {"envAlphaScale", d.envAlphaScale},
            {"envColorScale", d.envColorScale},
            {"envTintR", d.envTintR},
            {"envTintG", d.envTintG},
            {"envTintB", d.envTintB},
            {"windDirection", d.windDirection},
            {"windStrength", d.windStrength}
        };
    }

    inline void from_json(const nlohmann::json& j, RainParamsData& d)
    {
        d.amount = j.value("amount", d.amount);
        d.spawnWidth = j.value("spawnWidth", d.spawnWidth);
        d.spawnDepth = j.value("spawnDepth", d.spawnDepth);
        d.spawnHeight = j.value("spawnHeight", d.spawnHeight);
        d.fallSpeed = j.value("fallSpeed", d.fallSpeed);
        d.gravity = j.value("gravity", d.gravity);
        d.collisionBias = j.value("collisionBias", d.collisionBias);
        d.streakWidth = j.value("streakWidth", d.streakWidth);
        d.streakLengthBase = j.value("streakLengthBase", d.streakLengthBase);
        d.streakLengthScale = j.value("streakLengthScale", d.streakLengthScale);
        d.alphaScale = j.value("alphaScale", d.alphaScale);
        d.colorScale = j.value("colorScale", d.colorScale);
        d.envAlphaScale = j.value("envAlphaScale", d.envAlphaScale);
        d.envColorScale = j.value("envColorScale", d.envColorScale);
        d.envTintR = j.value("envTintR", d.envTintR);
        d.envTintG = j.value("envTintG", d.envTintG);
        d.envTintB = j.value("envTintB", d.envTintB);
        d.windDirection = j.value("windDirection", d.windDirection);
        d.windStrength = j.value("windStrength", d.windStrength);
    }

    inline void to_json(nlohmann::json& j, const LightCompositorParamsData& d)
    {
        j = nlohmann::json
        {
            {"thickness", d.thickness},
            {"stride", d.stride},
            {"traceMaxDist", d.traceMaxDist},
            {"strideGrowth", d.strideGrowth},
            {"strideMax", d.strideMax},
            {"edgeFadePixels", d.edgeFadePixels},
            {"distFadeStartNorm", d.distFadeStartNorm},
            {"distFadeEndNorm", d.distFadeEndNorm},
            {"maxSteps", d.maxSteps},
            {"binarySearchSteps", d.binarySearchSteps}
        };
    }

    inline void from_json(const nlohmann::json& j, LightCompositorParamsData& d)
    {
        j.at("thickness").get_to(d.thickness);
        j.at("stride").get_to(d.stride);
        j.at("traceMaxDist").get_to(d.traceMaxDist);
        j.at("strideGrowth").get_to(d.strideGrowth);
        j.at("strideMax").get_to(d.strideMax);
        j.at("edgeFadePixels").get_to(d.edgeFadePixels);
        j.at("distFadeStartNorm").get_to(d.distFadeStartNorm);
        j.at("distFadeEndNorm").get_to(d.distFadeEndNorm);
        j.at("maxSteps").get_to(d.maxSteps);
        j.at("binarySearchSteps").get_to(d.binarySearchSteps);
    }

    inline void to_json(nlohmann::json& j, const GlobalIlluminatorParamsData& d)
    {
        j = nlohmann::json
        {
            {"stepSize", d.stepSize},
            {"maxDistance", d.maxDistance},
            {"thickness", d.thickness},
            {"tMin", d.tMin},
            {"maxSteps", d.maxSteps},
            {"normalOffset", d.normalOffset},
            {"giIntensity", d.giIntensity},
            {"rayMissFallback", d.rayMissFallback},
            {"temporalAlpha", d.temporalAlpha},
            {"temporalDepthThreshold", d.temporalDepthThreshold}
        };
    }

    inline void from_json(const nlohmann::json& j, GlobalIlluminatorParamsData& d)
    {
        d.stepSize = j.value("stepSize", d.stepSize);
        d.maxDistance = j.value("maxDistance", d.maxDistance);
        d.thickness = j.value("thickness", d.thickness);
        d.tMin = j.value("tMin", d.tMin);
        d.maxSteps = j.value("maxSteps", d.maxSteps);
        d.normalOffset = j.value("normalOffset", d.normalOffset);
        d.giIntensity = j.value("giIntensity", d.giIntensity);
        d.rayMissFallback = j.value("rayMissFallback", d.rayMissFallback);
        d.temporalAlpha = j.value("temporalAlpha", d.temporalAlpha);
        d.temporalDepthThreshold = j.value("temporalDepthThreshold", d.temporalDepthThreshold);
    }

    inline void to_json(nlohmann::json& j, const CameraPositionsData& d)
    {
        j = nlohmann::json
        {
            {"eye", d.eye},
            {"focus", d.focus}
        };
    }

    inline void from_json(const nlohmann::json& j, CameraPositionsData& d)
    {
        d.eye = j.value("eye", d.eye);
        d.focus = j.value("focus", d.focus);
    }

    inline void to_json(nlohmann::json& j, const SettingsFileData& d)
    {
        j = nlohmann::json
        {
            {"bloomer", d.bloomer},
            {"toneMapper", d.toneMapper},
            {"volumetricFogger", d.volumetricFogger},
            {"rain", d.rain},
            {"lightCompositor", d.lightCompositor},
            {"globalIlluminator", d.globalIlluminator},
            {"camera", d.camera}
        };
    }

    inline void from_json(const nlohmann::json& j, SettingsFileData& d)
    {
        d.bloomer = j.value("bloomer", d.bloomer);
        d.toneMapper = j.value("toneMapper", d.toneMapper);
        d.volumetricFogger = j.value("volumetricFogger", d.volumetricFogger);
        d.lightCompositor = j.value("lightCompositor", d.lightCompositor);
        d.globalIlluminator = j.value("globalIlluminator", d.globalIlluminator);
        d.hasCamera = j.contains("camera");
        if (d.hasCamera)
        {
            d.camera = j.at("camera").get<CameraPositionsData>();
        }

        if (j.contains("rain"))
        {
            d.rain = j.at("rain").get<RainParamsData>();
        }
        else if (j.contains("scene"))
        {
            d.rain = j.at("scene").get<RainParamsData>();
        }
    }
}
