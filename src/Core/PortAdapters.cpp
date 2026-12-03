#include "pch.h"
#include "Core/PortAdapters.h"
#include "Core/Util.h"

namespace VictoryLauncher::Core
{
    namespace
    {
        bool Contains(const std::vector<std::wstring>& values, const std::wstring& needle)
        {
            for (const auto& value : values)
            {
                if (_wcsicmp(value.c_str(), needle.c_str()) == 0)
                {
                    return true;
                }
            }
            return false;
        }

        bool IsVictoryFamily(const std::wstring& projectId, const std::vector<std::wstring>& basedOn)
        {
            if (Contains(basedOn, L"marvis") || Contains(basedOn, L"victory-gta6"))
            {
                return true;
            }
            return projectId == L"marvis" || projectId == L"victory-gta6" ||
                   projectId == L"victory-nvidia" || projectId == L"dexnom" ||
                   projectId == L"vitoriabr" || projectId == L"zettrox" ||
                   projectId == L"avatarmanz" || projectId == L"belobug";
        }
    }

    PortAdapterInfo AdapterForProject(const std::wstring& projectId,
                                      const std::vector<std::wstring>& basedOn)
    {
        PortAdapterInfo adapter;
        if (projectId == L"kelvaroq")
        {
            adapter.id = L"kelvaroq";
            adapter.label = L"Kelvaroq 原生启动器";
            adapter.exeNames = {L"Kelvaroq.exe", L"kelvaroq.exe"};
            adapter.argumentsTemplate = L"play \"{gameDir}\"";
            adapter.note = L"Kelvaroq 自带桌面工作区；这里的命令走它的命令行入口。首次启动会编译管线。";
            adapter.known = true;
            return adapter;
        }
        if (projectId == L"xcl")
        {
            adapter.id = L"xcl";
            adapter.label = L"XCL CLI";
            adapter.exeNames = {L"xcl.exe"};
            adapter.argumentsTemplate = L"run \"{gameDir}\"";
            adapter.note = L"XCL 需要自行构建；把 xcl.exe 指向已解包的 Xbox Series 游戏目录。";
            adapter.known = true;
            return adapter;
        }
        if (projectId == L"percyscarlett")
        {
            adapter.id = L"percyscarlett";
            adapter.label = L"PercyScarlett CLI";
            adapter.exeNames = {L"percyscarlett.exe"};
            adapter.argumentsTemplate = L"launch \"{gameExe}\"";
            adapter.note = L"PercyScarlett 需要 release 运行时；launch 会直接启动目标 exe。";
            adapter.known = true;
            return adapter;
        }
        if (IsVictoryFamily(projectId, basedOn))
        {
            adapter.id = L"victory";
            adapter.label = L"VIctory 兼容运行时";
            adapter.exeNames = {L"victory.exe"};
            adapter.argumentsTemplate = L"play \"{gameExe}\"";
            adapter.note = L"只使用通用的 play 命令，不注入 VIctory-NVIDIA 的画面/F1 参数；具体开关由各分支自己决定。";
            adapter.known = true;
            return adapter;
        }

        adapter.id = L"custom";
        adapter.label = L"自定义命令";
        adapter.argumentsTemplate.clear();
        adapter.note = L"该项目没有内置适配器。选择它自己的运行库后，在这里填写参数模板即可启动。";
        return adapter;
    }

    std::wstring ExpandPortArguments(std::wstring argumentsTemplate,
                                     const std::wstring& gameDirectory,
                                     const std::wstring& gameExecutable,
                                     const std::wstring& projectId,
                                     const std::wstring& projectName)
    {
        argumentsTemplate = ReplaceAll(argumentsTemplate, L"{gameDir}", gameDirectory);
        argumentsTemplate = ReplaceAll(argumentsTemplate, L"{gameExe}", gameExecutable);
        argumentsTemplate = ReplaceAll(argumentsTemplate, L"{gameName}", FileName(gameExecutable));
        argumentsTemplate = ReplaceAll(argumentsTemplate, L"{projectId}", projectId);
        argumentsTemplate = ReplaceAll(argumentsTemplate, L"{projectName}", projectName);
        return Trim(argumentsTemplate);
    }
}
