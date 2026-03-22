#pragma once
#include <fmt/format.h>
#include <fmt/xchar.h>
#include <iostream>
#include <vector>
#include <source_location>
#include <filesystem>
#include <mutex>
#include <cassert>

namespace Debug
{
    namespace
    {
        enum class COLOR_CODE : int
        {
            RESET = 0,
            BLACK = 30,
            RED = 31,
            GREEN = 32,
            YELLOW = 33,
            BLUE = 34,
            MAGENTA = 35,
            CYAN = 36,
            WHITE = 37
        };

        constexpr std::string_view to_seq(COLOR_CODE code)
        {
            switch (code)
            {
            case COLOR_CODE::RESET:   return "\x1b[0m";
            case COLOR_CODE::BLACK:   return "\x1b[30m";
            case COLOR_CODE::RED:     return "\x1b[31m";
            case COLOR_CODE::GREEN:   return "\x1b[32m";
            case COLOR_CODE::YELLOW:  return "\x1b[33m";
            case COLOR_CODE::BLUE:    return "\x1b[34m";
            case COLOR_CODE::MAGENTA: return "\x1b[35m";
            case COLOR_CODE::CYAN:    return "\x1b[36m";
            case COLOR_CODE::WHITE:   return "\x1b[37m";
            default:
                assert(false && "Unsupported ColorCode");
                return "";
            }
        }

        constexpr std::wstring_view to_wseq(COLOR_CODE code)
        {
            switch (code)
            {
            case COLOR_CODE::RESET:   return L"\x1b[0m";
            case COLOR_CODE::BLACK:   return L"\x1b[30m";
            case COLOR_CODE::RED:     return L"\x1b[31m";
            case COLOR_CODE::GREEN:   return L"\x1b[32m";
            case COLOR_CODE::YELLOW:  return L"\x1b[33m";
            case COLOR_CODE::BLUE:    return L"\x1b[34m";
            case COLOR_CODE::MAGENTA: return L"\x1b[35m";
            case COLOR_CODE::CYAN:    return L"\x1b[36m";
            case COLOR_CODE::WHITE:   return L"\x1b[37m";
            default:
                assert(false && "Unsupported ColorCode");
                return L"";
            }
        }
    }

#ifdef DEVELOPMENT
    inline std::vector<std::string> logs;
#endif

    inline void Log(const std::string& message, COLOR_CODE code = COLOR_CODE::WHITE)
    {
        static std::mutex mtx; // ログのスレッドセーフなアクセス用

        {
            std::lock_guard lock(mtx);

            std::cout
                << to_seq(code)
                << message
                << to_seq(COLOR_CODE::RESET)
                << std::endl;
#ifdef DEVELOPMENT
            logs.emplace_back(message);
#endif
        }
    }

    inline void Warning(
        const std::string& message,
        const std::source_location& loc = std::source_location::current())
    {
        std::filesystem::path fullPath = loc.file_name();
        std::filesystem::path cwd = std::filesystem::current_path();
        std::filesystem::path rel = fullPath.lexically_relative(cwd);
        std::string pathStr = rel.empty() ? fullPath.string() : rel.string();

        Log("File     : " + pathStr);
        Log("Function : " + std::string(loc.function_name()));
        Log("Line     : " + std::to_string(loc.line()));
        Log("Message  : " + message, COLOR_CODE::YELLOW);
    }

    inline void Error(
        const std::string& message,
        const std::source_location& loc = std::source_location::current())
    {
        std::filesystem::path fullPath = loc.file_name();
        std::filesystem::path cwd = std::filesystem::current_path();
        std::filesystem::path rel = fullPath.lexically_relative(cwd);
        std::string pathStr = rel.empty() ? fullPath.string() : rel.string();

        Log("File     : " + pathStr);
        Log("Function : " + std::string(loc.function_name()));
        Log("Line     : " + std::to_string(loc.line()));
        Log("Message  : " + message, COLOR_CODE::RED);
    }

    inline void Assert(
        bool expression,
        const std::string& message,
        const std::source_location& loc = std::source_location::current())
    {
        if (!expression) 
        {
            std::filesystem::path fullPath = loc.file_name();
            std::filesystem::path cwd = std::filesystem::current_path();
            std::filesystem::path rel = fullPath.lexically_relative(cwd);

            // std::string に保持
			std::string pathStr = rel.empty() ? fullPath.string() : rel.string();

            Log("File     : " + pathStr);
            Log("Function : " + std::string(loc.function_name()));
            Log("Line     : " + std::to_string(loc.line()));
            Log("Message  : " + message, COLOR_CODE::RED);

            std::terminate();
        }
    }
};