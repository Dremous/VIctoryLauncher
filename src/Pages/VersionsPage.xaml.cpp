#include "pch.h"
#include "Pages/VersionsPage.xaml.h"
#include "VersionsPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/Hash.h"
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
using winrt::Windows::UI::Color;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        std::wstring CleanNotes(std::wstring body)
        {
            body = ReplaceAll(body, L"\r", L"");
            body = ReplaceAll(body, L"###", L"");
            body = ReplaceAll(body, L"##", L"");
            body = Trim(body);
            if (body.size() > 900)
            {
                body = body.substr(0, 900) + L"…";
            }
            return body.empty() ? L"该发布没有附加说明。" : body;
        }

        std::wstring DateOnly(std::wstring_view iso)
        {
            if (iso.size() >= 10)
            {
                return std::wstring(iso.substr(0, 10));
            }
            return std::wstring(iso);
        }

        std::wstring CurrentProcessPath()
        {
            wchar_t buffer[MAX_PATH * 2]{};
            GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
            return buffer;
        }

        bool InstallLauncherFile(const std::wstring& downloaded, const ReleaseInfo& release,
                                 const std::wstring& sha256, std::wstring& error)
        {
            LogInfo(L"InstallLauncherFile: tag=" + release.tag + L", sha256=" + sha256);
            std::wstring target = LauncherExecutable();
            std::wstring current = CurrentProcessPath();
            if (target.empty() || !FileExists(target))
            {
                error = L"找不到顶层的 VictoryLauncher.exe。请从单文件启动器重新打开后再更新。";
                return false;
            }
            if (CompareStringOrdinal(target.c_str(), -1, current.c_str(), -1, TRUE) == CSTR_EQUAL)
            {
                error = L"当前界面正在直接运行目标 exe，无法替换自身。请从单文件 VictoryLauncher.exe 启动。";
                return false;
            }

            std::wstring staged = target + L".new";
            if (!CopyFileW(downloaded.c_str(), staged.c_str(), FALSE))
            {
                error = Fmt(L"无法写入新启动器（%lu）。目标目录可能需要管理员权限。", GetLastError());
                return false;
            }

            std::wstring backups = JoinPath(StateDirectory(), L"backups");
            EnsureDirectory(backups);
            std::wstring oldTag(kLauncherVersion);
            oldTag = ReplaceAll(oldTag, L".", L"-");
            std::wstring stamp = ReplaceAll(NowStamp(), L" ", L"-");
            stamp = ReplaceAll(stamp, L":", L"");
            std::wstring backup = JoinPath(backups, Fmt(L"launcher-%ls-%ls.exe", oldTag.c_str(), stamp.c_str()));
            CopyFileW(target.c_str(), backup.c_str(), FALSE);

            BOOL replaced = ReplaceFileW(target.c_str(), staged.c_str(), nullptr,
                                         REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr);
            if (!replaced)
            {
                DWORD code = GetLastError();
                DeleteFileW(staged.c_str());
                error = Fmt(L"替换 VictoryLauncher.exe 失败（%lu）。请关闭所有启动器窗口、确认目录可写后重试。", code);
                return false;
            }
            LogInfo(L"InstallLauncherFile completed: " + release.tag + L", backup=" + backup);
            return true;
        }
    }

    VersionsPage::VersionsPage()
    {
        InitializeComponent();
    }

    std::wstring VersionsPage::MetaLine(const ReleaseInfo& release) const
    {
        std::wstring text = DateOnly(release.publishedAt);
        if (release.prerelease)
        {
            text += L"  ·  预览版";
        }
        return text;
    }

    int VersionsPage::FindLauncherAsset(const ReleaseInfo& release) const
    {
        for (size_t i = 0; i < release.assets.size(); ++i)
        {
            if (_wcsicmp(release.assets[i].name.c_str(), L"VictoryLauncher.exe") == 0)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void VersionsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        LauncherVersionText().Text(hstring(Fmt(L"当前版本 %ls", kLauncherVersion)));
        if (!checked_ && AppContext::Get().State().autoUpdateCheck)
        {
            auto weak = get_weak();
            if (auto queue = DispatcherQueue())
            {
                queue.TryEnqueue([weak]()
                {
                    if (auto page = weak.get())
                    {
                        if (!page->checked_)
                        {
                            page->OnCheckLauncherClick(nullptr, nullptr);
                        }
                    }
                });
            }
        }
    }

    void VersionsPage::OnCheckLauncherClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (launcherUpdated_)
        {
            if (auto window = MainWindow::Current())
            {
                window->ShowMessage(L"等待重启", L"启动器新版本已经写入。请关闭当前窗口，再重新打开 VictoryLauncher.exe。");
            }
            return;
        }
        checked_ = true;
        LauncherCheckButton().IsEnabled(false);
        LauncherUpdateButton().IsEnabled(false);
        LauncherLatestText().Text(L"检查中…");
        LauncherStatusText().Text(L"正在检查启动器 releases…");
        LauncherStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x73, 0x73, 0x73)));

        auto queue = DispatcherQueue();
        if (!queue)
        {
            queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        }
        auto weak = get_weak();
        bool includePrerelease = AppContext::Get().State().includePrereleases;
        std::thread([weak, queue, includePrerelease]()
        {
            try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) {}
            ReleaseQuery result;
            try
            {
                result = FetchLauncherReleases(includePrerelease);
            }
            catch (winrt::hresult_error const& error)
            {
                LogException(L"FetchLauncherReleases failed", error);
                result.error = L"检查启动器更新时发生异常，请稍后重试。";
            }
            catch (...)
            {
                LogError(L"FetchLauncherReleases failed with unknown exception");
                result.error = L"检查启动器更新时发生异常，请稍后重试。";
            }
            queue.TryEnqueue([weak, result]()
            {
                if (auto page = weak.get())
                {
                    try
                    {
                        page->ApplyLauncherReleases(result);
                    }
                    catch (winrt::hresult_error const& error)
                    {
                        LogException(L"ApplyLauncherReleases failed", error);
                        page->LauncherCheckButton().IsEnabled(true);
                        page->LauncherStatusText().Text(error.message());
                    }
                    catch (...)
                    {
                        LogError(L"ApplyLauncherReleases failed with unknown exception");
                        page->LauncherCheckButton().IsEnabled(true);
                        page->LauncherStatusText().Text(L"读取启动器发布信息失败。");
                    }
                }
            });
        }).detach();
    }

    void VersionsPage::ApplyLauncherReleases(ReleaseQuery const& query)
    {
        LauncherCheckButton().IsEnabled(true);
        if (!query.ok)
        {
            LauncherLatestText().Text(L"检查失败");
            LauncherStatusText().Text(hstring(query.error));
            LauncherStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xCE, 0x21, 0x11)));
            LauncherUpdateButton().IsEnabled(false);
            return;
        }
        launcherReleases_ = query.releases;
        if (launcherReleases_.empty())
        {
            LauncherLatestText().Text(L"没有正式发布");
            LauncherStatusText().Text(L"启动器仓库没有可用的正式发布。");
            LauncherUpdateButton().IsEnabled(false);
            return;
        }

        const ReleaseInfo& latest = launcherReleases_.front();
        launcherAsset_ = FindLauncherAsset(latest);
        if (launcherUpdated_)
        {
            LauncherLatestText().Text(hstring(L"已更新到 " + launcherPendingTag_));
            LauncherStatusText().Text(L"新版本已写入顶层 exe。关闭并重新打开启动器后生效。");
            LauncherStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x1F, 0x88, 0x3D)));
            LauncherUpdateButton().IsEnabled(false);
            LauncherUpdateButton().Content(box_value(hstring(L"等待重启")));
            return;
        }

        bool newer = IsVersionNewer(latest.tag, kLauncherVersion);
        std::wstring status;
        if (!newer)
        {
            status = Fmt(L"启动器已是最新版本（%ls）。", latest.tag.c_str());
        }
        else if (launcherAsset_ < 0)
        {
            status = L"最新 release 没有 VictoryLauncher.exe 资源，暂时无法自动更新。";
        }
        else
        {
            status = Fmt(L"发现新版本：%ls → %ls。", kLauncherVersion, latest.tag.c_str());
            const ReleaseAsset& asset = latest.assets[launcherAsset_];
            status += asset.digest.empty() ? L"  ·  未公布摘要，下载后计算校验值。" : L"  ·  已提供 SHA-256 摘要。";
        }
        LauncherLatestText().Text(hstring(L"最新 " + latest.tag + L"  ·  " + MetaLine(latest)));
        LauncherStatusText().Text(hstring(status));
        LauncherStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(newer ? 0xFF, 0x13, 0x70, 0xF3 : 0xFF, 0x1F, 0x88, 0x3D)));
        LauncherUpdateButton().IsEnabled(newer && launcherAsset_ >= 0);
        LauncherUpdateButton().Content(box_value(hstring(newer ? L"下载并更新" : L"已是最新")));
    }

    void VersionsPage::OnUpdateLauncherClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (launcherReleases_.empty() || launcherAsset_ < 0)
        {
            return;
        }
        LauncherUpdateAsync();
    }

    void VersionsPage::OnOpenReleasesClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/Dremous/VIctoryLauncher/releases");
    }

    void VersionsPage::OnOpenLauncherRepoClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/Dremous/VIctoryLauncher");
    }

    winrt::fire_and_forget VersionsPage::LauncherUpdateAsync()
    {
        auto lifetime = get_strong();
        if (launcherReleases_.empty() || launcherAsset_ < 0)
        {
            co_return;
        }
        ReleaseInfo release = launcherReleases_.front();
        if (launcherAsset_ >= static_cast<int>(release.assets.size()))
        {
            co_return;
        }
        ReleaseAsset asset = release.assets[launcherAsset_];

        StackPanel content;
        content.Spacing(8);
        TextBlock warning;
        warning.Text(L"更新会替换顶层 VictoryLauncher.exe。写入完成后，请关闭当前窗口并重新打开，让新版本重新解包运行时。");
        warning.TextWrapping(TextWrapping::Wrap);
        content.Children().Append(warning);
        TextBlock notes;
        notes.Text(hstring(CleanNotes(release.body)));
        notes.TextWrapping(TextWrapping::Wrap);
        ScrollViewer scroll;
        scroll.Content(notes);
        scroll.MaxHeight(220);
        content.Children().Append(scroll);

        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"更新启动器到 " + release.tag)));
        dialog.Content(content);
        dialog.PrimaryButtonText(L"下载并更新");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Primary);
        ContentDialogResult result = ContentDialogResult::None;
        try
        {
            result = co_await dialog.ShowAsync();
        }
        catch (winrt::hresult_error const& error)
        {
            LogException(L"Launcher update confirmation dialog failed", error);
            co_return;
        }
        catch (...)
        {
            LogError(L"Launcher update confirmation dialog failed with unknown exception");
            co_return;
        }
        if (result != ContentDialogResult::Primary)
        {
            co_return;
        }

        LauncherProgress().Visibility(Visibility::Visible);
        LauncherProgress().Value(0);
        LauncherProgressText().Visibility(Visibility::Visible);
        LauncherProgressText().Text(L"准备下载…");
        LauncherCheckButton().IsEnabled(false);
        LauncherUpdateButton().IsEnabled(false);

        auto strong = get_strong();
        auto queue = DispatcherQueue();
        if (!queue)
        {
            queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        }
        std::wstring temp = JoinPath(StateDirectory(), Fmt(L"download\\launcher-%ls.exe", release.tag.c_str()));
        auto cancel = std::make_shared<std::atomic<bool>>(false);
        DownloadProgress progress = [queue, strong, logged = 0](int percent, uint64_t received, uint64_t total) mutable
        {
            if (percent >= logged + 10 || percent == 100)
            {
                logged = percent;
            }
            queue.TryEnqueue([strong, percent, received, total]()
            {
                auto self = strong;
                self->LauncherProgress().Value(percent);
                std::wstring text = Fmt(L"下载中 %d%%  ·  %ls / %ls", percent,
                                        HumanBytes(received).c_str(),
                                        total ? HumanBytes(total).c_str() : L"未知大小");
                self->LauncherProgressText().Text(hstring(text));
            });
        };

        std::thread([strong, queue, release, asset, temp, progress, cancel]()
        {
            try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) {}
            std::wstring error;
            std::wstring sha;
            bool ok = false;
            try
            {
                ok = DownloadReleaseAsset(asset, temp, progress, *cancel, error, sha);
                if (ok)
                {
                    ok = InstallLauncherFile(temp, release, sha, error);
                }
                DeleteFileW(temp.c_str());
            }
            catch (winrt::hresult_error const& exception)
            {
                LogException(L"Launcher download/install thread failed", exception);
                ok = false;
                error = L"更新启动器时发生异常，旧版本未被替换。";
                DeleteFileW(temp.c_str());
            }
            catch (...)
            {
                LogError(L"Launcher download/install thread failed with unknown exception");
                ok = false;
                error = L"更新启动器时发生异常，旧版本未被替换。";
                DeleteFileW(temp.c_str());
            }
            queue.TryEnqueue([strong, ok, error, release, sha]()
            {
                auto self = strong;
                self->LauncherProgress().Visibility(Visibility::Collapsed);
                self->LauncherProgressText().Visibility(Visibility::Collapsed);
                self->LauncherCheckButton().IsEnabled(true);
                if (ok)
                {
                    self->launcherUpdated_ = true;
                    self->launcherPendingTag_ = release.tag;
                    self->LauncherVersionText().Text(hstring(Fmt(L"运行中 %ls · 已更新到 %ls（重启生效）",
                                                                kLauncherVersion, release.tag.c_str())));
                    self->LauncherLatestText().Text(hstring(L"已下载 " + release.tag));
                    self->LauncherStatusText().Text(hstring(L"新版本已写入顶层 exe  ·  SHA-256 " + ShortHash(sha)));
                    self->LauncherStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x1F, 0x88, 0x3D)));
                    self->LauncherUpdateButton().IsEnabled(false);
                    self->LauncherUpdateButton().Content(box_value(hstring(L"等待重启")));
                    if (auto window = MainWindow::Current())
                    {
                        window->ShowMessage(L"启动器更新完成",
                            L"已替换顶层 VictoryLauncher.exe。请关闭当前窗口，再重新打开启动器。旧版本备份在 VictoryLauncher.runtime\\data\\backups。");
                    }
                }
                else
                {
                    self->LauncherUpdateButton().IsEnabled(true);
                    self->LauncherStatusText().Text(hstring(L"更新失败：" + error));
                    self->LauncherStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xCE, 0x21, 0x11)));
                    if (auto window = MainWindow::Current())
                    {
                        window->ShowMessage(L"启动器更新失败", error);
                    }
                }
            });
        }).detach();
    }
}
