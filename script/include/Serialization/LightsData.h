#pragma once

#include <array>
#include <cmath>
#include <vector>

#include <nlohmann/json.hpp>

namespace Serialization
{
    struct AmbientLightData
    {
        bool enabled = true;
        std::array<float, 3> color{ 0.1f, 0.1f, 0.1f };
        float intensity = 1.0f;

    };

    struct DirectionalLightData
    {
        bool enabled = true;
        std::array<float, 3> direction{ 0.0f, -1.0f, 0.0f };
        std::array<float, 3> color{ 1.0f, 1.0f, 1.0f };
        float intensity = 1.0f;

    };

    struct PointLightData
    {
        bool enabled = true;
        std::array<float, 3> position{ 0.0f, 0.0f, 0.0f };
        float radius = 1.0f;
        std::array<float, 3> color{ 1.0f, 1.0f, 1.0f };
        float intensity = 1.0f;

    };

    struct SpotLightData
    {
        bool enabled = true;
        std::array<float, 3> position{ 0.0f, 0.0f, 0.0f };
        std::array<float, 3> direction{ 0.0f, -1.0f, 0.0f };
        float radius = 1.0f;
        float cosOuterAngle = 0.87758255f;
        std::array<float, 3> color{ 1.0f, 1.0f, 1.0f };
        float intensity = 1.0f;

    };

    struct LightsFileData
    {
        AmbientLightData ambientLight;
        DirectionalLightData directionalLight;
        std::vector<PointLightData> pointLights;
        std::vector<SpotLightData> spotLights;

    };

    inline void to_json(nlohmann::json& j, const AmbientLightData& d)
    {
        j = nlohmann::json
        {
            {"enabled", d.enabled},
            {"color", d.color},
            {"intensity", d.intensity}
        };
    }

    inline void from_json(const nlohmann::json& j, AmbientLightData& d)
    {
        j.at("enabled").get_to(d.enabled);
        j.at("color").get_to(d.color);
        j.at("intensity").get_to(d.intensity);
    }

    inline void to_json(nlohmann::json& j, const DirectionalLightData& d)
    {
        j = nlohmann::json
        {
            {"enabled", d.enabled},
            {"direction", d.direction},
            {"color", d.color},
            {"intensity", d.intensity}
        };
    }

    inline void from_json(const nlohmann::json& j, DirectionalLightData& d)
    {
        j.at("enabled").get_to(d.enabled);
        j.at("direction").get_to(d.direction);
        j.at("color").get_to(d.color);
        j.at("intensity").get_to(d.intensity);
    }

    inline void to_json(nlohmann::json& j, const PointLightData& d)
    {
        j = nlohmann::json
        {
            {"enabled", d.enabled},
            {"position", d.position},
            {"radius", d.radius},
            {"color", d.color},
            {"intensity", d.intensity}
        };
    }

    inline void from_json(const nlohmann::json& j, PointLightData& d)
    {
        j.at("enabled").get_to(d.enabled);
        j.at("position").get_to(d.position);
        j.at("radius").get_to(d.radius);
        j.at("color").get_to(d.color);
        j.at("intensity").get_to(d.intensity);
    }

    inline void to_json(nlohmann::json& j, const SpotLightData& d)
    {
        j = nlohmann::json
        {
            {"enabled", d.enabled},
            {"position", d.position},
            {"direction", d.direction},
            {"radius", d.radius},
            {"cosOuterAngle", d.cosOuterAngle},
            {"color", d.color},
            {"intensity", d.intensity}
        };
    }

    inline void from_json(const nlohmann::json& j, SpotLightData& d)
    {
        j.at("enabled").get_to(d.enabled);
        j.at("position").get_to(d.position);
        j.at("direction").get_to(d.direction);
        j.at("radius").get_to(d.radius);
        if (j.contains("cosOuterAngle"))
        {
            j.at("cosOuterAngle").get_to(d.cosOuterAngle);
        }
        else if (j.contains("outerAngleRadians"))
        {
            float radians = 0.0f;
            j.at("outerAngleRadians").get_to(radians);
            d.cosOuterAngle = std::cos(radians);
        }
        j.at("color").get_to(d.color);
        j.at("intensity").get_to(d.intensity);
    }

    inline void to_json(nlohmann::json& j, const LightsFileData& d)
    {
        j = nlohmann::json
        {
            {"ambient", d.ambientLight},
            {"directional", d.directionalLight},
            {"point", d.pointLights},
            {"spot", d.spotLights}
        };
    }

    inline void from_json(const nlohmann::json& j, LightsFileData& d)
    {
        if (j.contains("ambient"))
        {
            if (j.at("ambient").is_array())
            {
                std::vector<AmbientLightData> legacy;
                j.at("ambient").get_to(legacy);
                if (!legacy.empty()) d.ambientLight = legacy.front();
            }
            else
            {
                j.at("ambient").get_to(d.ambientLight);
            }
        }

        if (j.contains("directional"))
        {
            if (j.at("directional").is_array())
            {
                std::vector<DirectionalLightData> legacy;
                j.at("directional").get_to(legacy);
                if (!legacy.empty()) d.directionalLight = legacy.front();
            }
            else
            {
                j.at("directional").get_to(d.directionalLight);
            }
        }

        d.pointLights.clear();
        if (j.contains("point"))
        {
            j.at("point").get_to(d.pointLights);
        }

        d.spotLights.clear();
        if (j.contains("spot"))
        {
            j.at("spot").get_to(d.spotLights);
        }
    }
}
