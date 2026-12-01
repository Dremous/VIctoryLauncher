#pragma once
#include "Pages/VersionsPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct VersionsPage : VersionsPageT<VersionsPage>
    {
        VersionsPage();
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct VersionsPage : VersionsPageT<VersionsPage, implementation::VersionsPage>
    {
    };
}
