# VIctory Launcher

面向 [PortWatch VI](https://portwatch-vi.xyz) 移植项目的 Rust + 原生 Win32 启动器，单文件、便携、无安装。

v0.8.3 起只保留 VIctory 及其分支项目，项目页不再显示 XCL、PercyScarlett、Xbox 模拟器等非 VIctory 系项目；运行库统一使用 `victory.exe`，不再提供目录选择，所有数据、日志和游戏目录都在 exe 所在文件夹内。

## 功能

- **项目库**：拉取 `4lwayz/portwatch-vi` 的 `data/tracker.json`，只展示 VIctory 系项目及其分支，显示评分、GPU、仓库状态、摘要和证据链接。
- **可游玩度**：按 PortWatch 的评分模型计算 0–100 分，50 分为 Playable 门槛。达到可游玩后，继续按剧情、画面、帧率、稳定性加权。
- **通用启动**：统一使用 `victory.exe` 和 `play "{gameExe}"`；支持 `{gameDir}`、`{gameExe}`、`{gameName}`、`{projectId}`、`{projectName}` 占位符和附加参数。
- **启动检查**：运行库、游戏目录、游戏本体、显卡、内存、系统版本逐项检查；不再检查 F1 设置、着色器缓存或安全模式。
- **诊断与支持包**：导出 `state.json`、`portwatch.json`、启动器日志、系统信息和检查报告。
- **启动器自更新**：只维护启动器自身版本，不再检查或替换 `victory.exe`。
- **便携**：所有目录都在 exe 所在文件夹：状态和日志在 `VictoryLauncher.runtime`，游戏在 `games\<项目ID>`；不写 AppData 和注册表，也不需要手动指定路径。

## 数据来源

依次尝试：

1. `https://cdn.jsdelivr.net/gh/4lwayz/portwatch-vi@main/data/tracker.json`
2. `https://raw.githubusercontent.com/4lwayz/portwatch-vi/main/data/tracker.json`
3. 本地缓存 `VictoryLauncher.runtime/data/portwatch.json`
4. 内置离线快照

站点自身的 `/data/tracker.json` 受 Cloudflare 保护，不作为客户端数据源。

## 内置适配器

| 项目 | 运行库 | 参数模板 |
| --- | --- | --- |
| VIctory 及分支 | `victory.exe` | `play "{gameExe}"` |

VIctory 系包括 `marvis`、`victory-gta6`、`victory-nvidia`、`dexnom`、`vitoriabr`、`zettrox`、`avatarmanz`、`belobug`，以及 `basedOn` 指向这些项目的分支（`kelvaroq`、`cgbj`、`darkworldhm`、`suri`、`omonkey` 等）。只使用通用 `play` 命令，不注入任何 NVIDIA 专属开关。

## 项目状态

项目卡片会标明：

- `公开`：仓库可访问，可查看证据和源码；
- `已下架`：PortWatch 标记 `nuked`，通常为 DMCA / HTTP 451；
- `无公开仓库` / `仓库不可用`：没有可访问的公开仓库；
- `已归档`：上游停止维护。

已下架项目仍可选择本地副本启动；启动器不内置、不下载任何游戏文件或上游运行库。

## 单文件与便携布局

构建产物是一个 `VictoryLauncher.exe`（约 22 MB），WinUI 3 与 Windows App SDK 运行时以压缩载荷内嵌，运行时解包到 exe 旁：

```
VictoryLauncher.exe
victory.exe                 运行库（放在这里即可被自动识别）
games\<项目ID>\            每个项目自己的游戏目录
VictoryLauncher.runtime\
  data\     state.json、portwatch.json 缓存
  log\      launcher.log、crash.log
```

## 构建

需要 Visual Studio 2022（C++ 桌面工作负载）和 Windows App SDK NuGet 包：

```powershell
msbuild VictoryLauncher.sln -t:Restore -p:Configuration=Release -p:Platform=x64 -p:RestorePackagesConfig=false
msbuild VictoryLauncher.sln -p:Configuration=Release -p:Platform=x64 -p:WindowsAppSDKSelfContained=true -m
```

CI 在 `.github/workflows/build.yml` 中先跑核心测试，再构建并打包 `VictoryLauncher.exe`。

## 测试

测试工程复用 `src\Core` 的纯逻辑源码，不启动 WinUI，也不读写用户真实状态。覆盖评分模型、适配器模板、版本比较、参数引用、路径处理和 SHA-256 等。

```powershell
msbuild tests\VictoryLauncher.Tests.vcxproj -p:Configuration=Release -p:Platform=x64
.\out\tests\Release\x64\VictoryLauncher.Tests.exe --functional
.\out\tests\Release\x64\VictoryLauncher.Tests.exe --stability
```

## 说明

PortWatch 的分数是社区评估，不等于本机实测帧率或兼容性。启动器只负责选择项目、拼装命令和记录诊断信息；每个移植项目能否运行仍取决于它自己的运行库、游戏副本和显卡驱动。
