#include "pch.h"
#include "Core/Util.h"

#include <cstdarg>
#include <cwchar>
#include <shlobj.h>

namespace VictoryLauncher::Core
{
    std::wstring Fmt(const wchar_t* format, ...)
    {
        va_list args;
        va_start(args, format);
        int count = _vscwprintf(format, args);
        va_end(args);
        if (count <= 0)
        {
            return {};
        }
        std::wstring text(static_cast<size_t>(count) + 1, L'\0');
        va_start(args, format);
        vswprintf_s(text.data(), text.size(), format, args);
        va_end(args);
        text.resize(static_cast<size_t>(count));
        return text;
    }

    std::wstring Trim(std::wstring value)
    {
        const wchar_t* space = L" \t\r\n";
        size_t first = value.find_first_not_of(space);
        if (first == std::wstring::npos)
        {
            return {};
        }
        size_t last = value.find_last_not_of(space);
        return value.substr(first, last - first + 1);
    }

    std::wstring ToLower(std::wstring value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
        return value;
    }

    bool StartsWithInsensitive(std::wstring_view value, std::wstring_view prefix)
    {
        if (value.size() < prefix.size())
        {
            return false;
        }
        for (size_t i = 0; i < prefix.size(); ++i)
        {
            if (towlower(value[i]) != towlower(prefix[i]))
            {
                return false;
            }
        }
        return true;
    }

    bool EndsWithInsensitive(std::wstring_view value, std::wstring_view suffix)
    {
        if (value.size() < suffix.size())
        {
            return false;
        }
        return StartsWithInsensitive(value.substr(value.size() - suffix.size()), suffix);
    }

    std::wstring ReplaceAll(std::wstring value, std::wstring_view from, std::wstring_view to)
    {
        if (from.empty())
        {
            return value;
        }
        size_t position = 0;
        while ((position = value.find(from, position)) != std::wstring::npos)
        {
            value.replace(position, from.size(), to);
            position += to.size();
        }
        return value;
    }

    std::vector<std::wstring> SplitLines(const std::wstring& text)
    {
        std::vector<std::wstring> lines;
        std::wstring current;
        for (wchar_t c : text)
        {
            if (c == L'\r')
            {
                continue;
            }
            if (c == L'\n')
            {
                lines.push_back(current);
                current.clear();
            }
            else
            {
                current.push_back(c);
            }
        }
        lines.push_back(current);
        return lines;
    }

    std::vector<std::wstring> Split(const std::wstring& text, wchar_t separator)
    {
        std::vector<std::wstring> parts;
        std::wstring current;
        for (wchar_t c : text)
        {
            if (c == separator)
            {
                parts.push_back(current);
                current.clear();
            }
            else
            {
                current.push_back(c);
            }
        }
        parts.push_back(current);
        return parts;
    }

    std::wstring Join(const std::vector<std::wstring>& items, std::wstring_view separator)
    {
        std::wstring result;
        for (size_t i = 0; i < items.size(); ++i)
        {
            if (i)
            {
                result += separator;
            }
            result += items[i];
        }
        return result;
    }

