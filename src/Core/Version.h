#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    inline constexpr wchar_t kLauncherVersion[] = L"0.5.10";

    int CompareVersionTags(std::wstring_view left, std::wstring_view right);
    bool IsVersionNewer(std::wstring_view candidate, std::wstring_view current);
    std::wstring ShortHash(std::wstring_view hash);
    bool IsProcessRunning(std::wstring_view exeName);
}
