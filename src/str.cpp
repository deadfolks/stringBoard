#include "str.h"

#include <windows.h>

namespace str
{
    std::wstring widen (std::string_view utf8)
    {
        if (utf8.empty()) return {};
        const int n = MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0);
        std::wstring out ((size_t) n, L'\0');
        MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), out.data(), n);
        return out;
    }

    std::string narrow (std::wstring_view utf16)
    {
        if (utf16.empty()) return {};
        const int n = WideCharToMultiByte (CP_UTF8, 0, utf16.data(), (int) utf16.size(), nullptr, 0, nullptr, nullptr);
        std::string out ((size_t) n, '\0');
        WideCharToMultiByte (CP_UTF8, 0, utf16.data(), (int) utf16.size(), out.data(), n, nullptr, nullptr);
        return out;
    }

    static bool isSpace (wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; }

    std::wstring trim (std::wstring_view s)
    {
        size_t a = 0, b = s.size();
        while (a < b && isSpace (s[a])) ++a;
        while (b > a && isSpace (s[b - 1])) --b;
        return std::wstring (s.substr (a, b - a));
    }

    std::wstring trimEnd (std::wstring_view s)
    {
        size_t b = s.size();
        while (b > 0 && isSpace (s[b - 1])) --b;
        return std::wstring (s.substr (0, b));
    }

    std::wstring lower (std::wstring_view s)
    {
        std::wstring out (s);
        if (! out.empty())
            CharLowerBuffW (out.data(), (DWORD) out.size());
        return out;
    }

    bool startsWith (std::wstring_view s, std::wstring_view prefix)
    {
        return s.substr (0, prefix.size()) == prefix;
    }

    bool contains (std::wstring_view s, std::wstring_view part)
    {
        return s.find (part) != std::wstring_view::npos;
    }

    std::vector<std::wstring> lines (std::wstring_view s)
    {
        std::vector<std::wstring> out;
        size_t start = 0;
        for (;;)
        {
            const size_t end = s.find (L'\n', start);
            auto line = s.substr (start, end == std::wstring_view::npos ? std::wstring_view::npos : end - start);
            if (! line.empty() && line.back() == L'\r') line.remove_suffix (1);
            out.emplace_back (line);
            if (end == std::wstring_view::npos) break;
            start = end + 1;
        }
        return out;
    }

    std::wstring join (const std::vector<std::wstring>& parts, std::wstring_view sep)
    {
        std::wstring out;
        for (size_t i = 0; i < parts.size(); ++i)
        {
            if (i > 0) out += sep;
            out += parts[i];
        }
        return out;
    }

    std::wstring slug (std::wstring_view s)
    {
        std::wstring kept;
        for (wchar_t c : lower (s))
            if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L' ' || c == L'-')
                kept += c;
        kept = trim (kept);
        for (auto& c : kept)
            if (c == L' ') c = L'-';
        return kept;
    }

    std::wstring toCrLf (std::wstring_view s)
    {
        std::wstring out;
        out.reserve (s.size());
        for (wchar_t c : s)
        {
            if (c == L'\n') out += L'\r';
            out += c;
        }
        return out;
    }

    std::wstring toLf (std::wstring_view s)
    {
        std::wstring out;
        out.reserve (s.size());
        for (wchar_t c : s)
            if (c != L'\r') out += c;
        return out;
    }
}
