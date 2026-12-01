#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    std::wstring Sha256File(std::wstring_view path);
    std::wstring Sha256Text(std::wstring_view text);
}
