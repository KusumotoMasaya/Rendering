#pragma once

#include <string>
#include <vector>

struct PointLight;
struct SpotLight;
struct DirectionalLight;
struct AmbientLight;

namespace Serialization
{
    bool SaveLights(
        const std::string& path,
        const std::vector<PointLight>& pointLights,
        const std::vector<SpotLight>& spotLights,
        const DirectionalLight& directionalLight,
        const AmbientLight& ambientLight,
        std::string& errorMessage);

    bool LoadLights(
        const std::string& path,
        std::vector<PointLight>& pointLights,
        std::vector<SpotLight>& spotLights,
        DirectionalLight& directionalLight,
        AmbientLight& ambientLight,
        std::string& errorMessage);
}
