#include "Serialization/LightsSerializer.h"

#include "Serialization/JsonIO.h"
#include "Serialization/LightsData.h"

#include "core/Light.h"
#include "core/Scene.h"

#include <algorithm>
#include <DirectXMath.h>

namespace
{
    using namespace DirectX;

    std::array<float, 3> ToArray(const XMFLOAT3& v)
    {
        return { v.x, v.y, v.z };
    }

    XMFLOAT3 ToFloat3(const std::array<float, 3>& v)
    {
        return XMFLOAT3{ v[0], v[1], v[2] };
    }

    Serialization::PointLightData ToData(const PointLight& light)
    {
        Serialization::PointLightData data;
        data.position = ToArray(light.position);
        data.radius = light.radius;
        data.color = ToArray(light.color);
        data.intensity = light.intensity;
        return data;
    }

    Serialization::SpotLightData ToData(const SpotLight& light)
    {
        Serialization::SpotLightData data;
        data.position = ToArray(light.position);
        data.direction = ToArray(light.direction);
        data.radius = light.radius;
        data.cosOuterAngle = light.cosOuterAngle;
        data.color = ToArray(light.color);
        data.intensity = light.intensity;
        return data;
    }

    Serialization::DirectionalLightData ToData(const DirectionalLight& light)
    {
        Serialization::DirectionalLightData data;
        data.direction = ToArray(light.srData.direction);
        data.color = ToArray(light.srData.color);
        data.intensity = light.srData.intensity;
        data.enabled = light.srData.intensity > 0.0f;
        return data;
    }

    Serialization::AmbientLightData ToData(const AmbientLight& light)
    {
        Serialization::AmbientLightData data;
        data.color = ToArray(light.color);
        data.intensity = light.intensity;
        data.enabled = light.intensity > 0.0f;
        return data;
    }

    PointLight FromData(const Serialization::PointLightData& data)
    {
        PointLight light(ToFloat3(data.position), data.radius, ToFloat3(data.color), data.intensity);
        return light;
    }

    SpotLight FromData(const Serialization::SpotLightData& data)
    {
        SpotLight light(
            ToFloat3(data.position),
            data.radius,
            ToFloat3(data.direction),
            data.cosOuterAngle,
            ToFloat3(data.color),
            data.intensity);
        return light;
    }

    void FromData(const Serialization::DirectionalLightData& data, DirectionalLight& light)
    {
        light.srData.direction = ToFloat3(data.direction);
        light.srData.color = ToFloat3(data.color);
        light.srData.intensity = data.enabled ? data.intensity : 0.0f;
    }

    AmbientLight FromData(const Serialization::AmbientLightData& data)
    {
        AmbientLight light(ToFloat3(data.color), data.enabled ? data.intensity : 0.0f);
        return light;
    }
}

namespace Serialization
{
    bool SaveLights(
        const std::string& path,
        const std::vector<PointLight>& pointLights,
        const std::vector<SpotLight>& spotLights,
        const DirectionalLight& directionalLight,
        const AmbientLight& ambientLight,
        std::string& errorMessage)
    {
        LightsFileData data;
        data.pointLights.reserve(pointLights.size());
        data.spotLights.reserve(spotLights.size());

        for (const auto& l : pointLights) data.pointLights.push_back(ToData(l));
        for (const auto& l : spotLights) data.spotLights.push_back(ToData(l));
        data.directionalLight = ToData(directionalLight);
        data.ambientLight = ToData(ambientLight);

        return SaveJson(path, "lights", data, errorMessage);
    }

    bool LoadLights(
        const std::string& path,
        std::vector<PointLight>& pointLights,
        std::vector<SpotLight>& spotLights,
        DirectionalLight& directionalLight,
        AmbientLight& ambientLight,
        std::string& errorMessage)
    {
        LightsFileData data;
        if (!LoadJson(path, "lights", data, errorMessage))
        {
            return false;
        }

        pointLights.clear();
        spotLights.clear();

        pointLights.reserve(data.pointLights.size());
        for (const auto& d : data.pointLights)
        {
            if (!d.enabled) continue;
            pointLights.push_back(FromData(d));
        }

        spotLights.reserve(data.spotLights.size());
        for (const auto& d : data.spotLights)
        {
            if (!d.enabled) continue;
            spotLights.push_back(FromData(d));
        }
        FromData(data.directionalLight, directionalLight);
        ambientLight = FromData(data.ambientLight);

        return true;
    }
}
