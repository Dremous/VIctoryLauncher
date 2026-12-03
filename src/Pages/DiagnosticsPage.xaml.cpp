#include "pch.h"
#include "Pages/DiagnosticsPage.xaml.h"
#include "DiagnosticsPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/PortWatch.h"
#include "Core/Util.h"
#include "Core/Version.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using winrt::Windows::UI::Text::FontWeights;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        Brush ResourceBrush(const wchar_t* key)
        {
            try
            {
                return Application::Current().Resources().Lookup(box_value(hstring(key))).as<Brush>();
            }
            catch (...)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x80, 0x80, 0x80));
            }
        }

        std::wstring LevelLabel(CheckLevel level)
        {
            switch (level)
            {
            case CheckLevel::Error: return L"错误";
            case CheckLevel::Warning: return L"警告";
            default: return L"提示";
            }
        }

        std::wstring SafeStamp()
        {
            std::wstring stamp = NowStamp();
            stamp = ReplaceAll(stamp, L" ", L"-");
            stamp = ReplaceAll(stamp, L":", L"");
            return stamp;
        }

        void CopyFileIfExists(const std::wstring& source, const std::wstring& target)
        {
            if (FileExists(source))
            {
                EnsureDirectory(ParentDirectory(target));
                CopyFileW(source.c_str(), target.c_str(), FALSE);
            }
        }

        void CopyRecentLogs(const std::wstring& source, const std::wstring& target, int limit)
        {
            if (!DirectoryExists(source))
            {
                return;
            }
            struct Entry { std::wstring path; uint64_t time; };
            std::vector<Entry> entries;
            std::error_code error;
            for (const auto& item : std::filesystem::directory_iterator(std::filesystem::path(source), error))
            {
                if (error || !item.is_regular_file())
                {
                    continue;
                }
                std::wstring path = item.path().wstring();
                if (ToLower(path).size() < 4 || ToLower(path).substr(ToLower(path).size() - 4) != L".log")
                {
                    continue;
                }
                uint64_t time = 0;
                try { time = static_cast<uint64_t>(item.last_write_time().time_since_epoch().count()); } catch (...) {}
                entries.push_back({path, time});
            }
            std::sort(entries.begin(), entries.end(), [](const Entry& left, const Entry& right) { return left.time > right.time; });
            EnsureDirectory(target);
            for (int i = 0; i < limit && i < static_cast<int>(entries.size()); ++i)
            {
                CopyFileIfExists(entries[i].path, JoinPath(target, FileName(entries[i].path)));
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
    }

    void DiagnosticsPage::RefreshChecks()
    {
        auto& context = AppContext::Get();
        issues_.clear();
        IssueHost().Children().Clear();

        const PortProject* project = context.SelectedProject();
        if (!project)
        {
            CheckItem item;
            item.level = CheckLevel::Error;
            item.title = L"没有选择 PortWatch 项目";
            item.detail = L"启动器不知道要用哪个项目、哪套适配器和哪个命令。";
            item.suggestion = L"到「项目」页选择一个项目；已下架的项目仍可选择本地副本。";
            issues_.push_back(item);
        }
        else
        {
            CheckItem info;
            info.level = CheckLevel::Info;
            info.title = L"项目：" + project->name;
            info.detail = Fmt(L"PortWatch 可游玩度 %.1f / 100（%ls），适配器 %ls。",
                              project->score.score, project->score.reachedLabel.c_str(), project->adapter.label.c_str());
            info.suggestion = project->status;
            issues_.push_back(info);

            if (project->nuked || project->missing)
            {
                CheckItem warning;
                warning.level = CheckLevel::Warning;
                warning.title = L"项目仓库当前不可用";
                warning.detail = project->statusDetail;
                warning.suggestion = L"如果你本地已有构建，仍可继续选择运行库；启动器不会下载项目文件。";
                issues_.push_back(warning);
            }
        }

        if (!context.Runtime().found)
        {
            CheckItem item;
            item.level = CheckLevel::Error;
            item.title = L"没有可用的运行库";
            item.detail = L"当前选择的项目需要它自己的 exe；不同分支的运行库不能保证兼容。";
            item.suggestion = L"在左侧选择项目对应的 exe；源码型项目先按 README 构建。";
            issues_.push_back(item);
        }
        else
        {
            CheckItem info;
            info.level = CheckLevel::Info;
            info.title = L"运行库：" + FileName(context.Runtime().path);
            info.detail = Fmt(L"%ls · %ls", context.Runtime().path.c_str(), context.RuntimeVersionLabel().c_str());
            info.suggestion = L"SHA-256 已记录，可在支持包里查看。";
            issues_.push_back(info);
        }

        if (context.GameExe().empty())
        {
            CheckItem item;
            item.level = CheckLevel::Error;
            item.title = L"游戏目录里没有游戏本体";
            item.detail = L"当前目录里找不到 game_scarlett_master.exe。";
            item.suggestion = L"选择包含游戏本体的目录；启动器只读取路径，不复制游戏文件。";
            issues_.push_back(item);
        }

        if (project && !project->adapter.known)
        {
            CheckItem item;
            item.level = CheckLevel::Warning;
            item.title = L"该项目使用自定义命令";
            item.detail = L"端口目录没有内置这个项目的参数模板，需要你按它的 README 填写。";
            item.suggestion = L"在「启动」页的参数模板里使用 {gameDir}、{gameExe} 等占位符，或留空表示不传参数。";
            issues_.push_back(item);
        }

        if (project && context.BuildArguments().empty())
        {
            CheckItem item;
            item.level = CheckLevel::Warning;
            item.title = L"当前没有启动参数";
            item.detail = L"参数模板为空。某些工具确实不需要参数，但多数 CLI 需要 run/play/launch 之类的子命令。";
            item.suggestion = L"如果启动后没有反应，查看项目 README 并在启动页补充参数。";
            issues_.push_back(item);
        }

        if (project && !project->score.playable)
        {
            CheckItem item;
            item.level = CheckLevel::Warning;
            item.title = L"PortWatch 评分尚未达到可游玩";
            item.detail = Fmt(L"当前阶段「%ls」，评分 %.1f。能启动不等于能正常游玩。",
                              project->score.reachedLabel.c_str(), project->score.score);
            item.suggestion = L"优先看项目 README 的已知问题，或换一个已标记为可游玩的项目。";
            issues_.push_back(item);
        }

        if (context.System().gpus.empty())
        {
            CheckItem item;
            item.level = CheckLevel::Warning;
            item.title = L"没有检测到可用显卡";
            item.detail = L"DXGI 枚举为空，游戏可能无法创建交换链。";
            item.suggestion = L"确认显卡驱动已安装，且不是仅用远程桌面/软件渲染。";
            issues_.push_back(item);
        }

        if (issues_.empty())
        {
            CheckItem ok;
            ok.level = CheckLevel::Info;
            ok.title = L"启动链路看起来完整";
            ok.detail = L"项目、运行库、游戏目录和参数都已配置。";
            ok.suggestion = L"如果仍然启动失败，生成支持包并附上项目 README 里的运行要求。";
            issues_.push_back(ok);
        }

        int errors = 0;
        int warnings = 0;
        int infos = 0;
        for (const CheckItem& item : issues_)
        {
            if (item.level == CheckLevel::Error) ++errors;
            else if (item.level == CheckLevel::Warning) ++warnings;
            else ++infos;
            AddIssueCard(item);
        }
        CheckSummary().Text(hstring(Fmt(L"%d 个错误 · %d 个警告 · %d 条提示", errors, warnings, infos)));
        CheckSummary().Foreground(errors > 0 ? ResourceBrush(L"App.DangerBrush") :
                                    warnings > 0 ? ResourceBrush(L"App.WarnBrush") :
                                                   ResourceBrush(L"App.SuccessBrush"));
        CheckStatus().Text(hstring(Fmt(L"检查时间：%ls。修改项目或路径后请重新检查。", NowStamp().c_str())));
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
        auto badgeColumn = ColumnDefinition{};
        badgeColumn.Width(GridLength(0, GridUnitType::Auto));
        header.ColumnDefinitions().Append(badgeColumn);
        auto titleColumn = ColumnDefinition{};
        titleColumn.Width(GridLength(1, GridUnitType::Star));
        header.ColumnDefinitions().Append(titleColumn);

        Border badge;
        badge.Padding(Thickness{7, 1, 7, 2});
        badge.VerticalAlignment(VerticalAlignment::Center);
        badge.Background(card.BorderBrush());
        auto badgeText = TextBlock{};
        badgeText.Text(hstring(LevelLabel(item.level)));
        badgeText.FontSize(11);
        badgeText.FontWeight(FontWeights::SemiBold());
        badgeText.Foreground(ResourceBrush(L"App.WhiteBrush"));
        badge.Child(badgeText);
        header.Children().Append(badge);

        auto title = TextBlock{};
        title.Text(hstring(item.title));
        title.FontWeight(FontWeights::SemiBold());
        title.TextWrapping(TextWrapping::Wrap);
        Grid::SetColumn(title, 1);
        header.Children().Append(title);
        panel.Children().Append(header);

        auto detail = TextBlock{};
        detail.Text(hstring(item.detail));
        detail.FontSize(12);
        detail.TextWrapping(TextWrapping::Wrap);
        detail.IsTextSelectionEnabled(true);
        detail.Foreground(ResourceBrush(L"App.TextSecondaryBrush"));
        panel.Children().Append(detail);

        auto suggestion = TextBlock{};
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
        const PortProject* project = context.SelectedProject();

        std::wstringstream out;
        out << L"VI Port Launcher " << kLauncherVersion << L"\r\n";
        out << L"生成时间：" << NowStamp() << L"\r\n\r\n";

        out << L"【PortWatch 项目】\r\n";
        if (project)
        {
            out << L"名称：" << project->name << L"\r\n";
            out << L"ID：" << project->id << L"\r\n";
            out << L"仓库：" << (project->repo.empty() ? L"无公开仓库" : project->repo) << L"\r\n";
            out << L"状态：" << project->status << L"（" << project->statusDetail << L"）\r\n";
            out << L"评分：" << Fmt(L"%.1f / 100", project->score.score) << L" · " << project->score.reachedLabel << L"\r\n";
            out << L"适配器：" << project->adapter.label << L"\r\n";
        }
        else
        {
            out << L"未选择项目\r\n";
        }
        out << L"参数模板：" << (state.argumentsTemplate.empty() ? L"（空）" : state.argumentsTemplate) << L"\r\n";
        out << L"实际参数：" << (context.BuildArguments().empty() ? L"（空）" : context.BuildArguments()) << L"\r\n";
        out << L"工作目录：" << (state.workingDirectory == L"game" ? L"游戏目录" : L"运行库目录") << L"\r\n\r\n";

        out << L"【系统】\r\n";
        out << L"操作系统：" << (system.osName.empty() ? L"未知" : system.osName);
        if (system.build) out << L"（build " << system.build << L"）";
        out << L"\r\nCPU：" << (system.cpuName.empty() ? L"未知" : system.cpuName);
        out << L"\r\n内存：" << (system.ramBytes ? HumanBytes(system.ramBytes) : L"未知") << L"\r\n";
        if (!system.gpus.empty())
        {
            for (const GpuInfo& gpu : system.gpus)
            {
                out << L"GPU：" << gpu.name << L"（" << HumanBytes(gpu.vramBytes);
                if (gpu.software) out << L"，软件渲染";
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
            if (system.refreshHz) out << L" @ " << system.refreshHz << L" Hz";
            out << L"\r\n";
        }
        out << L"\r\n【路径】\r\n";
        out << L"启动器数据：" << StateDirectory() << L"\r\n";
        out << L"state.json：" << StateFile() << L"\r\n";
        out << L"PortWatch 缓存：" << PortWatchCacheFile() << L"\r\n";
        out << L"启动器日志：" << LauncherLogDirectory() << L"\r\n";
        out << L"游戏目录：" << (state.gameDir.empty() ? L"未设置" : state.gameDir) << L"\r\n";
        out << L"游戏 exe：" << (context.GameExe().empty() ? L"未找到" : context.GameExe()) << L"\r\n\r\n";

        out << L"【运行库】\r\n";
        out << L"路径：" << (runtime.path.empty() ? (state.runtimePath.empty() ? L"未设置" : state.runtimePath) : runtime.path) << L"\r\n";
        out << L"版本标签：" << (runtime.tag.empty() ? L"本地构建" : runtime.tag) << L"\r\n";
        out << L"文件大小：" << (runtime.bytes ? HumanBytes(runtime.bytes) : L"未知") << L"\r\n";
        out << L"SHA-256：" << (runtime.sha256.empty() ? L"未计算" : runtime.sha256) << L"\r\n";
        return out.str();
    }

    std::wstring DiagnosticsPage::BuildChecksReport() const
    {
        std::wstringstream out;
        out << L"VI Port Launcher 启动检查\r\n生成时间：" << NowStamp() << L"\r\n\r\n";
        if (issues_.empty())
        {
            out << L"没有检查项。\r\n";
            return out.str();
        }
        for (const CheckItem& item : issues_)
        {
            out << L"[" << LevelLabel(item.level) << L"] " << item.title << L"\r\n";
            out << item.detail << L"\r\n建议：" << item.suggestion << L"\r\n\r\n";
        }
        return out.str();
    }

    void DiagnosticsPage::OnRefreshChecksClick(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshAll();
    }

    void DiagnosticsPage::OnExportSupportClick(IInspectable const&, RoutedEventArgs const&)
    {
        ExportSupportButton().IsEnabled(false);
        SupportStatus().Text(L"正在收集日志并生成支持包…");
        auto strong = get_strong();
        auto queue = DispatcherQueue();
        std::thread([strong, queue, report = BuildSystemReport(), checks = BuildChecksReport(), this]()
        {
            SupportBundleResult result = BuildSupportBundle(report, checks);
            queue.TryEnqueue([strong, result, this]()
            {
                ExportSupportButton().IsEnabled(true);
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
                    OpenSupportButton().Visibility(Visibility::Collapsed);
                    OpenSupportFolderButton().Visibility(Visibility::Visible);
                }
            });
        }).detach();
    }

    DiagnosticsPage::SupportBundleResult DiagnosticsPage::BuildSupportBundle(std::wstring const& report, std::wstring const& checksReport) const
    {
        SupportBundleResult result;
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
        CopyFileIfExists(PortWatchCacheFile(), JoinPath(folder, L"portwatch.json"));
        CopyRecentLogs(LauncherLogDirectory(), JoinPath(folder, L"launcher-logs"), 10);
        WriteTextFile(JoinPath(folder, L"system-info.txt"), report);
        WriteTextFile(JoinPath(folder, L"checks.txt"), checksReport);
        WriteTextFile(JoinPath(folder, L"README.txt"),
            L"VI Port Launcher 诊断支持包\r\n"
            L"包含：项目/运行库/游戏路径、PortWatch 缓存、state.json、启动检查、系统信息和最近启动器日志。\r\n"
            L"不包含游戏文件或移植项目二进制；可能包含本机路径，发送前请确认。\r\n");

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
            SupportStatus().Text(L"压缩包不存在；请重新生成支持包。");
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
            SupportStatus().Text(L"支持包目录不存在；请重新生成支持包。");
        }
    }
}
