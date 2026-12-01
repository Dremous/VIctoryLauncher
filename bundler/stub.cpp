// Single-file launcher stub.
// The WinUI 3 app and its self-contained Windows App SDK runtime live inside
// this executable as one RCDATA payload. On first launch the payload is
// unpacked to %LOCALAPPDATA%\VictoryLauncher\app\<version>, then the UI process
// is started with VICTORY_LAUNCHER_DIR pointing back at the folder the user
// actually put this exe in (normally the game folder).

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <iterator>
#include <string>
#include <vector>

namespace
{
    constexpr int kPayloadResourceId = 256;
    constexpr wchar_t kAppVersion[] = L"0.1.0";

    std::wstring Join(const std::wstring& a, const std::wstring& b)
    {
        if (a.empty()) return b;
        if (b.empty()) return a;
        std::wstring out = a;
        if (out.back() != L'\\' && out.back() != L'/') out.push_back(L'\\');
        out += b;
        return out;
    }

    std::wstring Parent(const std::wstring& path)
    {
        auto pos = path.find_last_of(L"\\/");
        return pos == std::wstring::npos ? std::wstring{} : path.substr(0, pos);
    }

    std::wstring LocalAppData()
    {
        PWSTR raw = nullptr;
        std::wstring result;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &raw)) && raw)
        {
            result = raw;
            CoTaskMemFree(raw);
        }
        return result;
    }

    bool FileExists(const std::wstring& path)
    {
        return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    bool EnsureDirectory(const std::wstring& path)
    {
        if (path.empty()) return false;
        if (FileExists(path)) return true;
        std::wstring parent = Parent(path);
        if (!parent.empty() && !EnsureDirectory(parent)) return false;
        return CreateDirectoryW(path.c_str(), nullptr) != FALSE || GetLastError() == ERROR_ALREADY_EXISTS;
    }

    std::string ReadResource(int id, DWORD& size)
    {
        HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!resource) return {};
        HGLOBAL loaded = LoadResource(nullptr, resource);
        if (!loaded) return {};
        size = SizeofResource(nullptr, resource);
        const void* data = LockResource(loaded);
        if (!data || size == 0) return {};
        return std::string(static_cast<const char*>(data), size);
    }

    bool WriteFileBytes(const std::wstring& path, const std::string& bytes)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) != FALSE;
        CloseHandle(file);
        return ok && static_cast<size_t>(written) == bytes.size();
    }

    bool RunProcess(const std::wstring& commandLine, const std::wstring& workingDirectory)
    {
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        std::wstring mutableCommand = commandLine;
        if (!CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW, nullptr, workingDirectory.c_str(),
                            &startup, &process))
        {
            return false;
        }
        WaitForSingleObject(process.hProcess, INFINITE);
        DWORD exitCode = 1;
        GetExitCodeProcess(process.hProcess, &exitCode);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return exitCode == 0;
    }

    bool ExtractPayload(const std::wstring& appDirectory, const std::wstring& workDirectory)
    {
        const std::wstring marker = Join(appDirectory, L".payload-" + std::wstring(kAppVersion));
        if (FileExists(marker) && FileExists(Join(appDirectory, L"VictoryLauncher.UI.exe")))
        {
            return true;
        }

        if (!EnsureDirectory(appDirectory) || !EnsureDirectory(workDirectory))
        {
            return false;
        }

        DWORD payloadSize = 0;
        std::string payload = ReadResource(kPayloadResourceId, payloadSize);
        if (payload.empty())
        {
            return false;
        }

        const std::wstring zipPath = Join(workDirectory, L"payload-" + std::wstring(kAppVersion) + L".zip");
        const std::wstring tarPath = L"C:\\Windows\\System32\\tar.exe";
        const std::wstring powershell = L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";

        bool ok = false;
        if (WriteFileBytes(zipPath, payload))
        {
            if (FileExists(tarPath))
            {
                ok = RunProcess(L"\"" + tarPath + L"\" -xf \"" + zipPath + L"\" -C \"" + appDirectory + L"\"",
                                workDirectory);
            }
            else if (FileExists(powershell))
            {
                ok = RunProcess(L"\"" + powershell + L"\" -NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '" +
                                    zipPath + L"' -DestinationPath '" + appDirectory + L"' -Force\"",
                                workDirectory);
            }
            DeleteFileW(zipPath.c_str());
        }

        if (!ok || !FileExists(Join(appDirectory, L"VictoryLauncher.UI.exe")))
        {
            return false;
        }

        HANDLE markerFile = CreateFileW(marker.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (markerFile != INVALID_HANDLE_VALUE) CloseHandle(markerFile);
        return true;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    wchar_t modulePath[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, modulePath, static_cast<DWORD>(std::size(modulePath)));
    const std::wstring launcherDirectory = Parent(modulePath);
    const std::wstring localAppData = LocalAppData();

    if (launcherDirectory.empty() || localAppData.empty())
    {
        MessageBoxW(nullptr, L"无法确定启动器目录或 LOCALAPPDATA。", L"VIctory Launcher", MB_ICONERROR);
        return 1;
    }

    const std::wstring workDirectory = Join(localAppData, L"VictoryLauncher");
    const std::wstring appDirectory = Join(Join(workDirectory, L"app"), kAppVersion);

    if (!ExtractPayload(appDirectory, workDirectory))
    {
        MessageBoxW(nullptr,
                    L"无法解包启动器运行时。\r\n请确认 %LOCALAPPDATA% 可写，且系统的 tar.exe 可用。",
                    L"VIctory Launcher", MB_ICONERROR);
        return 1;
    }

    SetEnvironmentVariableW(L"VICTORY_LAUNCHER_DIR", launcherDirectory.c_str());
    SetEnvironmentVariableW(L"VICTORY_LAUNCHER_APP_DIR", appDirectory.c_str());
    SetCurrentDirectoryW(appDirectory.c_str());

    std::wstring commandLine = L"\"" + Join(appDirectory, L"VictoryLauncher.UI.exe") + L"\"";
    int argumentCount = 0;
    if (LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount))
    {
        for (int i = 1; i < argumentCount; ++i)
        {
            commandLine += L" \"" + std::wstring(arguments[i]) + L"\"";
        }
        LocalFree(arguments);
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        appDirectory.c_str(), &startup, &process))
    {
        MessageBoxW(nullptr, L"无法启动 VIctory Launcher 界面进程。", L"VIctory Launcher", MB_ICONERROR);
        return 1;
    }

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}
