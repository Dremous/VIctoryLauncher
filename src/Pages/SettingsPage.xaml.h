#pragma once
#include "Pages/SettingsPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct SettingsPage : SettingsPageT<SettingsPage>
    {
        SettingsPage();
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage>
    {
    };
}
