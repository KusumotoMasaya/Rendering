#pragma once
#include <fmt/format.h>
#include <fmt/xchar.h>
// libはプロジェクト（プロパティ→リンカ―→入力→追加の依存ファイル）に設定
// fmt.libは自作ライブラリなので直接libのパスを指定する必要がある

#include <variant>
#include <Windows.h>
#include <cassert>

template<typename... Ts>
struct overload : Ts...
{ using Ts::operator()...; };

template<typename... Ts>
overload(Ts...) -> overload<Ts...>;

namespace String
{
    inline std::wstring ConvertToWString(std::string_view string)
    {
        int size_needed = MultiByteToWideChar(CP_UTF8, 0, string.data(), -1, NULL, 0);
        std::wstring wstr(size_needed, 0);
        MultiByteToWideChar(CP_UTF8, 0, string.data(), -1, &wstr[0], size_needed);
        return wstr;
    }

    inline std::string ConvertToString(std::wstring_view wstring)
    {
        int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstring.data(), -1, NULL, 0, NULL, NULL);
        std::string str(size_needed, 0);
        WideCharToMultiByte(CP_UTF8, 0, wstring.data(), -1, &str[0], size_needed, NULL, NULL);
        return str;
    }

    template<std::size_t N>
    inline void Copy(char(&dst)[N], std::string_view src) noexcept
    {
        const auto toCopy = std::min<size_t>(src.size(), N - 1);
        strncpy_s(dst, N, src.data(), toCopy);
        dst[toCopy] = '\0';
    }

    template<std::size_t N>
    inline void Copy(wchar_t* dst, const std::wstring_view src) noexcept 
    { 
        const auto toCopy = std::min<size_t>(src.size(), N - 1);
        wcsncpy_s(dst, N, src.data(), toCopy);
		dst[toCopy] = L'\0';
    }

    class String
    {
    private:
        template <typename... Args>
        friend String Make(fmt::format_string<Args...> fmt, Args&&... args);
        template <typename... Args>
        friend String Make(fmt::wformat_string<Args...> fmt, Args&&... args);

        std::variant<std::string, std::wstring> data;

        String(std::string_view sv) : data(std::string(sv)) {}
        String(std::wstring_view wsv) : data(std::wstring(wsv)) {}

    public:

        operator const char* () const
        {
            assert(
                std::holds_alternative<std::string>(data) &&
				"std::wstring ベースの String から const char* への変換は禁止されています");
            return std::get<std::string>(data).c_str();
		}

        operator const wchar_t* () const
        {
            assert(
                std::holds_alternative<std::wstring>(data) &&
                "std::string ベースの String から const wchar_t* への変換は禁止されています");
            return std::get<std::wstring>(data).c_str();
        }

        std::string string() const
        {
            return std::visit(overload{
                [](const std::string& s) { return s; },
                [](const std::wstring& ws) { return ConvertToString(ws); }
                }, data);
		}

        std::wstring wstring() const
        {
            return std::visit(overload{
                [](const std::string& s) { return ConvertToWString(s); },
                [](const std::wstring& ws) { return ws; }
                }, data);
		}

        operator std::string() const
        {
            return std::visit(overload{
                [](const std::string& s) { return s; },
                [](const std::wstring& ws) { return ConvertToString(ws); }
                }, data);
        }

        operator std::wstring() const
        {
            return std::visit(overload{
                [](const std::string& s) { return ConvertToWString(s); },
                [](const std::wstring& ws) { return ws; }
                }, data);
        }

        String operator+(const char* rhs)
        {
            return std::visit(overload{
                [&](const std::string& s) { return String(s + rhs); },
                [&](const std::wstring& ws) { return String(ws + ConvertToWString(rhs)); }
                }, data);
        }

        String operator+(const wchar_t* rhs)
        {
            return std::visit(overload{
                [&](const std::string& s) { return String(s + ConvertToString(rhs)); },
                [&](const std::wstring& ws) { return String(ws + rhs); }
                }, data);
        }

        String operator+(const String& rhs) {
            return std::visit(overload{
                [](const std::string& a, const std::string& b) { return String(a + b); },
                [](const std::string& a, const std::wstring& wb) { return String(a + ConvertToString(wb)); },
                [](const std::wstring& wa,const std::string& b) { return String(wa + ConvertToWString(b)); },
                [](const std::wstring& wa,const std::wstring& wb) { return String(wa + wb); }
                }, data, rhs.data);
        }

        String& operator+=(std::string_view sv)
        {
            std::visit(overload{
                [&](std::string& s) { s += sv; },
                [&](std::wstring& ws) { ws += ConvertToWString(sv); }
                }, data);
            return *this;
        }

        String& operator+=(std::wstring_view wsv)
        {
            std::visit(overload{
                [&](std::string& s) { s += ConvertToString(wsv); },
                [&](std::wstring& ws) { ws += wsv; }
                }, data);
            return *this;
        }

        String& operator+=(const String& rhs)
        {
            std::visit(overload{
                [&](std::string& a, const std::string& b) { a += b; },
                [&](std::string& a, const std::wstring& wb) { a += ConvertToString(wb); },
                [&](std::wstring& wa,const std::string& b) { wa += ConvertToWString(b); },
                [&](std::wstring& wa,const std::wstring& wb) { wa += wb; }
                }, data, rhs.data);
            return *this;
        }
    };

    // String::Stringと記述するのが冗長なので、Make関数を定義して簡略化

    template <typename... Args>
    inline String Make(fmt::format_string<Args...> fmt, Args&&... args)
    {
        return String(fmt::format(fmt, std::forward<Args>(args)...));
    }

    template <typename... Args>
    inline String Make(fmt::wformat_string<Args...> fmt, Args&&... args)
    {
        return String(fmt::format(fmt, std::forward<Args>(args)...));
    }
};


