#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    struct PortAdapterInfo
    {
        std::wstring id;
        std::wstring label;
        std::vector<std::wstring> exeNames;
        std::wstring argumentsTemplate;
        std::wstring note;
        bool known = false;
    };

    PortAdapterInfo AdapterForProject(const std::wstring& projectId,
                                      const std::vector<std::wstring>& basedOn);
    std::wstring ExpandPortArguments(std::wstring argumentsTemplate,
                                     const std::wstring& gameDirectory,
                                     const std::wstring& gameExecutable,
                                     const std::wstring& projectId,
                                     const std::wstring& projectName);
}
