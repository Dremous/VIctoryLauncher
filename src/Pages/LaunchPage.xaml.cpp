#include "pch.h"
#include "Pages/LaunchPage.xaml.h"
#include "LaunchPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/Log.h"
#include "Core/PortWatch.h"
#include "Core/SystemProbe.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using winrt::Windows::UI::Color;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        Brush DotBrush(int kind)
        {
            if (kind == 0)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x1F, 0x88, 0x3D));
            }
            if (kind == 1)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xC2, 0x7C, 0x0E));
            }
            return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xCE, 0x21, 0x11));
        }
    }

    LaunchPage::LaunchPage()
    {
        InitializeComponent();
    }

    void LaunchPage::Reload()
    {
        auto& context = AppContext::Get();
        const PortProject* project = context.SelectedProject();

        ProjectDot().Fill(DotBrush(project ? 0 : 2));
        if (project)
        {
            ProjectText().Text(hstring(project->name + L"  ·  " + project->status));
            HeroProjectText().Text(hstring(project->name));
            HeroSummaryText().Text(hstring(project->summary.empty() ? project->approach : project->summary));
            HeroScoreText().Text(hstring(Fmt(L"可游玩度 %.1f%%", project->score.score)));
            HeroStageText().Text(hstring(project->score.reachedLabel));
            HeroAdapterText().Text(hstring(project->adapter.label));
            ProjectStatusText().Text(hstring(PortProjectStatusSummary(*project)));
            ScoreBar().Value(project->score.score);
            ScoreDetailText().Text(hstring(Fmt(L"PortWatch 评分 %.1f / 100 · 阶段「%ls」· %ls",
                                              project->score.score, project->score.reachedLabel.c_str(),
                                              project->adapter.known ? L"已内置适配" : L"需要自定义命令")));
            ScoreMetricsText().Text(hstring(PortMetricText(*project)));
            AdapterLabelText().Text(hstring(L"适配器：" + project->adapter.label +
                                            (project->adapter.known ? L"（已内置）" : L"（自定义）")));
            std::wstring note = project->adapter.note;
            if (!project->adapter.argumentsTemplate.empty())
            {
                note += L"  默认参数：" + project->adapter.argumentsTemplate;
            }
            AdapterNoteText().Text(hstring(note));

            if (loadedProjectId_ != project->id)
            {
                loadedProjectId_ = project->id;
                ArgumentsBox().Text(hstring(context.State().argumentsTemplate));
            }
        }
        else
        {
            ProjectText().Text(L"尚未选择项目，请打开项目库");
            HeroProjectText().Text(L"选择一个项目");
            HeroSummaryText().Text(L"项目库里有 PortWatch 追踪的全部移植项目。");
            HeroScoreText().Text(L"可游玩度 —");
            HeroStageText().Text(L"阶段 —");
            HeroAdapterText().Text(L"适配器 —");
            ProjectStatusText().Text(L"未选择项目");
            ScoreBar().Value(0);
            ScoreDetailText().Text(L"选择一个项目后显示评分明细。");
            ScoreMetricsText().Text(L"");
            AdapterLabelText().Text(L"适配器：—");
            AdapterNoteText().Text(L"选择项目后会显示它的启动方式。");
            ArgumentsBox().Text(L"");
            loadedProjectId_.clear();
        }

        const auto& runtime = context.Runtime();
        RuntimeDot().Fill(DotBrush(runtime.found ? 0 : 2));
        RuntimeText().Text(hstring(runtime.found
                                      ? runtime.path + L"  ·  " + context.RuntimeVersionLabel()
                                      : L"尚未选择运行库；在左侧选择项目对应的 exe"));

        std::wstring game = context.GameExe();
        GameDot().Fill(DotBrush(game.empty() ? 2 : 0));
        GameText().Text(hstring(game.empty() ? L"未找到 game_scarlett_master.exe，请在左侧选择游戏目录" : game));

        const auto& system = context.System();
        if (system.gpus.empty())
        {
            GpuDot().Fill(DotBrush(1));
            GpuText().Text(L"未检测到可用显卡（DXGI 枚举为空）");
        }
        else
        {
            const GpuInfo& gpu = system.gpus.front();
            GpuDot().Fill(DotBrush(0));
            GpuText().Text(hstring(gpu.name + L"  ·  " + HumanBytes(gpu.vramBytes) + L" VRAM"));
        }

        bool memoryOk = system.ramBytes >= (32ull << 30);
        bool osOk = system.build >= 19041;
        MemoryDot().Fill(DotBrush(memoryOk && osOk ? 0 : 1));
        MemoryText().Text(hstring(Fmt(L"%ls  ·  %ls  ·  Build %u  ·  %ux%u @ %uHz",
                                      HumanBytes(system.ramBytes).c_str(),
                                      system.osName.c_str(),
                                      system.build,
                                      system.screenWidth,
                                      system.screenHeight,
                                      system.refreshHz)));

        updating_ = true;
        if (context.State().workingDirectory == L"game")
        {
            WorkingDirCombo().SelectedIndex(1);
        }
        else
        {
            WorkingDirCombo().SelectedIndex(0);
        }
        updating_ = false;

        ArgumentsPreview().Text(hstring(L"实际命令：" + context.BuildCommandLine()));
    }

    void LaunchPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void LaunchPage::OnRefreshClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        context.RefreshRuntime();
        Reload();
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
        }
    }

    void LaunchPage::OnOpenProjects(IInspectable const&, RoutedEventArgs const&)
    {
        if (auto window = MainWindow::Current())
        {
            window->NavigateTo(1);
        }
    }

    void LaunchPage::OnSaveArguments(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        context.State().argumentsTemplate = Trim(std::wstring(ArgumentsBox().Text()));
        context.State().customArguments = true;
        context.Save();
        Reload();
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
            window->ShowMessage(L"已保存启动参数", L"参数模板已写入便携状态文件。留空表示不传任何参数。");
        }
    }

    void LaunchPage::OnResetArguments(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        const PortProject* project = context.SelectedProject();
        context.State().customArguments = false;
        context.State().argumentsTemplate = project ? project->adapter.argumentsTemplate : std::wstring{};
        context.Save();
        Reload();
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
            window->ShowMessage(L"已恢复默认参数", L"使用当前项目内置适配器的命令模板。");
        }
    }

    void LaunchPage::OnWorkingDirChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (updating_)
        {
            return;
        }
        auto item = WorkingDirCombo().SelectedItem().try_as<ComboBoxItem>();
        if (!item)
        {
            return;
        }
        std::wstring mode = unbox_value<hstring>(item.Tag()).c_str();
        auto& context = AppContext::Get();
        context.State().workingDirectory = mode;
        context.Save();
        ArgumentsPreview().Text(hstring(L"实际命令：" + context.BuildCommandLine()));
    }
}
