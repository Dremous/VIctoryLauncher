# VIctory Launcher

面向 [PortWatch VI](https://portwatch-vi.xyz) 移植项目的 Rust + 原生 Win32 启动器，单文件、便携、无安装。

v0.8.10 把启动页的分组标题改为由主窗口直接绘制，并把第一张卡片下移、标题移到卡片边缘之外，避免原生静态控件和卡片边框裁切“运行库与游戏”“启动参数”；v0.8.9 修复启动页分组标题（“运行库与游戏”“启动参数”）文字上缘被裁切的问题，分组标题控件高度改为足以容纳粗体字；v0.8.8 起项目库同时读取 PortWatch 的 `efforts` 与 `candidates`，把所有正文、仓库或名称中明确属于 VIctory 分支的项目都收进来；只在文字里说明“不是 VIctory 分支”的项目会被排除。候选项目标注为“候选/未评分”，不伪造 PortWatch 主榜分数。v0.8.7 起支持在启动页/设置页直接下载 VIctory-xmem 每日构建；v0.8.6 起只保留 VIctory 及其分支项目，项目页不再显示 XCL、PercyScarlett、Xbox 模拟器等非 VIctory 系项目；运行库统一使用 `victory.exe`，不再提供目录选择，所有数据、日志、运行库和游戏目录都在 exe 所在文件夹内。

## 功能

- **项目库**：拉取 `4lwayz/portwatch-vi` 的 `data/tracker.json`，只展示 VIctory 系项目及其分支；除 `efforts` 外也读取 `candidates`，显示评分、GPU、仓库状态、摘要和证据链接。候选项目没有主榜评分时显示“候选/未评分”。
- **可游玩度**：按 PortWatch 的评分模型计算 0–100 分，50 分为 Playable 门槛。达到可游玩后，继续按剧情、画面、帧率、稳定性加权。
- **通用启动**：统一使用 `victory.exe` 和 `play "{gameExe}"`；支持 `{gameDir}`、`{gameExe}`、`{gameName}`、`{projectId}`、`{projectName}` 占位符和附加参数。
- **启动检查**：运行库目录、共用游戏目录、运行库、游戏本体、显卡、内存、系统版本逐项检查；不再检查 F1 设置、着色器缓存或安全模式。
- **诊断与支持包**：导出 `state.json`、`portwatch.json`、启动器日志、系统信息和检查报告。
- **启动器自更新**：只维护启动器自身版本，不会自动替换其他项目的 `victory.exe`。
- **XMEM 运行库下载**：在启动页或设置页点击“下载 XMEM 运行库”，从 [Dremous/VIctory-xmem-build](https://github.com/Dremous/VIctory-xmem-build) 的 `nightly` 下载 `victory.exe`，按 `SHA256SUMS.txt` 校验后写入 `runtime\victory-xmem\victory.exe`。
- **便携**：所有目录都在 exe 所在文件夹：状态和日志在 `VictoryLauncher.runtime`，运行库在 `runtime\<项目ID>`，游戏本体所有项目共用 `games\game_scarlett_master.exe`；不写 AppData 和注册表，也不需要手动指定路径。

## 数据来源

依次尝试：

1. `https://cdn.jsdelivr.net/gh/4lwayz/portwatch-vi@main/data/tracker.json`
2. `https://raw.githubusercontent.com/4lwayz/portwatch-vi/main/data/tracker.json`
3. 本地缓存 `VictoryLauncher.runtime/data/portwatch.json`
4. 内置离线快照

站点自身的 `/data/tracker.json` 受 Cloudflare 保护，不作为客户端数据源。

## XMEM 每日构建

`VIctory-xmem` 的运行库来自：

```text
https://github.com/Dremous/VIctory-xmem-build/releases/download/nightly/victory.exe
https://github.com/Dremous/VIctory-xmem-build/releases/download/nightly/SHA256SUMS.txt
```

启动器下载后会先用 `SHA256SUMS.txt` 校验，再替换 `runtime\victory-xmem\victory.exe`；校验失败会删除临时文件。下载过程在后台线程执行，不影响界面。

## 内置适配器

| 项目 | 运行库 | 参数模板 |
| --- | --- | --- |
| VIctory 及分支 | `victory.exe` | `play "{gameExe}"` |
| VIctory-xmem | `victory.exe`（每日构建） | `play "{gameExe}"` |

VIctory 系除了 `marvis`、`victory-gta6`、`victory-nvidia` 三个本体，以及 `basedOn` 含 `marvis`、`victory-gta6` 或 `victory` 的分支，还会识别仓库、摘要、亮点或简介中明确提到 VIctory 的项目；明确写着“不是 VIctory 分支”的项目不会加入。只使用通用 `play` 命令，不注入任何 NVIDIA 专属开关。

## 项目状态

项目卡片会标明：

- `公开`：仓库可访问，可查看证据和源码；
- `已下架`：PortWatch 标记 `nuked`，通常为 DMCA / HTTP 451；
- `无公开仓库` / `仓库不可用`：没有可访问的公开仓库；
- `已归档`：上游停止维护。

已下架项目仍可选择本地副本启动；启动器不内置、不下载任何游戏文件。除用户主动点击 XMEM 每日构建下载外，不会自动下载上游运行库。

## 单文件与便携布局

构建产物是一个约 2.3 MB 的原生 Win32 `VictoryLauncher.exe`，不依赖 WinUI 3、WebView2 或安装包，直接运行：

```
VictoryLauncher.exe
runtime\
  marvis\                  当前项目的运行库目录
  victory-xmem\
    victory.exe            可从 XMEM 每日构建下载
    victory.exe
  victory-nvidia\
    victory.exe
games\
  game_scarlett_master.exe  所有项目共用的游戏本体
VictoryLauncher.runtime\
  data\     state.json、portwatch.json 缓存、update\
  log\      launcher.log、crash.log
```

## 构建

需要 Rust stable 与 Windows MSVC 工具链。CI 在 `.github/workflows/rust.yml` 中执行格式化、单元测试和 release 构建：

```powershell
cargo fmt --manifest-path rust/Cargo.toml --all -- --check
cargo test --manifest-path rust/Cargo.toml
cargo build --release --manifest-path rust/Cargo.toml
```

产物位于 `rust/target/release/VictoryLauncher.exe`。

## 测试

单元测试覆盖项目过滤、Victory 适配器、目录布局、评分模型、版本比较、参数引用和 SHA-256 等纯逻辑：

```powershell
cargo test --manifest-path rust/Cargo.toml
```

## 说明

PortWatch 的分数是社区评估，不等于本机实测帧率或兼容性。启动器只负责选择项目、拼装命令和记录诊断信息；每个移植项目能否运行仍取决于它自己的运行库、游戏副本和显卡驱动。
