#pragma once
#include "Pages/LogsPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct LogsPage : LogsPageT<LogsPage>
    {
        LogsPage();
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct LogsPage : LogsPageT<LogsPage, implementation::LogsPage>
    {
    };
}
