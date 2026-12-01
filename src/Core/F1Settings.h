#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    std::map<std::wstring, std::wstring> ReadF1Settings(std::wstring_view path);
    bool WriteF1Settings(std::wstring_view path, const std::map<std::wstring, std::wstring>& updates, std::wstring& error);
}
