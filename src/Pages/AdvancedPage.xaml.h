#pragma once
#include "Pages/AdvancedPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct AdvancedPage : AdvancedPageT<AdvancedPage>
    {
        AdvancedPage();
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct AdvancedPage : AdvancedPageT<AdvancedPage, implementation::AdvancedPage>
    {
    };
}
