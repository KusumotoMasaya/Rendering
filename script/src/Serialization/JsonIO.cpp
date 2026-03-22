#include "Serialization/JsonIO.h"

#include "core/utility/Debug.hpp"

#include <filesystem>

namespace Serialization
{
    bool EnsureParentDirectory(const std::filesystem::path& path, std::string& errorMessage)
    {
        try
        {
            auto parent = path.parent_path();
            if (!parent.empty() && !std::filesystem::exists(parent))
            {
                std::filesystem::create_directories(parent);
            }
            return true;
        }
        catch (const std::exception& e)
        {
            errorMessage = e.what();
            Debug::Error("Failed to create directory: " + errorMessage);
        }
        return false;
    }
}
