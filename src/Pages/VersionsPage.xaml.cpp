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

        bool InstallRuntimeFile(const std::wstring& downloaded, const ReleaseInfo& release,
                                const std::wstring& sha256, std::wstring& error)
        {
            LogInfo(L"InstallRuntimeFile: tag=" + release.tag + L", sha256=" + sha256);
            auto& context = AppContext::Get();
            if (IsProcessRunning(L"victory.exe"))
            {
                error = L"victory.exe 正在运行，请先关闭游戏。";
                LogWarn(L"InstallRuntimeFile refused: victory.exe is running");
                return false;
            }

            std::wstring target = context.State().runtimePath;
            if (!target.empty())
            {
                target = JoinPath(ParentDirectory(target), L"victory.exe");
            }
            else
            {
                target = JoinPath(RuntimeInstallDirectory(), L"victory.exe");
            }
            std::wstring targetDir = ParentDirectory(target);
            LogInfo(L"InstallRuntimeFile target: " + target);
            if (!EnsureDirectory(targetDir))
            {
                error = L"无法创建运行库目录：" + targetDir;
                LogError(L"InstallRuntimeFile: " + error);
                return false;
            }

            std::wstring staged = target + L".new";
            if (!CopyFileW(downloaded.c_str(), staged.c_str(), FALSE))
            {
                error = Fmt(L"无法写入新版本（%lu）。目标目录可能需要管理员权限。", GetLastError());
                LogError(L"InstallRuntimeFile: " + error);
                return false;
            }

            std::wstring backups = JoinPath(StateDirectory(), L"backups");
            EnsureDirectory(backups);
            std::wstring oldTag = context.State().installedTag.empty() ? L"unknown" : context.State().installedTag;
            oldTag = ReplaceAll(oldTag, L"v", L"");
            oldTag = ReplaceAll(oldTag, L".", L"-");
            std::wstring stamp = ReplaceAll(NowStamp(), L" ", L"-");
            stamp = ReplaceAll(stamp, L":", L"");
            std::wstring backup = JoinPath(backups, Fmt(L"victory-%ls-%ls.exe", oldTag.c_str(), stamp.c_str()));
            if (FileExists(target))
            {
                CopyFileW(target.c_str(), backup.c_str(), FALSE);
            }

            BOOL replaced = FALSE;
            if (FileExists(target))
            {
                replaced = ReplaceFileW(target.c_str(), staged.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr);
                if (!replaced)
                {
                    DWORD code = GetLastError();
                    DeleteFileW(staged.c_str());
                    error = Fmt(L"替换 victory.exe 失败（%lu）。请确认游戏未运行，且目录可写。", code);
                    LogError(L"InstallRuntimeFile ReplaceFile failed: " + error);
                    return false;
                }
            }
            else
            {
                replaced = MoveFileExW(staged.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
                if (!replaced)
                {
                    DWORD code = GetLastError();
                    DeleteFileW(staged.c_str());
                    error = Fmt(L"写入 victory.exe 失败（%lu）。", code);
                    LogError(L"InstallRuntimeFile MoveFile failed: " + error);
                    return false;
                }
            }

            context.State().runtimePath = target;
            context.State().installedTag = release.tag;
            context.State().installedSha256 = sha256;
            context.State().installedAt = NowStamp();
            context.Save();
            context.RefreshRuntime();
            LogInfo(L"InstallRuntimeFile completed: " + release.tag);
            return true;
        }
    }

    VersionsPage::VersionsPage()
    {
        InitializeComponent();
    }

    std::wstring VersionsPage::MetaLine(const ReleaseInfo& release) const
    {
        int index = FindExeAsset(release);
        std::wstring text = DateOnly(release.publishedAt);
        if (index >= 0 && release.assets[index].size > 0)
        {
            text += L"  ·  " + HumanBytes(release.assets[index].size);
        }
        if (release.prerelease)
        {
            text += L"  ·  预览版";
        }
        return text;
    }

    int VersionsPage::FindExeAsset(const ReleaseInfo& release) const
    {
        for (size_t i = 0; i < release.assets.size(); ++i)
        {
            if (EndsWithInsensitive(release.assets[i].name, L".exe"))
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void VersionsPage::RefreshLocal()
    {
        auto& context = AppContext::Get();
        const RuntimeInfo& runtime = context.Runtime();
        if (!runtime.found)
        {
            LocalTagText().Text(L"未安装");
            LocalMetaText().Text(L"选择上游 releases 里的 victory.exe，或直接下载最新版本。");
            LocalPathText().Text(L"");
            return;
        }
        LocalTagText().Text(hstring(runtime.tag.empty() ? L"本地构建" : runtime.tag));
        std::wstring meta = Fmt(L"%ls  ·  %ls", runtime.buildTime.empty() ? L"构建时间未知" : runtime.buildTime.c_str(), HumanBytes(runtime.bytes).c_str());
        if (!runtime.sha256.empty())
        {
            meta += L"  ·  SHA-256 " + ShortHash(runtime.sha256);
        }
        LocalMetaText().Text(hstring(meta));
        LocalPathText().Text(hstring(runtime.path));
    }

    void VersionsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshLocal();
        if (!checked_ && AppContext::Get().State().autoUpdateCheck)
        {
            // Do not start network work inside Loaded. Let the page finish
            // arranging and the window become active first.
            auto weak = get_weak();
            if (auto queue = DispatcherQueue())
            {
                queue.TryEnqueue([weak]()
                {
                    if (auto page = weak.get())
                    {
                        if (!page->checked_)
                        {
                            page->CheckUpdates();
                        }
                    }
                });
            }
        }
    }

    void VersionsPage::CheckUpdates()
    {
        LogInfo(L"CheckUpdates: start, includePrerelease=" +
                std::to_wstring(AppContext::Get().State().includePrereleases ? 1 : 0));
        checked_ = true;
        CheckButton().IsEnabled(false);
        LatestStatusText().Text(L"正在检查上游 releases…");
        LatestStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x73, 0x73, 0x73)));

        auto queue = DispatcherQueue();
        if (!queue)
        {
            queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        }
        auto weak = get_weak();
        bool includePrerelease = AppContext::Get().State().includePrereleases;
        std::thread([weak, queue, includePrerelease]()
        {
            // FetchReleases uses Windows.Data.Json; WinRT needs an initialized
            // apartment on this worker thread or the process can die here.
            try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) {}
            ReleaseQuery result;
            try
            {
                result = FetchReleases(includePrerelease);
            }
            catch (winrt::hresult_error const& error)
            {
                LogException(L"FetchReleases failed", error);
                result.error = L"检查更新时发生异常，请稍后重试。";
            }
            catch (...)
            {
                LogError(L"FetchReleases failed with unknown exception");
                result.error = L"检查更新时发生异常，请稍后重试。";
            }
            LogInfo(L"CheckUpdates: ok=" + std::to_wstring(result.ok ? 1 : 0) +
                    L", releases=" + std::to_wstring(result.releases.size()) +
                    L", error=" + result.error);
            queue.TryEnqueue([weak, result]()
            {
                if (auto page = weak.get())
                {
                    try
                    {
                        page->ApplyReleases(result);
                    }
                    catch (winrt::hresult_error const& error)
                    {
                        LogException(L"ApplyReleases failed", error);
                        page->LatestStatusText().Text(error.message());
                    }
                    catch (...)
                    {
                        LogError(L"ApplyReleases failed with unknown exception");
                        page->LatestStatusText().Text(L"读取发布信息失败。");
                    }
                }
            });
        }).detach();
    }

    void VersionsPage::ApplyReleases(ReleaseQuery const& query)
    {
        CheckButton().IsEnabled(true);
        LogInfo(L"ApplyReleases: ok=" + std::to_wstring(query.ok ? 1 : 0) +
                L", count=" + std::to_wstring(query.releases.size()) + L", error=" + query.error);
        if (!query.ok)
        {
            LatestStatusText().Text(hstring(query.error));
            LatestStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xCE, 0x21, 0x11)));
            LatestUpdateButton().IsEnabled(false);
            return;
        }
        releases_ = query.releases;
        if (releases_.empty())
        {
            LatestStatusText().Text(L"上游没有可用的正式发布（可能需要开启预览版通道）。");
            LatestUpdateButton().IsEnabled(false);
            return;
        }

        const ReleaseInfo& latest = releases_.front();
        latestAsset_ = FindExeAsset(latest);
        LatestTagText().Text(hstring(latest.tag));
        LatestDateText().Text(hstring(MetaLine(latest)));
        LatestNotesText().Text(hstring(CleanNotes(latest.body)));

        const RuntimeInfo& runtime = AppContext::Get().Runtime();
        bool newer = IsVersionNewer(latest.tag, runtime.tag);
        std::wstring status;
        if (!runtime.found)
        {
            status = latestAsset_ >= 0 ? L"尚未安装运行库，可以直接下载。" : L"该 release 没有 victory.exe 资源。";
        }
        else if (newer)
        {
            status = Fmt(L"可更新：%ls → %ls", runtime.tag.empty() ? L"本地构建" : runtime.tag.c_str(), latest.tag.c_str());
        }
        else if (CompareVersionTags(latest.tag, runtime.tag) == 0)
        {
            status = L"已是最新版本。";
        }
        else
        {
            status = L"本机版本比最新 release 还新（本地构建或预览版）。";
        }
        if (latestAsset_ >= 0)
        {
            const ReleaseAsset& asset = latest.assets[latestAsset_];
            status += asset.digest.empty() ? L"  ·  未公布摘要，将在下载后计算校验值。" : L"  ·  已提供 SHA-256 摘要。";
        }
        LatestStatusText().Text(hstring(status));
        LatestStatusText().Foreground(SolidColorBrush(newer ? ColorHelper::FromArgb(0xFF, 0x13, 0x70, 0xF3) : ColorHelper::FromArgb(0xFF, 0x1F, 0x88, 0x3D)));
        LatestUpdateButton().IsEnabled(newer && latestAsset_ >= 0 && !IsProcessRunning(L"victory.exe"));
        LatestUpdateButton().Content(box_value(hstring(newer ? L"更新到 " + latest.tag : L"已是最新")));

        PopulateOlderRows();
    }

    void VersionsPage::PopulateOlderRows()
    {
        std::array<Border, 3> rows{OlderRow1(), OlderRow2(), OlderRow3()};
        std::array<TextBlock, 3> tags{Older1Tag(), Older2Tag(), Older3Tag()};
        std::array<TextBlock, 3> metas{Older1Meta(), Older2Meta(), Older3Meta()};
        std::array<Button, 3> buttons{Older1Button(), Older2Button(), Older3Button()};

        int shown = 0;
        for (int i = 0; i < 3; ++i)
        {
            int releaseIndex = i + 1;
            if (releaseIndex >= static_cast<int>(releases_.size()))
            {
                rows[i].Visibility(Visibility::Collapsed);
                continue;
            }
            const ReleaseInfo& release = releases_[releaseIndex];
            tags[i].Text(hstring(release.tag));
            metas[i].Text(hstring(MetaLine(release)));
            buttons[i].IsEnabled(FindExeAsset(release) >= 0);
            rows[i].Visibility(Visibility::Visible);
            ++shown;
        }
        OlderEmptyText().Visibility(shown == 0 ? Visibility::Visible : Visibility::Collapsed);
    }

    void VersionsPage::OnRefreshLocalClick(IInspectable const&, RoutedEventArgs const&)
    {
        AppContext::Get().RefreshRuntime();
        RefreshLocal();
        UpdateLeftPanel();
    }

    void VersionsPage::OnOpenRuntimeFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring path = AppContext::Get().Runtime().path;
        if (path.empty())
        {
            path = RuntimeInstallDirectory();
            EnsureDirectory(path);
        }
        else
        {
            path = ParentDirectory(path);
        }
        OpenFolder(path);
    }

    void VersionsPage::OnOpenReleasesClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/trustno1-coder/VIctory-NVIDIA/releases");
    }

    void VersionsPage::OnCheckClick(IInspectable const&, RoutedEventArgs const&)
    {
        CheckUpdates();
    }

    void VersionsPage::OnPickRuntimeClick(IInspectable const&, RoutedEventArgs const&)
    {
        PickRuntimeAsync();
    }

    void VersionsPage::OnUpdateLatestClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (releases_.empty() || latestAsset_ < 0)
        {
            return;
        }
        UpdateToAsync(0, latestAsset_);
    }

    void VersionsPage::OnOlder1Click(IInspectable const&, RoutedEventArgs const&)
    {
        if (releases_.size() > 1)
        {
            UpdateToAsync(1, FindExeAsset(releases_[1]));
        }
    }

    void VersionsPage::OnOlder2Click(IInspectable const&, RoutedEventArgs const&)
    {
        if (releases_.size() > 2)
        {
            UpdateToAsync(2, FindExeAsset(releases_[2]));
        }
    }

    void VersionsPage::OnOlder3Click(IInspectable const&, RoutedEventArgs const&)
    {
        if (releases_.size() > 3)
        {
            UpdateToAsync(3, FindExeAsset(releases_[3]));
        }
    }

    void VersionsPage::UpdateLeftPanel()
    {
        auto window = MainWindow::Current();
        if (window)
        {
            window->UpdateLeftPanel();
        }
    }

    winrt::fire_and_forget VersionsPage::PickRuntimeAsync()
    {
        auto lifetime = get_strong();
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        picker.SuggestedStartLocation(winrt::Windows::Storage::Pickers::PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L".exe");
        picker.as<IInitializeWithWindow>()->Initialize(MainWindow::Current()->Handle());
        auto file = co_await picker.PickSingleFileAsync();
        if (!file)
        {
            co_return;
        }
        AppContext::Get().SetRuntimePath(std::wstring(file.Path()));
        RefreshLocal();
        UpdateLeftPanel();
    }

    winrt::fire_and_forget VersionsPage::UpdateToAsync(int releaseIndex, int assetIndex)
    {
        auto lifetime = get_strong();
        if (releaseIndex < 0 || releaseIndex >= static_cast<int>(releases_.size()))
        {
            co_return;
        }
        ReleaseInfo release = releases_[releaseIndex];
        if (assetIndex < 0 || assetIndex >= static_cast<int>(release.assets.size()))
        {
            co_return;
        }
        ReleaseAsset asset = release.assets[assetIndex];
        LogInfo(L"UpdateToAsync: tag=" + release.tag + L", asset=" + asset.name +
                L", size=" + std::to_wstring(asset.size) + L", digest=" + asset.digest);

        TextBlock notes;
        notes.Text(hstring(CleanNotes(release.body)));
        notes.TextWrapping(TextWrapping::Wrap);
        ScrollViewer scroll;
        scroll.Content(notes);
        scroll.MaxHeight(320);

        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"更新到 " + release.tag)));
        dialog.Content(scroll);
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
            LogException(L"Update confirmation dialog failed", error);
            co_return;
        }
        catch (...)
        {
            LogError(L"Update confirmation dialog failed with unknown exception");
            co_return;
        }
        LogInfo(L"UpdateToAsync: dialog result=" + std::to_wstring(static_cast<int>(result)));
        if (result != ContentDialogResult::Primary)
        {
            co_return;
        }
        if (IsProcessRunning(L"victory.exe") || AppContext::Get().IsGameRunning())
        {
            MainWindow::Current()->ShowMessage(L"游戏正在运行", L"请先关闭游戏与 victory.exe，再执行更新。");
            co_return;
        }

        UpdateProgress().Visibility(Visibility::Visible);
        UpdateProgress().Value(0);
        UpdateProgressText().Visibility(Visibility::Visible);
        UpdateProgressText().Text(L"准备下载…");
        LatestUpdateButton().IsEnabled(false);
        CheckButton().IsEnabled(false);

        auto strong = get_strong();
        auto queue = DispatcherQueue();
        std::wstring temp = JoinPath(GetEnv(L"TEMP"), Fmt(L"VictoryLauncher\\victory-%ls.exe", release.tag.c_str()));
        DownloadProgress progress = [queue, strong, logged = 0](int percent, uint64_t received, uint64_t total) mutable
        {
            if (percent >= logged + 10 || percent == 100)
            {
                LogInfo(Fmt(L"Download progress %d%% (%llu / %llu)", percent,
                            static_cast<unsigned long long>(received),
                            static_cast<unsigned long long>(total)));
                logged = percent;
            }
            queue.TryEnqueue([strong, percent, received, total]()
            {
                auto self = strong;
                self->UpdateProgress().Value(percent);
                std::wstring text = Fmt(L"下载中 %d%%  ·  %ls / %ls", percent,
                                        HumanBytes(received).c_str(),
                                        total ? HumanBytes(total).c_str() : L"未知大小");
                self->UpdateProgressText().Text(hstring(text));
            });
        };

        auto& cancel = cancel_;
        std::thread([this, strong, queue, release, asset, temp, progress, &cancel]()
        {
            // InstallRuntimeFile saves JSON state, so this worker also needs a
            // WinRT apartment.
            try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) {}
            std::wstring error;
            std::wstring sha;
            bool ok = false;
            LogInfo(L"Download thread started: " + asset.downloadUrl + L" -> " + temp);
            try
            {
                ok = DownloadReleaseAsset(asset, temp, progress, cancel, error, sha);
                LogInfo(L"Download finished: ok=" + std::to_wstring(ok ? 1 : 0) +
                        L", sha256=" + sha + L", error=" + error);
                if (ok)
                {
                    ok = InstallRuntimeFile(temp, release, sha, error);
                    DeleteFileW(temp.c_str());
                }
            }
            catch (winrt::hresult_error const& exception)
            {
                LogException(L"Download/install thread failed", exception);
                ok = false;
                error = L"更新过程中发生异常，旧版本未被替换。";
            }
            catch (...)
            {
                LogError(L"Download/install thread failed with unknown exception");
                ok = false;
                error = L"更新过程中发生异常，旧版本未被替换。";
            }
            if (!ok)
            {
                LogError(L"Update failed: " + error);
            }
            queue.TryEnqueue([strong, ok, error, release, sha]()
            {
                auto self = strong;
                self->UpdateProgress().Visibility(Visibility::Collapsed);
                self->UpdateProgressText().Visibility(Visibility::Collapsed);
                self->LatestUpdateButton().IsEnabled(true);
                self->CheckButton().IsEnabled(true);
                if (ok)
                {
                    self->checked_ = false;
                    self->RefreshLocal();
                    self->UpdateLeftPanel();
                    self->LatestStatusText().Text(hstring(L"已更新到 " + release.tag + L"  ·  SHA-256 " + ShortHash(sha)));
                    self->LatestStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x1F, 0x88, 0x3D)));
                    MainWindow::Current()->ShowMessage(L"更新完成", L"已替换 victory.exe。旧版本备份在 %LOCALAPPDATA%\\VictoryLauncher\\backups。");
                }
                else
                {
                    self->LatestStatusText().Text(hstring(L"更新失败：" + error));
                    self->LatestStatusText().Foreground(SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xCE, 0x21, 0x11)));
                    MainWindow::Current()->ShowMessage(L"更新失败", error);
                }
            });
        }).detach();
    }
}