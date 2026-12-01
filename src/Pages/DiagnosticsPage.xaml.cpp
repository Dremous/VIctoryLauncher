#include "pch.h"
#include "Pages/DiagnosticsPage.xaml.h"
#include "DiagnosticsPage.g.cpp"

#include <filesystem>

#include "Core/AppContext.h"
#include "Core/Checks.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"
#include "Core/Version.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Windows::UI::Text;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        std::wstring HumanBytes(uint64_t bytes)
        {
            if (bytes >= (1ull << 30))
            {
                return Fmt(L"%.2f GB", static_cast<double>(bytes) / static_cast<double>(1ull << 30));
            }
            if (bytes >= (1ull << 20))
            {
                return Fmt(L"%.1f MB", static_cast<double>(bytes) / static_cast<double>(1ull << 20));
            }
            if (bytes >= 1024)
            {
                return Fmt(L"%.1f KB", static_cast<double>(bytes) / 1024.0);
            }
            return Fmt(L"%llu B", bytes);
        }

        Brush ResourceBrush(std::wstring_view key)
        {
            auto resources = Application::Current().Resources();
            auto resourceKey = box_value(hstring(std::wstring(key)));
            try
            {
                if (auto brush = resources.Lookup(resourceKey).try_as<Brush>())
                {
                    return brush;
                }
            }
            catch (...)
            {
            }
            return SolidColorBrush(Colors::Gray());
        }

        std::wstring SafeStamp()
        {
            std::wstring stamp = NowStamp();
            for (wchar_t& c : stamp)
            {
                if (c == L' ' || c == L':' || c == L'/' || c == L'\\')
                {
                    c = L'-';
                }
            }
            return stamp;
        }

        std::wstring TagOf(IInspectable const& object)
        {
            auto element = object.try_as<FrameworkElement>();
            if (!element)
            {
                return {};
            }
            if (auto tag = element.Tag())
            {
                try
                {
                    return std::wstring(unbox_value<hstring>(tag));
                }
                catch (...)
                {
                }
            }
            return {};
        }

        void SelectComboByTag(ComboBox const& combo, std::wstring const& value)
        {
            auto items = combo.Items();
            for (uint32_t i = 0; i < items.Size(); ++i)
            {
                auto item = items.GetAt(i).try_as<ComboBoxItem>();
                if (!item)
                {
                    continue;
                }
                if (TagOf(item) == value)
                {
                    combo.SelectedIndex(static_cast<int>(i));
                    return;
                }
            }
            combo.SelectedIndex(-1);
        }

        void CopyFileIfExists(std::wstring const& source, std::wstring const& destination)
        {
            if (FileExists(source))
            {
                EnsureDirectory(ParentDirectory(destination));
                CopyFileW(source.c_str(), destination.c_str(), FALSE);
            }
        }

        void CopyRecentLogs(std::wstring const& sourceDirectory, std::wstring const& destinationDirectory, size_t limit)
        {
            if (!DirectoryExists(sourceDirectory))
            {
                return;
            }
            EnsureDirectory(destinationDirectory);
            std::vector<std::filesystem::directory_entry> entries;
            std::error_code error;
            try
            {
                for (const auto& entry : std::filesystem::directory_iterator(sourceDirectory, std::filesystem::directory_options::skip_permission_denied, error))
                {
                    if (error)
                    {
                        error.clear();
                        continue;
                    }
                    if (!entry.is_regular_file(error) || entry.path().extension().wstring() != L".log")
                    {
                        error.clear();
                        continue;
                    }
                    entries.push_back(entry);
                }
            }
            catch (...)
            {
                return;
            }
            std::sort(entries.begin(), entries.end(), [](const auto& left, const auto& right)
            {
                std::error_code leftError;
                std::error_code rightError;
                return left.last_write_time(leftError) > right.last_write_time(rightError);
            });
            for (size_t i = 0; i < entries.size() && i < limit; ++i)
            {
                CopyFileW(entries[i].path().c_str(), JoinPath(destinationDirectory, entries[i].path().filename().c_str()).c_str(), FALSE);
            }
        }

        bool BackupState(std::wstring& backupPath, std::wstring& error)
        {
            backupPath.clear();
            error.clear();
            if (!FileExists(StateFile()))
            {
                return true;
            }
            std::wstring directory = JoinPath(StateDirectory(), L"backups");
            if (!EnsureDirectory(directory))
            {
                error = L"无法创建备份目录";
                return false;
            }
            backupPath = JoinPath(directory, L"state-" + SafeStamp() + L".json");
            if (!CopyFileW(StateFile().c_str(), backupPath.c_str(), FALSE))
            {
                error = Fmt(L"无法备份 state.json（错误 %lu）", GetLastError());
                backupPath.clear();
                return false;
            }
            return true;
        }

        std::wstring LevelLabel(CheckLevel level)
        {
            switch (level)
            {
            case CheckLevel::Error:
                return L"错误";
            case CheckLevel::Warning:
                return L"警告";
            default:
                return L"提示";
            }
        }
    }

    DiagnosticsPage::DiagnosticsPage()
    {
        InitializeComponent();
    }

    void DiagnosticsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshAll();
    }

    void DiagnosticsPage::RefreshAll()
    {
        RefreshChecks();
        RefreshSystem();
        LoadShaderSettings();
        RefreshCacheAsync();
    }

    void DiagnosticsPage::RefreshChecks()
    {
        auto& context = AppContext::Get();
        issues_ = ValidateGraphics(context.State().graphics, context.System());
        IssueHost().Children().Clear();

        int errors = 0;
        int warnings = 0;
        int infos = 0;
        for (const CheckItem& item : issues_)
        {
            if (item.level == CheckLevel::Error)
            {
                ++errors;
            }
            else if (item.level == CheckLevel::Warning)
            {
                ++warnings;
            }
            else
            {
                ++infos;
            }
            AddIssueCard(item);
        }

        if (issues_.empty())
        {
            CheckItem ok;
            ok.level = CheckLevel::Info;
            ok.title = L"未发现明显冲突";
            ok.detail = L"当前设置没有触发内置规则。仍建议查看「运行环境」，并在游戏内 F3 观察显存与帧时间。";
            ok.suggestion = L"如果仍然闪退，直接生成支持包，把日志一起反馈。";
            AddIssueCard(ok);
        }

        CheckSummary().Text(hstring(Fmt(L"%d 个错误 · %d 个警告 · %d 条提示", errors, warnings, infos)));
        CheckSummary().Foreground(errors > 0 ? ResourceBrush(L"App.DangerBrush") :
                                    warnings > 0 ? ResourceBrush(L"App.WarnBrush") :
                                                   ResourceBrush(L"App.SuccessBrush"));
        CheckStatus().Text(hstring(Fmt(L"校验时间：%ls。修改设置后请重新校验。", NowStamp().c_str())));
    }

    void DiagnosticsPage::AddIssueCard(CheckItem const& item)
    {
        Border card;
        card.BorderThickness(Thickness{3, 0, 0, 0});
        card.Padding(Thickness{12, 9, 12, 9});
        card.Margin(Thickness{0, 0, 0, 8});
        card.BorderBrush(item.level == CheckLevel::Error ? ResourceBrush(L"App.DangerBrush") :
                          item.level == CheckLevel::Warning ? ResourceBrush(L"App.WarnBrush") :
                                                              ResourceBrush(L"App.AccentBrush"));

        StackPanel panel;
        panel.Spacing(3);

        Grid header;
        header.ColumnSpacing(8);
        ColumnDefinition badgeColumn;
        badgeColumn.Width(GridLength(0, GridUnitType::Auto));
        header.ColumnDefinitions().Append(badgeColumn);
        ColumnDefinition titleColumn;
        titleColumn.Width(GridLength(1, GridUnitType::Star));
        header.ColumnDefinitions().Append(titleColumn);

        Border badge;
        badge.Padding(Thickness{7, 1, 7, 2});
        badge.VerticalAlignment(VerticalAlignment::Center);
        badge.Background(card.BorderBrush());
        TextBlock badgeText;
        badgeText.Text(hstring(LevelLabel(item.level)));
        badgeText.FontSize(11);
        badgeText.FontWeight(FontWeights::SemiBold());
        badgeText.Foreground(ResourceBrush(L"App.WhiteBrush"));
        badge.Child(badgeText);
        header.Children().Append(badge);

        TextBlock title;
        title.Text(hstring(item.title));
        title.FontWeight(FontWeights::SemiBold());
        title.TextWrapping(TextWrapping::Wrap);
        Grid::SetColumn(title, 1);
        header.Children().Append(title);
        panel.Children().Append(header);

        TextBlock detail;
        detail.Text(hstring(item.detail));
        detail.FontSize(12);
        detail.TextWrapping(TextWrapping::Wrap);
        detail.IsTextSelectionEnabled(true);
        detail.Foreground(ResourceBrush(L"App.TextSecondaryBrush"));
        panel.Children().Append(detail);

        TextBlock suggestion;
        suggestion.Text(hstring(L"建议：" + item.suggestion));
        suggestion.FontSize(12);
        suggestion.TextWrapping(TextWrapping::Wrap);
        suggestion.Foreground(ResourceBrush(L"App.TextPrimaryBrush"));
        panel.Children().Append(suggestion);

        card.Child(panel);
        IssueHost().Children().Append(card);
    }

    void DiagnosticsPage::RefreshSystem()
    {
        SystemText().Text(hstring(BuildSystemReport()));
    }

    std::wstring DiagnosticsPage::BuildSystemReport() const
    {
        auto& context = AppContext::Get();
        const AppState& state = context.State();
        const SystemInfo& system = context.System();
        const RuntimeInfo& runtime = context.Runtime();
        std::wstring home = state.victoryHome.empty() ? DefaultVictoryHome() : state.victoryHome;
        std::wstring menu = MenuFilePath(home);

        std::wstringstream out;
        out << L"VIctory Launcher " << kLauncherVersion << L"\r\n";
        out << L"生成时间：" << NowStamp() << L"\r\n\r\n";

        out << L"【系统】\r\n";
        out << L"操作系统：" << (system.osName.empty() ? L"未知" : system.osName);
        if (system.build)
        {
            out << L"（build " << system.build << L"）";
        }
        out << L"\r\n";
        out << L"CPU：" << (system.cpuName.empty() ? L"未知" : system.cpuName) << L"\r\n";
        out << L"内存：" << (system.ramBytes ? HumanBytes(system.ramBytes) : L"未知") << L"\r\n";
        out << L"NVIDIA 驱动：" << (system.hasNvidia ? L"已检测到" : L"未检测到") << L"\r\n";
        if (!system.gpus.empty())
        {
            out << L"GPU：\r\n";
            for (const GpuInfo& gpu : system.gpus)
            {
                out << L"  - " << gpu.name << L"（" << HumanBytes(gpu.vramBytes);
                if (gpu.software)
                {
                    out << L"，软件渲染";
                }
                out << L"）\r\n";
            }
        }
        else
        {
            out << L"GPU：未识别\r\n";
        }
        if (system.screenWidth && system.screenHeight)
        {
            out << L"屏幕：" << system.screenWidth << L" × " << system.screenHeight;
            if (system.refreshHz)
            {
                out << L" @ " << system.refreshHz << L" Hz";
            }
            out << L"\r\n";
        }
        out << L"\r\n";

        out << L"【路径】\r\n";
        out << L"启动器数据：" << StateDirectory() << L"\r\n";
        out << L"state.json：" << StateFile() << L"\r\n";
        out << L"VICTORY_HOME：" << home << L"\r\n";
        out << L"F1 文件：" << menu;
        if (FileExists(menu))
        {
            out << L"（" << HumanBytes(FileSize(menu)) << L"）";
        }
        out << L"\r\n";
        out << L"着色器缓存：" << (cachePath_.empty() ? ShaderCacheDirectory(state, state.graphics) : cachePath_) << L"\r\n";
        out << L"启动器日志：" << LauncherLogDirectory() << L"\r\n";
        out << L"游戏目录：" << (state.gameDir.empty() ? L"未设置" : state.gameDir) << L"\r\n";
        out << L"游戏 exe：" << (context.GameExe().empty() ? L"未找到" : context.GameExe()) << L"\r\n";
        out << L"\r\n";

        out << L"【运行库】\r\n";
        out << L"victory.exe：" << (runtime.path.empty() ? (state.runtimePath.empty() ? L"未设置" : state.runtimePath) : runtime.path) << L"\r\n";
        out << L"版本标签：" << (runtime.tag.empty() ? L"本地构建" : runtime.tag) << L"\r\n";
        out << L"文件大小：" << (runtime.bytes ? HumanBytes(runtime.bytes) : L"未知") << L"\r\n";
        out << L"SHA-256：" << (runtime.sha256.empty() ? L"未计算" : runtime.sha256) << L"\r\n";
        out << L"安装记录：" << (state.installedTag.empty() ? L"无" : state.installedTag);
        if (!state.installedAt.empty())
        {
            out << L"（" << state.installedAt << L"）";
        }
        out << L"\r\n\r\n";

        out << L"【当前配置】\r\n";
        out << context.ProfileSummary() << L"\r\n";
        return out.str();
    }

    std::wstring DiagnosticsPage::BuildChecksReport() const
    {
        std::wstringstream out;
        out << L"VIctory Launcher " << kLauncherVersion << L" 设置校验\r\n";
        out << L"生成时间：" << NowStamp() << L"\r\n\r\n";
        if (issues_.empty())
        {
            out << L"未发现明显冲突。\r\n";
            return out.str();
        }
        for (const CheckItem& item : issues_)
        {
            out << L"[" << LevelLabel(item.level) << L"] " << item.title << L"\r\n";
            out << item.detail << L"\r\n";
            out << L"建议：" << item.suggestion << L"\r\n\r\n";
        }
        return out.str();
    }

    void DiagnosticsPage::RefreshCacheAsync()
    {
        auto& context = AppContext::Get();
        cachePath_ = ShaderCacheDirectory(context.State(), context.State().graphics);
        CachePathText().Text(hstring(L"缓存目录：" + cachePath_));
        CacheStatsText().Text(hstring(L"正在统计缓存…"));
        auto strong = get_strong();
        auto queue = DispatcherQueue();
        std::thread([this, strong, queue, path = cachePath_]()
        {
            ShaderCacheInfo info = InspectShaderCache(path);
            queue.TryEnqueue([this, strong, info]()
            {
                if (info.exists)
                {
                    CacheStatsText().Text(hstring(Fmt(L"%llu 个文件 · %ls", info.files, HumanBytes(info.bytes).c_str())));
                }
                else
                {
                    CacheStatsText().Text(hstring(L"缓存目录尚不存在；首次预载或启动游戏后会自动创建。"));
                }
            });
        }).detach();
    }

    void DiagnosticsPage::LoadShaderSettings()
    {
        loading_ = true;
        auto& graphics = AppContext::Get().State().graphics;
        PreloadOnStartToggle().IsOn(graphics.preloadShaders);
        KeepOldShadersToggle().IsOn(!GetSwitch(L"VICTORY_KEEP_OLD_SHADERS").empty());
        SelectComboByTag(PreloadJobsCombo(), GetSwitch(L"VICTORY_PRELOAD_JOBS"));
        SelectComboByTag(CacheDaysCombo(), GetSwitch(L"VICTORY_SHADER_CACHE_DAYS"));
        loading_ = false;
    }

    std::wstring DiagnosticsPage::GetSwitch(std::wstring const& key, std::wstring const& fallback) const
    {
        auto& switches = AppContext::Get().State().graphics.switches;
        auto exact = switches.find(key);
        if (exact != switches.end())
        {
            return exact->second;
        }
        for (const auto& [name, value] : switches)
        {
            if (_wcsicmp(name.c_str(), key.c_str()) == 0)
            {
                return value;
            }
        }
        return fallback;
    }

    void DiagnosticsPage::SetSwitch(std::wstring const& key, std::wstring const& value, std::wstring const& defaultValue)
    {
        auto& switches = AppContext::Get().State().graphics.switches;
        if (value.empty() || value == defaultValue)
        {
            switches.erase(key);
            return;
        }
        switches[key] = value;
    }

    void DiagnosticsPage::SaveShaderChange(std::wstring const& message)
    {
        if (AppContext::Get().Save())
        {
            ShaderStatus().Text(hstring(message));
            if (auto window = MainWindow::Current())
            {
                window->UpdateLeftPanel();
            }
        }
        else
        {
            ShaderStatus().Text(hstring(L"保存失败；请检查启动器目录是否可写。"));
        }
    }

    void DiagnosticsPage::OnShaderToggleChanged(IInspectable const& sender, RoutedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        auto toggle = sender.try_as<ToggleSwitch>();
        if (!toggle)
        {
            return;
        }
        std::wstring tag = TagOf(toggle);
        bool value = toggle.IsOn();
        if (tag == L"preloadOnStart")
        {
            AppContext::Get().State().graphics.preloadShaders = value;
            SaveShaderChange(L"已保存「启动时自动预载」。下次启动游戏时生效。");
        }
        else if (tag == L"keepOld")
        {
            SetSwitch(L"VICTORY_KEEP_OLD_SHADERS", value ? L"1" : L"", L"");
            SaveShaderChange(L"已保存「保留旧着色器」。下次预载时生效。");
        }
    }

    void DiagnosticsPage::OnShaderComboChanged(IInspectable const& sender, SelectionChangedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        auto combo = sender.try_as<ComboBox>();
        if (!combo)
        {
            return;
        }
        std::wstring tag = TagOf(combo);
        auto selected = combo.SelectedItem().try_as<ComboBoxItem>();
        std::wstring value = selected ? TagOf(selected) : std::wstring{};
        if (tag == L"preloadJobs")
        {
            SetSwitch(L"VICTORY_PRELOAD_JOBS", value, L"");
            SaveShaderChange(L"已保存「预载线程数」。下次预载时生效。");
        }
        else if (tag == L"cacheDays")
        {
            SetSwitch(L"VICTORY_SHADER_CACHE_DAYS", value, L"");
            SaveShaderChange(L"已保存「缓存保留天数」。下次预载/清理时生效。");
        }
    }

    void DiagnosticsPage::OnRefreshChecksClick(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshChecks();
    }

    void DiagnosticsPage::OnRefreshCacheClick(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshCacheAsync();
    }

    void DiagnosticsPage::OnOpenCacheClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        cachePath_ = ShaderCacheDirectory(context.State(), context.State().graphics);
        if (!EnsureDirectory(cachePath_) || !DirectoryExists(cachePath_))
        {
            ShaderStatus().Text(hstring(L"缓存目录不存在，也无法创建：" + cachePath_));
            return;
        }
        ShaderStatus().Text(hstring(L"已打开缓存目录。"));
        OpenFolder(cachePath_);
    }

    void DiagnosticsPage::OnPreloadClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        if (context.IsGameRunning())
        {
            ShaderStatus().Text(hstring(L"游戏或预载进程正在运行。请等它退出后再预载。"));
            return;
        }
        if (!context.CanLaunch())
        {
            ShaderStatus().Text(hstring(L"无法启动预载：请先在「启动」页选择有效的 victory.exe。"));
            return;
        }
        if (auto window = MainWindow::Current())
        {
            window->StartGame(true);
            ShaderStatus().Text(hstring(L"已启动预载。它会在后台构建着色器，完成后游戏进程退出。"));
        }
    }

    winrt::fire_and_forget DiagnosticsPage::ConfirmClearCacheAsync()
    {
        auto lifetime = get_strong();
        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"清除着色器缓存？")));
        dialog.PrimaryButtonText(hstring(L"清除"));
        dialog.CloseButtonText(hstring(L"取消"));
        dialog.DefaultButton(ContentDialogButton::Close);
        TextBlock content;
        content.TextWrapping(TextWrapping::Wrap);
        content.Text(hstring(L"将调用 victory.exe clear-shaders 删除着色器缓存。不会删除存档、state.json 或 victory-settings.txt。\n\n下次启动或预载会重新构建缓存，首次可能较慢。"));
        dialog.Content(content);
        ContentDialogResult result = co_await dialog.ShowAsync();
        if (result != ContentDialogResult::Primary)
        {
            co_return;
        }
        std::wstring error;
        if (AppContext::Get().RunTool(L"clear-shaders", error))
        {
            ShaderStatus().Text(hstring(L"已启动缓存清理。进程完成后点「刷新统计」查看结果。"));
        }
        else
        {
            ShaderStatus().Text(hstring(L"清理失败：" + error));
        }
    }

    void DiagnosticsPage::OnClearCacheClick(IInspectable const&, RoutedEventArgs const&)
    {
        ConfirmClearCacheAsync();
    }

    winrt::fire_and_forget DiagnosticsPage::ConfirmSafeModeAsync()
    {
        auto lifetime = get_strong();
        StackPanel content;
        content.Spacing(8);
        TextBlock summary;
        summary.TextWrapping(TextWrapping::Wrap);
        summary.Text(hstring(L"将切换到以下保守组合：\n• 主机档位 Series S · 场景 720p\n• DLSS 关闭 · 帧生成关闭 · 60 FPS\n• 窗口模式 · 关闭强制无边框\n• 关闭光线追踪 / 硬件光追 · 光照默认\n• 纹素预算 70% · 管线 4 · 关闭启动预载\n• 关闭性能面板 · 打开 FPS 行"));
        content.Children().Append(summary);
        TextBlock warning;
        warning.TextWrapping(TextWrapping::Wrap);
        warning.Text(hstring(L"同时会清空 F1 的覆盖项、额外环境变量、额外命令行参数和原生尺寸覆盖；这些内容可能包含你手动加的优化参数。应用前会先把当前 state.json 备份到 VictoryLauncher.runtime\\data\\backups。\n\n安全模式需要重启游戏才生效。"));
        content.Children().Append(warning);

        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"启用一键安全模式？")));
        dialog.PrimaryButtonText(hstring(L"备份并应用"));
        dialog.CloseButtonText(hstring(L"取消"));
        dialog.DefaultButton(ContentDialogButton::Close);
        dialog.Content(content);
        ContentDialogResult result = co_await dialog.ShowAsync();
        if (result != ContentDialogResult::Primary)
        {
            co_return;
        }

        std::wstring backupPath;
        std::wstring backupError;
        if (!BackupState(backupPath, backupError))
        {
            CheckStatus().Text(hstring(L"未应用安全模式：" + backupError));
            co_return;
        }

        auto& context = AppContext::Get();
        ApplySafeMode(context.State().graphics);
        if (!context.Save())
        {
            CheckStatus().Text(hstring(L"安全模式已套用到内存，但保存 state.json 失败；请检查目录权限。"));
            co_return;
        }
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
        }
        RefreshAll();
        CheckStatus().Text(hstring(backupPath.empty()
            ? L"已应用安全模式。state.json 原本不存在，因此没有生成备份。"
            : L"已应用安全模式。原配置已备份到：" + backupPath));
    }

    void DiagnosticsPage::OnSafeModeClick(IInspectable const&, RoutedEventArgs const&)
    {
        ConfirmSafeModeAsync();
    }

    void DiagnosticsPage::OnExportSupportClick(IInspectable const&, RoutedEventArgs const&)
    {
        ConfirmExportSupportAsync();
    }

    winrt::fire_and_forget DiagnosticsPage::ConfirmExportSupportAsync()
    {
        auto lifetime = get_strong();
        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"生成诊断支持包？")));
        dialog.PrimaryButtonText(hstring(L"生成"));
        dialog.CloseButtonText(hstring(L"取消"));
        dialog.DefaultButton(ContentDialogButton::Close);
        TextBlock content;
        content.TextWrapping(TextWrapping::Wrap);
        content.Text(hstring(L"会收集启动器日志、崩溃日志、state.json、victory-settings.txt、最近游戏日志、运行环境和校验结果，并压缩成 zip。\n\n支持包可能包含本机路径、显卡信息和日志内容；发送给他人前请先检查。"));
        dialog.Content(content);
        ContentDialogResult result = co_await dialog.ShowAsync();
        if (result != ContentDialogResult::Primary)
        {
            co_return;
        }

        std::wstring report = BuildSystemReport();
        StartSupportBundle(report);
        co_return;
    }

    void DiagnosticsPage::StartSupportBundle(std::wstring const& report)
    {
        SupportStatus().Text(hstring(L"正在收集日志和配置…"));
        OpenSupportButton().Visibility(Visibility::Collapsed);
        OpenSupportFolderButton().Visibility(Visibility::Collapsed);
        auto strong = get_strong();
        auto queue = DispatcherQueue();
        std::wstring checks = BuildChecksReport();
        AppState stateCopy = AppContext::Get().State();
        std::thread([this, strong, queue, report, checks, stateCopy]()
        {
            SupportBundleResult result = BuildSupportBundle(report, checks, stateCopy);
            queue.TryEnqueue([this, strong, result]()
            {
                supportZip_ = result.zip;
                supportFolder_ = result.folder;
                if (result.ok)
                {
                    SupportStatus().Text(hstring(Fmt(L"支持包已生成：%ls\r\n大小：%ls", result.zip.c_str(), HumanBytes(FileSize(result.zip)).c_str())));
                    OpenSupportButton().Visibility(Visibility::Visible);
                    OpenSupportFolderButton().Visibility(Visibility::Visible);
                }
                else
                {
                    SupportStatus().Text(hstring(L"生成压缩包失败：" + result.error + L"\r\n临时文件保留在：" + result.folder));
                    OpenSupportFolderButton().Visibility(Visibility::Visible);
                }
            });
        }).detach();
    }

    DiagnosticsPage::SupportBundleResult DiagnosticsPage::BuildSupportBundle(std::wstring const& report, std::wstring const& checksReport, AppState const& state) const
    {
        SupportBundleResult result;
        std::wstring home = state.victoryHome.empty() ? DefaultVictoryHome() : state.victoryHome;
        std::wstring stamp = SafeStamp();
        std::wstring root = JoinPath(StateDirectory(), L"support");
        std::wstring folder = JoinPath(root, L"support-" + stamp);
        result.folder = folder;
        result.zip = JoinPath(root, L"support-" + stamp + L".zip");

        if (!EnsureDirectory(folder))
        {
            result.error = L"无法创建支持包目录：" + folder;
            return result;
        }

        CopyFileIfExists(StateFile(), JoinPath(folder, L"state.json"));
        CopyFileIfExists(MenuFilePath(home), JoinPath(folder, L"victory-settings.txt"));
        CopyRecentLogs(LauncherLogDirectory(), JoinPath(folder, L"launcher-logs"), 8);
        CopyRecentLogs(JoinPath(home, L"logs"), JoinPath(folder, L"game-logs"), 4);

        ShaderCacheInfo cache = InspectShaderCache(ShaderCacheDirectory(state, state.graphics));
        std::wstringstream cacheInfo;
        cacheInfo << L"路径：" << cache.path << L"\r\n";
        cacheInfo << L"存在：" << (cache.exists ? L"是" : L"否") << L"\r\n";
        cacheInfo << L"文件：" << cache.files << L"\r\n";
        cacheInfo << L"大小：" << HumanBytes(cache.bytes) << L"\r\n";
        WriteTextFile(JoinPath(folder, L"cache-info.txt"), cacheInfo.str());
        WriteTextFile(JoinPath(folder, L"system-info.txt"), report);
        WriteTextFile(JoinPath(folder, L"checks.txt"), checksReport);
        WriteTextFile(JoinPath(folder, L"README.txt"),
            L"VIctory Launcher 诊断支持包\r\n"
            L"包含：运行环境、设置校验、state.json、victory-settings.txt、启动器日志、最近游戏日志和着色器缓存统计。\r\n"
            L"支持包可能包含本机路径和日志内容，发送前请确认。\r\n");

        std::wstring error;
        if (!CreateZipFromDirectory(folder, result.zip, error))
        {
            result.error = error;
            return result;
        }

        std::error_code removeError;
        std::filesystem::remove_all(folder, removeError);
        result.ok = true;
        return result;
    }

    void DiagnosticsPage::OnOpenSupportClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (!supportZip_.empty() && FileExists(supportZip_))
        {
            OpenUrl(supportZip_);
        }
        else
        {
            SupportStatus().Text(hstring(L"压缩包不存在；请重新生成支持包。"));
        }
    }

    void DiagnosticsPage::OnOpenSupportFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring folder = supportZip_.empty() ? supportFolder_ : ParentDirectory(supportZip_);
        if (!folder.empty() && DirectoryExists(folder))
        {
            OpenFolder(folder);
        }
        else
        {
            SupportStatus().Text(hstring(L"支持包目录不存在；请重新生成支持包。"));
        }
    }
}
