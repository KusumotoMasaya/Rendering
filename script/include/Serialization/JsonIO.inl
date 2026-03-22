#pragma once

#include <fstream>
#include <nlohmann/json.hpp>

#include "core/utility/Debug.hpp"

namespace Serialization
{
    template <class T>
    bool SaveJson(const std::string& path, const char* rootName, const T& data, std::string& errorMessage)
    {
        std::filesystem::path filePath(path);
        if (!EnsureParentDirectory(filePath, errorMessage))
        {
            return false;
        }

        try
        {
            std::ofstream os(path, std::ios::trunc);
            if (!os)
            {
                errorMessage = "Failed to open file for writing.";
                Debug::Error(errorMessage);
                return false;
            }

            nlohmann::json j;
            j[rootName] = data;

            os << j.dump(4);
            if (!os)
            {
                errorMessage = "Failed to write JSON data.";
                Debug::Error(errorMessage);
                return false;
            }
            return true;
        }
        catch (const std::exception& e)
        {
            errorMessage = e.what();
            Debug::Error("Failed to save json: " + errorMessage);
            return false;
        }
    }

    template <class T>
    bool LoadJson(const std::string& path, const char* rootName, T& data, std::string& errorMessage)
    {
        try
        {
            std::ifstream is(path);
            if (!is)
            {
                errorMessage = "File not found: " + path;
                Debug::Warning(errorMessage);
                return false;
            }

            nlohmann::json j;
            try
            {
                is >> j;
            }
            catch (const nlohmann::json::parse_error& e)
            {
                errorMessage = e.what();
                Debug::Error("Failed to parse json: " + errorMessage);
                return false;
            }

            if (!j.contains(rootName))
            {
                errorMessage = std::string("Key not found: ") + rootName;
                Debug::Error(errorMessage);
                return false;
            }

            try
            {
                data = j.at(rootName).get<T>();
            }
            catch (const nlohmann::json::type_error& e)
            {
                errorMessage = e.what();
                Debug::Error("JSON type error: " + errorMessage);
                return false;
            }
            catch (const nlohmann::json::out_of_range& e)
            {
                errorMessage = e.what();
                Debug::Error("JSON key error: " + errorMessage);
                return false;
            }
            return true;
        }
        catch (const std::exception& e)
        {
            errorMessage = e.what();
            Debug::Error("Failed to load json: " + errorMessage);
            return false;
        }
    }
}
