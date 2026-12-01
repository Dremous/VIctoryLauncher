#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    std::wstring Fmt(const wchar_t* format, ...);
    std::wstring Trim(std::wstring value);
    std::wstring ToLower(std::wstring value);
    bool StartsWithInsensitive(std::wstring_view value, std::wstring_view prefix);
    bool EndsWithInsensitive(std::wstring_view value, std::wstring_view suffix);
    std::wstring ReplaceAll(std::wstring value, std::wstring_view from, std::wstring_view to);
    std::vector<std::wstring> SplitLines(const std::wstring& text);
    std::vector<std::wstring> Split(const std::wstring& text, wchar_t separator);
    std::wstring Join(const std::vector<std::wstring>& items, std::wstring_view separator);

    std::wstring WideFromUtf8(std::string_view text);
    std::string Utf8FromWide(std::wstring_view text);

    std::wstring JoinPath(std::wstring_view left, std::wstring_view right);
    std::wstring FileName(std::wstring_view path);
    std::wstring ParentDirectory(std::wstring_view path);
    bool FileExists(std::wstring_view path);
    bool DirectoryExists(std::wstring_view path);
    uint64_t FileSize(std::wstring_view path);

    std::wstring ReadTextFile(std::wstring_view path, bool* ok = nullptr);
    bool WriteTextFile(std::wstring_view path, std::wstring_view text, bool* ok = nullptr);
    bool EnsureDirectory(std::wstring_view path);

    std::wstring GetEnv(std::wstring_view name);
    std::wstring LocalAppDataDirectory();
    std::wstring KnownFolderPath(REFKNOWNFOLDERID id);

    std::wstring NowStamp();
    std::wstring TimeStampFromUnix(int64_t seconds, bool local);

    std::wstring QuoteArgument(std::wstring_view argument);
    void OpenUrl(std::wstring_view url);
    void OpenFolder(std::wstring_view path);

    bool ReadPeBuildTime(std::wstring_view path, std::wstring& readable);
}
