#pragma once

#include <string>

namespace Serialization
{
    bool SaveSettings(const std::string& path, std::string& errorMessage);
    bool SaveCameraSettings(const std::string& path, std::string& errorMessage);
    bool LoadSettings(const std::string& path, std::string& errorMessage);
}
