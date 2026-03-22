#pragma once

#include <string>
#include <filesystem>

namespace Serialization
{
    // 共通のJSON入出力。例外は内部で捕捉する。
    bool EnsureParentDirectory(const std::filesystem::path& path, std::string& errorMessage);

    template <class T>
    bool SaveJson(const std::string& path, const char* rootName, const T& data, std::string& errorMessage);

    template <class T>
    bool LoadJson(const std::string& path, const char* rootName, T& data, std::string& errorMessage);
}

#include "Serialization/JsonIO.inl"