    std::wstring WideFromUtf8(std::string_view text)
    {
        if (text.empty())
        {
            return {};
        }
        int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring result(static_cast<size_t>(needed), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), needed);
        return result;
    }

    std::string Utf8FromWide(std::wstring_view text)
    {
        if (text.empty())
        {
            return {};
        }
        int needed = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
        std::string result(static_cast<size_t>(needed), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), needed, nullptr, nullptr);
        return result;
    }

    std::wstring JoinPath(std::wstring_view left, std::wstring_view right)
    {
        std::filesystem::path path(left);
        path /= right;
        return path.wstring();
    }

    std::wstring FileName(std::wstring_view path)
    {
        return std::filesystem::path(path).filename().wstring();
    }

    std::wstring ParentDirectory(std::wstring_view path)
    {
        return std::filesystem::path(path).parent_path().wstring();
    }

    bool FileExists(std::wstring_view path)
    {
        if (path.empty())
        {
            return false;
        }
        std::error_code error;
        return std::filesystem::is_regular_file(std::filesystem::path(path), error);
    }

    bool DirectoryExists(std::wstring_view path)
    {
        if (path.empty())
        {
            return false;
        }
        std::error_code error;
        return std::filesystem::is_directory(std::filesystem::path(path), error);
    }

    uint64_t FileSize(std::wstring_view path)
    {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(std::wstring(path).c_str(), GetFileExInfoStandard, &data))
        {
            return 0;
        }
        return (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    }

    std::wstring ReadTextFile(std::wstring_view path, bool* ok)
    {
        if (ok)
        {
            *ok = false;
        }
        std::ifstream stream{std::filesystem::path(path), std::ios::binary};
        if (!stream)
        {
            return {};
        }
        std::istreambuf_iterator<char> bytesBegin(stream);
        std::istreambuf_iterator<char> bytesEnd;
        std::string bytes(bytesBegin, bytesEnd);
        if (bytes.size() >= 3 && bytes[0] == '\xEF' && bytes[1] == '\xBB' && bytes[2] == '\xBF')
        {
            bytes.erase(0, 3);
        }
        if (ok)
        {
            *ok = true;
        }
        return WideFromUtf8(bytes);
    }

    bool WriteTextFile(std::wstring_view path, std::wstring_view text, bool* ok)
    {
        if (ok)
        {
            *ok = false;
        }
        EnsureDirectory(ParentDirectory(path));
        std::ofstream stream{std::filesystem::path(path), std::ios::binary | std::ios::trunc};
        if (!stream)
        {
            return false;
        }
        std::string bytes = Utf8FromWide(text);
        stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (ok)
        {
            *ok = stream.good();
        }
        return stream.good();
    }

    bool EnsureDirectory(std::wstring_view path)
    {
        if (path.empty())
        {
            return false;
        }
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(path), error);
        return !error;
    }

    std::wstring GetEnv(std::wstring_view name)
    {
        std::wstring buffer;
        DWORD size = GetEnvironmentVariableW(std::wstring(name).c_str(), nullptr, 0);
        if (size == 0)
        {
            return {};
        }
        buffer.resize(size);
        DWORD written = GetEnvironmentVariableW(std::wstring(name).c_str(), buffer.data(), size);
        if (written == 0 || written >= size)
        {
            return {};
        }
        buffer.resize(written);
        return buffer;
    }

    std::wstring KnownFolderPath(REFKNOWNFOLDERID id)
    {
        wchar_t* path = nullptr;
        std::wstring result;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &path)) && path)
        {
            result = path;
        }
        if (path)
        {
            CoTaskMemFree(path);
        }
        return result;
    }

    std::wstring LocalAppDataDirectory()
    {
        return KnownFolderPath(FOLDERID_LocalAppData);
    }

    std::wstring NowStamp()
    {
        SYSTEMTIME time{};
        GetLocalTime(&time);
        return Fmt(L"%04u-%02u-%02u %02u:%02u:%02u", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
    }

    std::wstring TimeStampFromUnix(int64_t seconds, bool local)
    {
        time_t value = static_cast<time_t>(seconds);
        tm parts{};
        if (local)
        {
            localtime_s(&parts, &value);
        }
        else
        {
            gmtime_s(&parts, &value);
        }
        return Fmt(L"%04d-%02d-%02d %02d:%02d", parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday, parts.tm_hour, parts.tm_min);
    }

    std::wstring QuoteArgument(std::wstring_view argument)
    {
        if (argument.empty())
        {
            return L"\"\"";
        }
        bool needsQuotes = argument.find_first_of(L" \t\n\v\"") != std::wstring_view::npos;
        if (!needsQuotes)
        {
            return std::wstring(argument);
        }
        std::wstring result;
        result.push_back(L'"');
        size_t backslashes = 0;
        for (wchar_t c : argument)
        {
            if (c == L'\\')
            {
                ++backslashes;
                continue;
            }
            if (c == L'"')
            {
                result.append(backslashes * 2 + 1, L'\\');
                result.push_back(L'"');
                backslashes = 0;
                continue;
            }
            result.append(backslashes, L'\\');
            backslashes = 0;
            result.push_back(c);
        }
        result.append(backslashes * 2, L'\\');
        result.push_back(L'"');
        return result;
    }

    void OpenUrl(std::wstring_view url)
    {
        ShellExecuteW(nullptr, L"open", std::wstring(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void OpenFolder(std::wstring_view path)
    {
        if (path.empty())
        {
            return;
        }
        ShellExecuteW(nullptr, L"open", std::wstring(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    bool ReadPeBuildTime(std::wstring_view path, std::wstring& readable)
    {
        readable.clear();
        std::ifstream stream{std::filesystem::path(path), std::ios::binary};
        if (!stream)
        {
            return false;
        }
        IMAGE_DOS_HEADER dos{};
        stream.read(reinterpret_cast<char*>(&dos), sizeof(dos));
        if (!stream || dos.e_magic != IMAGE_DOS_SIGNATURE)
        {
            return false;
        }
        stream.seekg(dos.e_lfanew, std::ios::beg);
        DWORD signature = 0;
        stream.read(reinterpret_cast<char*>(&signature), sizeof(signature));
        if (!stream || signature != IMAGE_NT_SIGNATURE)
        {
            return false;
        }
        IMAGE_FILE_HEADER header{};
        stream.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (!stream)
        {
            return false;
        }
        time_t seconds = static_cast<time_t>(header.TimeDateStamp);
        tm parts{};
        localtime_s(&parts, &seconds);
        readable = Fmt(L"%04d-%02d-%02d %02d:%02d", parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday, parts.tm_hour, parts.tm_min);
        return true;
    }
}
