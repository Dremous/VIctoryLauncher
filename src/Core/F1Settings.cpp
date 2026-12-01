#include "pch.h"
#include "Core/F1Settings.h"
#include "Core/Util.h"

namespace VictoryLauncher::Core
{
    std::map<std::wstring, std::wstring> ReadF1Settings(std::wstring_view path)
    {
        std::map<std::wstring, std::wstring> settings;
        bool ok = false;
        std::wstring text = ReadTextFile(path, &ok);
        if (!ok)
        {
            return settings;
        }
        for (const auto& line : SplitLines(text))
        {
            size_t equals = line.find(L'=');
            if (equals == std::wstring::npos)
            {
                continue;
            }
            std::wstring key = Trim(line.substr(0, equals));
            if (!StartsWithInsensitive(key, L"VICTORY_"))
            {
                continue;
            }
            settings[key] = Trim(line.substr(equals + 1));
        }
        return settings;
    }

    bool WriteF1Settings(std::wstring_view path, const std::map<std::wstring, std::wstring>& updates, std::wstring& error)
    {
        error.clear();
        bool exists = FileExists(path);
        std::wstring oldText = exists ? ReadTextFile(path) : std::wstring{};
        std::vector<std::wstring> lines = SplitLines(oldText);
        if (!lines.empty() && lines.back().empty())
        {
            lines.pop_back();
        }

        std::map<std::wstring, std::wstring> lower;
        for (const auto& [key, value] : updates)
        {
            lower[ToLower(key)] = value;
        }
        std::set<std::wstring> seen;
        std::vector<std::wstring> result;
        for (const auto& line : lines)
        {
            size_t equals = line.find(L'=');
            if (equals == std::wstring::npos)
            {
                result.push_back(line);
                continue;
            }
            std::wstring key = Trim(line.substr(0, equals));
            std::wstring lowerKey = ToLower(key);
            auto found = lower.find(lowerKey);
            if (found == lower.end())
            {
                result.push_back(line);
                continue;
            }
            if (seen.insert(lowerKey).second)
            {
                result.push_back(key + L"=" + found->second);
            }
        }
        for (const auto& [key, value] : updates)
        {
            if (seen.insert(ToLower(key)).second)
            {
                result.push_back(key + L"=" + value);
            }
        }
        std::wstring text = Join(result, L"\r\n");
        if (!text.empty())
        {
            text += L"\r\n";
        }
        if (exists && text == oldText)
        {
            return true;
        }
        if (exists)
        {
            std::wstring backup = std::wstring(path) + L".bak";
            CopyFileW(std::wstring(path).c_str(), backup.c_str(), FALSE);
        }
        bool ok = false;
        if (!WriteTextFile(path, text, &ok))
        {
            error = Fmt(L"无法写入 %ls", std::wstring(path).c_str());
            return false;
        }
        return true;
    }
}
