#pragma once
#include "App.xaml.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct App : AppT<App>
    {
        App();
        void OnLaunched(winrt::Microsoft::UI::Xaml::LaunchActivatedEventArgs const& args);
    };
}
