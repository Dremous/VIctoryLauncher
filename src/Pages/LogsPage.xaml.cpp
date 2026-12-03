#include "pch.h"
#include "Pages/LogsPage.xaml.h"
#include "LogsPage.g.cpp"

#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/AppContext.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        struct LogEntry
        {
            std::wstring path;
            std::wstring name;
            uint64_t size = 0;
            FILETIME modified{};
        };
    }

    LogsPage::LogsPage()
    {
        InitializeComponent();
    }

    void LogsPage::Reload()
    {
        loading_ = true;
        LogList().Items().Clear();
        paths_.clear();
        currentPath_.clear();

        std::wstring gameDir = AppContext::Get().State().gameDir;
        std::wstring directory = gameDir.empty() ? std::wstring{} : JoinPath(gameDir, L"logs");
        std::vector<LogEntry> entries;
        auto scan = [&entries](const std::wstring& folder, const std::wstring& prefix)
        {
            WIN32_FIND_DATAW data{};
            HANDLE find = FindFirstFileW(JoinPath(folder, L"*.log").c_str(), &data);
            if (find == INVALID_HANDLE_VALUE)
            {
                return;
            }
            do
            {
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                {
                    continue;
                }
                LogEntry entry;
                entry.name = prefix + data.cFileName;
                entry.path = JoinPath(folder, data.cFileName);
                entry.size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
                entry.modified = data.ftLastWriteTime;
                entries.push_back(entry);
            } while (FindNextFileW(find, &data));
            FindClose(find);
        };
        if (!directory.empty())
        {
            scan(directory, L"");
        }
        scan(LauncherLogDirectory(), L"[启动器] ");
        std::sort(entries.begin(), entries.end(), [](const LogEntry& a, const LogEntry& b)
        {
            return CompareFileTime(&a.modified, &b.modified) > 0;
        });

        for (const auto& entry : entries)
        {
            LogList().Items().Append(box_value(hstring(entry.name)));
            paths_.push_back(entry.path);
        }
        EmptyText().Visibility(entries.empty() ? Visibility::Visible : Visibility::Collapsed);
        if (!entries.empty())
        {
            LogList().SelectedIndex(0);
            loading_ = false;
            LoadLog(0);
        }
        else
        {
            loading_ = false;
            LogTitleText().Text(L"还没有日志");
            LogPathText().Text(hstring(directory.empty() ? L"未选择游戏目录" : directory));
            LogText().Text(L"启动一次游戏，或打开启动器后，这里会出现对应的日志。");
        }
    }

    void LogsPage::LoadLog(int index)
    {
        if (index < 0 || index >= static_cast<int>(paths_.size()))
        {
            return;
        }
        std::wstring path = paths_[index];
        currentPath_ = path;

        WIN32_FILE_ATTRIBUTE_DATA attributes{};
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes);
        uint64_t size = (static_cast<uint64_t>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;
        SYSTEMTIME systemTime{};
        FileTimeToSystemTime(&attributes.ftLastWriteTime, &systemTime);

        LogTitleText().Text(hstring(FileName(path)));
        LogPathText().Text(hstring(Fmt(L"%ls  ·  %ls  ·  %04u-%02u-%02u %02u:%02u", path.c_str(),
                                       HumanBytes(size).c_str(), systemTime.wYear, systemTime.wMonth, systemTime.wDay,
                                       systemTime.wHour, systemTime.wMinute)));

        constexpr uint64_t kTail = 256 * 1024;
        std::ifstream stream{std::filesystem::path(path), std::ios::binary};
        if (!stream)
        {
            LogText().Text(L"无法读取这份日志。");
            return;
        }
        uint64_t start = size > kTail ? size - kTail : 0;
        stream.seekg(static_cast<std::streamoff>(start), std::ios::beg);
        std::istreambuf_iterator<char> bytesBegin(stream);
        std::istreambuf_iterator<char> bytesEnd;
        std::string bytes(bytesBegin, bytesEnd);
        std::wstring text = WideFromUtf8(bytes);
        if (start > 0)
        {
            text = L"… 只显示最后 256 KB …\r\n\r\n" + text;
        }
        LogText().Text(hstring(text));
        LogText().Select(static_cast<int>(text.size()), 0);
    }

    void LogsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void LogsPage::OnRefreshClick(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void LogsPage::OnOpenFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring gameDir = AppContext::Get().State().gameDir;
        std::wstring directory = gameDir.empty() ? std::wstring{} : JoinPath(gameDir, L"logs");
        EnsureDirectory(directory);
        OpenFolder(directory);
    }

    void LogsPage::OnOpenLauncherFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        EnsureDirectory(LauncherLogDirectory());
        OpenFolder(LauncherLogDirectory());
    }

    void LogsPage::OnLogSelectionChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        LoadLog(LogList().SelectedIndex());
    }

    void LogsPage::OnCopyPathClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (currentPath_.empty())
        {
            return;
        }
        winrt::Windows::ApplicationModel::DataTransfer::DataPackage package;
        package.SetText(hstring(currentPath_));
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::Flush();
        LogPathText().Text(hstring(L"已复制：" + currentPath_));
    }

    void LogsPage::OnOpenFileClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (!currentPath_.empty())
        {
            OpenUrl(currentPath_);
        }
    }
}