#include "pch.h"
#include "Pages/F1Page.xaml.h"
#include "F1Page.g.cpp"

#include <utility>
#include <cmath>

#include "Core/AppContext.h"
#include "Core/SystemProbe.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Microsoft::UI::Xaml::Shapes;
using namespace winrt::Windows::UI::Text;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        struct Option
        {
            std::wstring value;
            std::wstring label;
        };

        struct Item
        {
            std::wstring group;
            std::wstring key;
            std::wstring label;
            std::wstring impact;
            std::wstring performance;
            std::wstring defaultValue;
            bool toggle = false;
            std::wstring onValue;
            std::wstring offValue;
            bool live = false;
            std::vector<Option> options;
        };

        std::wstring NumberText(double value)
        {
            wchar_t buffer[32]{};
            swprintf_s(buffer, L"%.2f", value);
            std::wstring text = buffer;
            while (!text.empty() && text.back() == L'0')
            {
                text.pop_back();
            }
            if (!text.empty() && text.back() == L'.')
            {
                text.pop_back();
            }
            return text.empty() ? L"0" : text;
        }

        std::wstring ToLowerText(std::wstring text)
        {
            for (wchar_t& character : text)
            {
                character = static_cast<wchar_t>(towlower(character));
            }
            return text;
        }

        const std::vector<Item>& Items()
        {
            static const std::vector<Item> items = []
            {
                std::vector<Item> out;
                auto choice = [&out](std::wstring group, std::wstring key, std::wstring label,
                                     std::wstring impact, std::wstring performance,
                                     std::wstring defaultValue, std::initializer_list<Option> options,
                                     bool live = false)
                {
                    Item item;
                    item.group = std::move(group);
                    item.key = std::move(key);
                    item.label = std::move(label);
                    item.impact = std::move(impact);
                    item.performance = std::move(performance);
                    item.defaultValue = std::move(defaultValue);
                    item.live = live;
                    item.options.assign(options);
                    out.push_back(std::move(item));
                };
                auto toggle = [&out](std::wstring group, std::wstring key, std::wstring label,
                                     std::wstring impact, std::wstring performance,
                                     std::wstring onValue, std::wstring offValue,
                                     std::wstring defaultValue, bool live = false)
                {
                    Item item;
                    item.group = std::move(group);
                    item.key = std::move(key);
                    item.label = std::move(label);
                    item.impact = std::move(impact);
                    item.performance = std::move(performance);
                    item.defaultValue = std::move(defaultValue);
                    item.toggle = true;
                    item.onValue = std::move(onValue);
                    item.offValue = std::move(offValue);
                    item.live = live;
                    out.push_back(std::move(item));
                };

                const std::wstring P = L"PICTURE / 画面";
                const std::wstring L = L"LIGHTING / 光照";
                const std::wstring M = L"MEMORY / 显存与内存";
                const std::wstring F = L"FRAME GENERATION / 帧生成";
                const std::wstring D = L"DISPLAY AND INFO / 显示与信息";
                const std::wstring S = L"STATS PANEL / 性能面板";
                const std::wstring C = L"CONTROLS / 操作";
                const std::wstring A = L"ADVANCED / 高级";

                choice(P, L"VICTORY_MENU_RES", L"输出分辨率（Series X）",
                       L"Series X 的绘制/输出尺寸；4K 的像素约是 1440p 的 2.25 倍，1080→1440 先用 1080p 绘制再放大。",
                       L"最大的 GPU 开销之一：4K 明显更慢、更吃显存；1080→1440 比原生 4K 轻。",
                       L"1440", {{L"1440", L"2560×1440"}, {L"1080to1440", L"1920×1080 → 2560×1440"}, {L"4k", L"3840×2160"}, {L"1080to4k", L"1920×1080 → 3840×2160（启动器预设）"}});

                choice(P, L"VICTORY_MENU_S_RES", L"场景尺寸（Series S）",
                       L"Series S 的场景尺寸，最终输出 1080p；除 720 外需要 DLSS，且不能选 DLAA。",
                       L"越小越快：540/360 明显省 GPU；360 最快，但角色手臂会闪烁。",
                       L"720", {{L"720", L"1280×720 · 质量"}, {L"626", L"1113×626 · 平衡"}, {L"540", L"960×540 · 性能"}, {L"360", L"640×360 · 超性能"}});

                choice(P, L"VICTORY_MENU_CONSOLE", L"主机档位",
                       L"让游戏以为运行在哪台 Xbox。Series X 细节、视距和纹理更好；Series S 是缩减版。",
                       L"Series S 大幅降低 GPU/CPU/RAM/VRAM 压力，画质下降；8GB 卡或慢 CPU 优先。",
                       L"series-x", {{L"series-x", L"Xbox Series X"}, {L"series-s", L"Xbox Series S（更快）"}});

                choice(P, L"VICTORY_MENU_DLSS", L"DLSS 超分",
                       L"NVIDIA 超分：先画小图再重建到目标尺寸。Quality 最清晰，Performance 更快，DLAA 原生+抗锯齿，Off 不超分。",
                       L"Quality → Balanced → Performance → Ultra Performance 越来越快；DLAA 最慢但最锐；Off 不额外开销。需要 RTX 卡。",
                       L"quality", {{L"quality", L"质量"}, {L"balanced", L"平衡"}, {L"performance", L"性能"}, {L"ultraperformance", L"超性能"}, {L"dlaa", L"DLAA（原生）"}, {L"off", L"关闭"}});

                choice(P, L"VICTORY_DLSS_PRESET", L"DLSS 模型",
                       L"选择 DLSS 超分模型；Default 用游戏自带，Auto 按模式用 NVIDIA 建议（M=Performance、L=Ultra Performance，其余 K）。",
                       L"主要影响锐度和鬼影；K/M/L 等新模型会略增 GPU 时间，幅度不大。",
                       L"", {{L"", L"默认"}, {L"auto", L"自动（按模式）"}, {L"e", L"E"}, {L"f", L"F"}, {L"k", L"K"}, {L"j", L"J"}, {L"m", L"M"}, {L"l", L"L"}});

                choice(P, L"VICTORY_BVH_BUILDER", L"光追（软件）",
                       L"游戏自身的光追（光、影、反射），Software 用着色器实现；Off 时由 LIGHT ESTIMATE 等替代。",
                       L"GPU 开销很大并增加显存占用；Off 最快。Hardware RT 开启时上游会压过 Software。",
                       L"", {{L"", L"关闭"}, {L"1", L"开启（软件光追）"}});

                toggle(P, L"VICTORY_HW_RT", L"硬件光追",
                       L"把光追放到显卡 RT 核心，需要 DXR 1.1 显卡；仍是试验项，开启后压过软件光追。",
                       L"GPU 开销大，显存占用高（Max 档可超过 10GB）；不如关闭快。",
                       L"1", L"", L"");

                choice(P, L"VICTORY_ADAPTER", L"GPU 适配器",
                       L"多显卡时指定哪块卡跑游戏；Auto 让 Windows/游戏自己选。",
                       L"选最快的独显；误选核显会严重掉帧。",
                       L"", {{L"", L"自动"}});

                choice(P, L"VICTORY_MENU_FPS", L"帧率上限",
                       L"显示帧率上限，30 是主机档；上限不提高游戏自身帧率。",
                       L"不提升 fps；PC 能稳定达到的上限可让帧间隔更均匀、显卡更凉更静。",
                       L"1000", {{L"1000", L"不限制"}, {L"120", L"120"}, {L"60", L"60"}, {L"30", L"30（主机档）"}});

                choice(L, L"VICTORY_AMBIENT", L"光照估算",
                       L"在没有光追的地方用估算光照补光；数值越高阴影处越亮，Off 最暗。",
                       L"开销很小；Off 最快但房间/阴影更黑。",
                       L"0.8", {{L"0.8", L"0.8"}, {L"1", L"1"}, {L"0.5", L"0.5"}, {L"", L"关闭"}});

                choice(L, L"VICTORY_SHADOW_LIFT", L"灰色阴影提亮",
                       L"把画面暗部整体提亮，0% 关闭，100% 最大；在 HUD 之前应用。",
                       L"无性能开销；游戏内即时生效。",
                       L"0", {{L"0", L"0%（关闭）"}, {L"0.03", L"10%"}, {L"0.06", L"20%"}, {L"0.09", L"30%"}, {L"0.12", L"40%"}, {L"0.15", L"50%"}, {L"0.18", L"60%"}, {L"0.21", L"70%"}, {L"0.24", L"80%"}, {L"0.27", L"90%"}, {L"0.3", L"100%（最大）"}}, true);

                toggle(L, L"VICTORY_PROBE_NEUTRAL", L"中性探针光",
                       L"用中性灰补光代替带颜色的探针光；光追开启或 LIGHT ESTIMATE 关闭时无效。",
                       L"无性能开销。",
                       L"0.3", L"0", L"0");

                toggle(L, L"VICTORY_AMBIENT_SPECULAR", L"反射估算",
                       L"没有光追反射时给反射一个替代来源；可能产生奇怪颜色。",
                       L"开销很小；反射颜色异常时关闭。",
                       L"1", L"", L"");

                choice(L, L"VICTORY_AMBIENT_AIR", L"雾亮度上限",
                       L"限制雾/热霾的最大亮度，避免雾过亮；NONE 表示按游戏原始值。",
                       L"无性能影响。",
                       L"1", {{L"1", L"1"}, {L"1.5", L"1.5"}, {L"2", L"2"}, {L"", L"不限制"}});

                toggle(L, L"VICTORY_WATER_LIGHT", L"水面光照",
                       L"让水获得随深度变化的光照；Off 水更暗更蓝。",
                       L"Off 略快；On 在某些水下区域可能出现黑块。",
                       L"1", L"", L"");

                choice(L, L"VICTORY_LEAVE_OUT", L"面部重定位与热浪",
                       L"LEFT OUT 跳过面部重定位和热浪两步；RUN 执行完整两步。",
                       L"LEFT OUT 更快；RUN 更慢并可能产生拖影/涂抹。",
                       L"02384a60fda6f2d0,731a39171b568298", {{L"02384a60fda6f2d0,731a39171b568298", L"跳过（更快）"}, {L"", L"运行（更慢、可能涂抹）"}});

                choice(L, L"VICTORY_PAINTED_EVERY", L"重绘纹理检查",
                       L"检查游戏悄悄重绘的纹理的频率；Every frame 最早看到变化，Every 4 frames 折中，Off 用通常检查。",
                       L"Every frame CPU 开销最大；Off 最省 CPU。",
                       L"", {{L"", L"关闭（通常检查）"}, {L"1", L"每帧"}, {L"4", L"每 4 帧"}});

                choice(M, L"VICTORY_VRAM_BUDGET_MB", L"显存上限（VIDEO MEMORY LIMIT）",
                       L"游戏目标使用的最大显存；Auto 用 Windows 报告的预算，低于显卡容量可给浏览器/录制留空间。",
                       L"设低于卡容量可减少同时开其他程序时的卡顿/爆显存；设高于卡容量没有帮助，纹理可能更晚加载。",
                       L"", {{L"", L"自动"}, {L"4096", L"4 GB"}, {L"6144", L"6 GB"}, {L"8192", L"8 GB"}, {L"10240", L"10 GB"}, {L"12288", L"12 GB"}});

                toggle(M, L"VICTORY_SOFT_VIEWS", L"软视图（避免过场冻结）",
                       L"把游戏映射两次的内存保留为副本而不是窗口视图，避免过场切换时冻结。",
                       L"多用一点 RAM；避免切场景冻结。",
                       L"copies", L"", L"copies");

                toggle(M, L"VICTORY_TEXTURE_NO_WAIT", L"纹理不等待",
                       L"纹理还在加载时先用现有内容显示，不等待完成。",
                       L"减少卡顿；纹理可能短暂模糊。",
                       L"1", L"", L"1");

                toggle(M, L"VICTORY_WC_NO_BACK", L"跳过大缓冲回拷",
                       L"着色器写入大缓冲后留在显卡，不每帧复制回 CPU。",
                       L"更快；Off 只用于测试画面缺失。",
                       L"1", L"", L"1");

                choice(F, L"VICTORY_MENU_FRAMEGEN", L"帧生成",
                       L"在游戏帧之间插入生成帧；2x/3x... 表示每个游戏帧显示几张。2x 需 RTX40 或 FSR/模组，3x+ 需 RTX50。",
                       L"提高显示 fps，不提高游戏自身帧率；消耗 GPU 时间和显存，基础帧率最好 30+。",
                       L"0", {{L"0", L"关闭"}, {L"2", L"2x"}, {L"3", L"3x"}, {L"4", L"4x"}, {L"5", L"5x"}, {L"6", L"6x（最多）"}});

                choice(F, L"VICTORY_MENU_FG_TYPE", L"帧生成类型",
                       L"选择帧生成实现：DLSS、FSR3（老卡 2x）或实验 FSR4；Auto 自动选。",
                       L"DLSS 的帧节奏通常更好；FSR 兼容老卡。",
                       L"auto", {{L"auto", L"自动"}, {L"dlss", L"DLSS"}, {L"fsr", L"FSR 3（老卡）"}, {L"fsr4", L"FSR 4（实验）"}});

                toggle(F, L"VICTORY_MOVIE_GATE", L"过场暂停帧生成",
                       L"On 时播放过场动画暂停帧生成；开放世界几乎每帧都像过场，可能让帧生成一直关闭。",
                       L"On 可能显著减少实际补帧时间；Off 更连续但过场可能不自然。",
                       L"1", L"", L"");

                toggle(F, L"VICTORY_MFG_UNLOCKER", L"MFG Unlocker（模组，RTX 20/30）",
                       L"第三方模组，让 RTX20/30 也能用 DLSS 帧生成；从作者 GitHub 下载，NVIDIA 不支持。",
                       L"类似 DLSS 帧生成：更多显示帧，消耗 GPU/显存；游戏崩溃就关。",
                       L"1", L"", L"");

                toggle(F, L"VICTORY_FORCE_MFG_RTX40", L"RTX 40 强制 3x（模组）",
                       L"RTX40 上通过 MFG Unlocker 强制 3x DLSS 帧生成。",
                       L"RTX40 没有 flip metering，3x 的帧节奏不如 2x 均匀；卡给不出更多帧时仍回 2x。",
                       L"1", L"", L"");

                toggle(D, L"VICTORY_ADVISOR", L"什么限制了帧率（F2）",
                       L"屏幕顶部一行提示当前瓶颈（显卡/CPU/着色器）和建议；F2 可开关。",
                       L"开销可忽略；首选诊断工具。",
                       L"1", L"0", L"0", true);

                toggle(D, L"VICTORY_FPS_LINE", L"顶部 FPS 行",
                       L"屏幕顶部显示 fps 和每帧时间。",
                       L"开销可忽略；游戏内即时生效。",
                       L"1", L"0", L"1", true);

                choice(D, L"VICTORY_FULLSCREEN", L"全屏模式",
                       L"Off 是普通可移动窗口；Borderless 用无边框窗口填满屏幕并保持画面比例，多出的边用黑边补齐；Stretch 拉伸铺满整个屏幕，可能让画面比例变形。",
                       L"三种模式性能几乎一样；Stretch 不增加渲染开销，但画面和 HUD 可能被拉宽。",
                       L"1", {{L"", L"窗口（Off）"}, {L"1", L"无边框全屏（保持比例）"}, {L"stretch", L"拉伸铺满（Stretch）"}});

                toggle(S, L"VICTORY_PANEL", L"性能面板（F3）",
                       L"F3 性能面板：帧时间、显卡/内存占用、跳过/等待等。",
                       L"开销可忽略；面板内各子项可即时开关。",
                       L"1", L"0", L"0", true);

                choice(C, L"VICTORY_CONTROLS", L"输入设备",
                       L"选择输入设备与提示：Auto 按手柄/键鼠自动，Keyboard 强制键鼠，Gamepad/DualSense 只用对应手柄。",
                       L"无性能影响。",
                       L"", {{L"", L"自动"}, {L"keyboard", L"键盘"}, {L"gamepad", L"手柄"}, {L"dualsense", L"DualSense（原生）"}});

                toggle(C, L"VICTORY_MOUSE_CAPTURE", L"捕获鼠标",
                       L"游戏时把鼠标锁在窗口内并隐藏指针。",
                       L"无性能影响。",
                       L"1", L"", L"");

                toggle(C, L"VICTORY_MNK", L"鼠标和键盘",
                       L"开启键鼠游玩与键盘提示；按键在 KEY BINDINGS / bindings.ini 设置。",
                       L"无性能影响。",
                       L"1", L"", L"");

                toggle(C, L"VICTORY_VEHICLE_AUTO_CENTER", L"载具自动回中",
                       L"驾驶时自动把镜头拉回车后方；Off 保持你转到的角度。",
                       L"无性能影响；游戏内即时生效。",
                       L"1", L"", L"", true);

                toggle(C, L"VICTORY_IME_ENGLISH", L"英文键盘",
                       L"在游戏窗口使用英文键盘布局，避免中文输入法抢按键。",
                       L"无性能影响。",
                       L"1", L"", L"");

                toggle(A, L"VICTORY_EARLY_DEPTH", L"Early Depth 测试",
                       L"在被遮挡像素着色前先剔除（主机做法）；Off 仅用于测试。",
                       L"On 更快；Off 更慢。",
                       L"1", L"", L"1");

                choice(A, L"VICTORY_RELAY", L"提交线程档位（RELAY）",
                       L"从独立线程把绘制提交给显卡；2 最高，1/0 递减；画面三角破面时降低。",
                       L"2 通常最快/最省 CPU；出现破面就降低。",
                       L"2", {{L"2", L"2（最高）"}, {L"1", L"1"}, {L"0", L"0（关闭）"}});

                choice(A, L"VICTORY_CARD_STEPS", L"显卡步骤（CARD STEPS）",
                       L"原本在 CPU 等待显卡的步骤改在显卡按顺序做；2 最高。",
                       L"2 更快；画面坏了就降低。",
                       L"2", {{L"2", L"2（最高）"}, {L"1", L"1"}, {L"0", L"0（关闭）"}});

                toggle(A, L"VICTORY_PLACED_FILLS", L"放置副本后的常量",
                       L"填充读取刚写入的副本时直接从显卡拿，不等待。",
                       L"部分机器更快；测试项。",
                       L"1", L"", L"");

                toggle(A, L"VICTORY_NARROW_BARRIERS", L"窄 GPU 屏障",
                       L"GPU 工作之间的等待只覆盖实际使用的资源。",
                       L"可能更快；画面坏了就关。",
                       L"1", L"", L"");

                choice(A, L"VICTORY_INDIRECT_BATCH", L"间接绘制批处理",
                       L"把需要显卡推导的绘制分批提交；2 批量最大。",
                       L"2 更省 CPU；画面缺块就降低。",
                       L"2", {{L"2", L"2（最高）"}, {L"1", L"1"}, {L"0", L"0（关闭）"}});

                choice(A, L"VICTORY_CARD_BUFFERS_MIN_KB", L"显卡缓冲检查下限（KB）",
                       L"在显卡上检查变化的最小缓冲大小；64KB 检查更多，1024KB 更少。",
                       L"64 更省 CPU、略多占显存；1024 相反。",
                       L"64", {{L"64", L"64 KB"}, {L"1024", L"1024 KB"}});

                toggle(A, L"VICTORY_PORT_CONSTANTS", L"常量堆就地放置",
                       L"把游戏的小常量堆直接放在显存里而不是副本。",
                       L"测试项，可能更快；画面坏了就关。",
                       L"1", L"", L"");

                toggle(A, L"VICTORY_THIN", L"瘦身绘制列表（THIN LISTS）",
                       L"把游戏的绘制调用记录到独立线程；通常更快，帧生成需要它或 ASYNC SUBMIT。",
                       L"通常更快；关闭时需 ASYNC SUBMIT 才能帧生成。",
                       L"1", L"", L"1");

                choice(A, L"VICTORY_JOIN_PARTS", L"合并提交（JOIN PARTS）",
                       L"把多少部分游戏工作合并成一次提交；8 合并更多、批次更大。",
                       L"8 更省 CPU；1 提交更碎。",
                       L"8", {{L"8", L"8（合并更多）"}, {L"", L"1（关闭）"}});

                toggle(A, L"VICTORY_ASYNC_SUBMIT", L"异步提交",
                       L"从独立线程按顺序提交显卡工作；让 THIN 关闭时也能帧生成。",
                       L"只在 THIN 关闭时需要；开销小。",
                       L"1", L"", L"");

                return out;
            }();
            return items;
        }

        const Item* FindItem(std::wstring_view key)
        {
            for (const Item& item : Items())
            {
                if (item.key == std::wstring(key))
                {
                    return &item;
                }
            }
            return nullptr;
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
    }

    F1Page::F1Page()
    {
        InitializeComponent();
        BuildPresetList();
    }

    std::vector<F1Page::Preset> const& F1Page::PresetList()
    {
        static const std::vector<Preset> presets = {
            {L"ultra", L"ULTRA PERFORMANCE / 超高性能",
             L"Series S · 960×540 · DLSS 性能 · 光追关 · 光照全关 · 重绘纹理关",
             true, L"1440", L"540", L"performance", false, false, false, L""},
            {L"low", L"LOW / 低",
             L"Series S · 960×540 · DLSS 性能 · 光追关 · 光照开 · 重绘纹理关",
             true, L"1440", L"540", L"performance", false, false, true, L""},
            {L"medium", L"MEDIUM / 中",
             L"Series S · 1280×720 · DLSS 质量 · 光追关 · 光照开 · 重绘纹理关",
             true, L"1440", L"720", L"quality", false, false, true, L""},
            {L"high", L"HIGH / 高",
             L"Series X · 1080p→1440p · DLSS 质量 · 光追关 · 光照开 · 重绘纹理关",
             false, L"1080to1440", L"720", L"quality", false, false, true, L""},
            {L"veryhigh", L"VERY HIGH / 很高",
             L"Series X · 2560×1440 · DLAA · 软件光追 · 光照开 · 重绘纹理关",
             false, L"1440", L"720", L"dlaa", true, false, true, L""},
            {L"max", L"MAX / 最高画质",
             L"Series X · 3840×2160 · DLAA · 硬件光追 · 光照开 · 每 4 帧检查重绘纹理",
             false, L"4k", L"720", L"dlaa", false, true, true, L"4"},
        };
        return presets;
    }

    void F1Page::BuildPresetList()
    {
        if (!PresetCombo())
        {
            return;
        }
        bool previous = suppressPresetChange_;
        suppressPresetChange_ = true;
        PresetCombo().Items().Clear();

        ComboBoxItem custom;
        custom.Content(box_value(hstring(L"CUSTOM / 自定义")));
        custom.Tag(box_value(hstring(L"custom")));
        PresetCombo().Items().Append(custom);

        for (const Preset& preset : PresetList())
        {
            ComboBoxItem item;
            item.Content(box_value(hstring(preset.label)));
            item.Tag(box_value(hstring(preset.id)));
            PresetCombo().Items().Append(item);
        }
        PresetCombo().SelectedIndex(0);
        suppressPresetChange_ = previous;
    }

    void F1Page::SelectPresetById(std::wstring const& id)
    {
        if (!PresetCombo())
        {
            return;
        }
        bool previous = suppressPresetChange_;
        suppressPresetChange_ = true;
        int index = 0;
        for (int i = 0; i < static_cast<int>(PresetCombo().Items().Size()); ++i)
        {
            auto item = PresetCombo().Items().GetAt(i).try_as<ComboBoxItem>();
            if (item && item.Tag() && std::wstring(unbox_value<hstring>(item.Tag())) == id)
            {
                index = i;
                break;
            }
        }
        PresetCombo().SelectedIndex(index);
        suppressPresetChange_ = previous;
    }

    bool F1Page::MatchesPreset(Preset const& preset)
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (g.seriesS != preset.seriesS)
        {
            return false;
        }
        if (preset.seriesS)
        {
            if (g.seriesSResolution != preset.sResolution)
            {
                return false;
            }
        }
        else if (g.resolution != preset.xResolution)
        {
            return false;
        }
        if (g.dlss != preset.dlss)
        {
            return false;
        }
        if (g.rayTracing != preset.softwareRayTracing || g.hardwareRayTracing != preset.hardwareRayTracing)
        {
            return false;
        }
        if (preset.lightingOn)
        {
            if (g.ambientOff || std::fabs(g.ambient - 0.8) > 0.001 || std::fabs(g.shadowLift) > 0.001)
            {
                return false;
            }
            if (GetF1Value(L"VICTORY_PROBE_NEUTRAL") != L"0.3" ||
                GetF1Value(L"VICTORY_AMBIENT_SPECULAR") != L"1" ||
                GetF1Value(L"VICTORY_AMBIENT_AIR") != L"1")
            {
                return false;
            }
        }
        else
        {
            if (!g.ambientOff || std::fabs(g.shadowLift) > 0.001)
            {
                return false;
            }
            if (GetF1Value(L"VICTORY_PROBE_NEUTRAL") != L"0" ||
                !GetF1Value(L"VICTORY_AMBIENT_SPECULAR").empty() ||
                !GetF1Value(L"VICTORY_AMBIENT_AIR").empty())
            {
                return false;
            }
        }
        std::wstring painted = GetF1Value(L"VICTORY_PAINTED_EVERY");
        if (preset.paintedEvery.empty())
        {
            if (!painted.empty() && painted != L"0")
            {
                return false;
            }
        }
        else if (painted != preset.paintedEvery)
        {
            return false;
        }
        return true;
    }

    std::wstring F1Page::DetectPreset()
    {
        for (const Preset& preset : PresetList())
        {
            if (MatchesPreset(preset))
            {
                return preset.id;
            }
        }
        return L"custom";
    }

    void F1Page::RefreshPresetSelection()
    {
        if (!PresetCombo() || PresetCombo().Items().Size() == 0)
        {
            return;
        }
        std::wstring id = DetectPreset();
        SelectPresetById(id);
        if (!PresetStatus())
        {
            return;
        }
        if (id == L"custom")
        {
            PresetStatus().Text(hstring(L"当前：CUSTOM / 自定义（手动设置）。选择上面的预设会先弹出覆盖确认。"));
            return;
        }
        for (const Preset& preset : PresetList())
        {
            if (preset.id == id)
            {
                PresetStatus().Text(hstring(L"当前：" + preset.label + L"。选择其他预设会先弹出覆盖确认。"));
                return;
            }
        }
    }

    void F1Page::ApplyPreset(Preset const& preset)
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        const wchar_t* typedKeys[] = {
            L"VICTORY_MENU_RES", L"VICTORY_MENU_S_RES", L"VICTORY_MENU_CONSOLE",
            L"VICTORY_MENU_DLSS", L"VICTORY_BVH_BUILDER", L"VICTORY_HW_RT",
            L"VICTORY_AMBIENT", L"VICTORY_SHADOW_LIFT",
            L"VICTORY_PROBE_NEUTRAL", L"VICTORY_AMBIENT_SPECULAR", L"VICTORY_AMBIENT_AIR",
            L"VICTORY_PAINTED_EVERY"};
        for (const wchar_t* key : typedKeys)
        {
            g.switches.erase(std::wstring(key));
        }

        g.seriesS = preset.seriesS;
        g.resolution = preset.xResolution;
        g.seriesSResolution = preset.sResolution;
        g.dlss = preset.dlss;
        g.rayTracing = preset.softwareRayTracing;
        g.hardwareRayTracing = preset.hardwareRayTracing;
        g.ambientOff = !preset.lightingOn;
        g.ambient = 0.8;
        g.shadowLift = 0.0;

        if (preset.lightingOn)
        {
            g.switches[L"VICTORY_PROBE_NEUTRAL"] = L"0.3";
            g.switches[L"VICTORY_AMBIENT_SPECULAR"] = L"1";
            g.switches[L"VICTORY_AMBIENT_AIR"] = L"1";
        }
        else
        {
            g.switches[L"VICTORY_PROBE_NEUTRAL"] = L"0";
            g.switches[L"VICTORY_AMBIENT_SPECULAR"] = L"";
            g.switches[L"VICTORY_AMBIENT_AIR"] = L"";
        }
        g.switches[L"VICTORY_PAINTED_EVERY"] = preset.paintedEvery;

        AppContext::Get().Save();
        StatusText().Text(hstring(L"已应用预设 " + preset.label + L"。重启游戏后生效；只覆盖预设涉及的项。"));
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
        }
        Reload();
        SelectPresetById(preset.id);
    }

    std::wstring F1Page::GetF1Value(std::wstring const& key)
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (key == L"VICTORY_MENU_RES") return g.resolution;
        if (key == L"VICTORY_MENU_S_RES") return g.seriesSResolution;
        if (key == L"VICTORY_MENU_CONSOLE") return g.seriesS ? L"series-s" : L"series-x";
        if (key == L"VICTORY_MENU_DLSS") return g.dlss;
        if (key == L"VICTORY_MENU_FRAMEGEN") return Fmt(L"%d", g.frameGeneration);
        if (key == L"VICTORY_MENU_FG_TYPE") return g.frameGenerationType;
        if (key == L"VICTORY_MENU_FPS") return Fmt(L"%d", g.fpsCap);
        if (key == L"VICTORY_FULLSCREEN") return g.fullscreenMode;
        if (key == L"VICTORY_BVH_BUILDER") return g.rayTracing ? L"1" : L"";
        if (key == L"VICTORY_HW_RT") return g.hardwareRayTracing ? L"1" : L"";
        if (key == L"VICTORY_AMBIENT") return g.ambientOff ? L"" : NumberText(g.ambient);
        if (key == L"VICTORY_SHADOW_LIFT") return NumberText(g.shadowLift);
        if (key == L"VICTORY_MOVIE_GATE") return g.movieGate ? L"1" : L"";
        if (key == L"VICTORY_MFG_UNLOCKER") return g.mfgUnlocker ? L"1" : L"";
        if (key == L"VICTORY_FORCE_MFG_RTX40") return g.forceMfg ? L"1" : L"";
        if (key == L"VICTORY_FPS_LINE") return g.fpsLine ? L"1" : L"0";
        if (key == L"VICTORY_PANEL") return g.statsPanel ? L"1" : L"0";

        auto found = g.switches.find(key);
        if (found != g.switches.end())
        {
            return found->second;
        }
        const Item* item = FindItem(key);
        return item ? item->defaultValue : std::wstring{};
    }

    void F1Page::SetF1Value(std::wstring const& key, std::wstring const& value, std::wstring const& defaultValue)
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (key == L"VICTORY_MENU_RES")
        {
            g.resolution = value;
            if (value == L"1080to4k")
            {
                g.dlss = L"performance";
            }
        }
        else if (key == L"VICTORY_MENU_S_RES") g.seriesSResolution = value;
        else if (key == L"VICTORY_MENU_CONSOLE") g.seriesS = value == L"series-s";
        else if (key == L"VICTORY_MENU_DLSS") g.dlss = value;
        else if (key == L"VICTORY_MENU_FRAMEGEN") g.frameGeneration = _wtoi(value.c_str());
        else if (key == L"VICTORY_MENU_FG_TYPE") g.frameGenerationType = value;
        else if (key == L"VICTORY_MENU_FPS") g.fpsCap = _wtoi(value.c_str());
        else if (key == L"VICTORY_FULLSCREEN")
        {
            g.fullscreenMode = value == L"0" ? L"" : value;
            g.fullscreen = !g.fullscreenMode.empty();
        }
        else if (key == L"VICTORY_BVH_BUILDER") g.rayTracing = value == L"1";
        else if (key == L"VICTORY_HW_RT") g.hardwareRayTracing = value == L"1";
        else if (key == L"VICTORY_AMBIENT")
        {
            g.ambientOff = value.empty();
            if (!value.empty())
            {
                g.ambient = _wtof(value.c_str());
            }
        }
        else if (key == L"VICTORY_SHADOW_LIFT") g.shadowLift = _wtof(value.c_str());
        else if (key == L"VICTORY_MOVIE_GATE") g.movieGate = value == L"1";
        else if (key == L"VICTORY_MFG_UNLOCKER") g.mfgUnlocker = value == L"1";
        else if (key == L"VICTORY_FORCE_MFG_RTX40") g.forceMfg = value == L"1";
        else if (key == L"VICTORY_FPS_LINE") g.fpsLine = value == L"1";
        else if (key == L"VICTORY_PANEL") g.statsPanel = value == L"1";
        else
        {
            if (value == defaultValue)
            {
                g.switches.erase(key);
            }
            else
            {
                g.switches[key] = value;
            }
        }
        SaveAndRefresh();
        RefreshPresetSelection();
    }

    void F1Page::AddGroupHeader(std::wstring const& group)
    {
        if (currentGroup_ == group)
        {
            return;
        }
        currentGroup_ = group;

        TextBlock header;
        header.Text(hstring(group));
        header.FontSize(14);
        header.FontWeight(FontWeights::SemiBold());
        header.Foreground(ResourceBrush(L"App.TextPrimaryBrush"));
        header.Margin(Thickness{0, rows_.empty() ? 0.0 : 18.0, 0, 4});
        RowsHost().Children().Append(header);

        winrt::Microsoft::UI::Xaml::Shapes::Rectangle divider;
        divider.Height(1);
        divider.Fill(ResourceBrush(L"App.DividerBrush"));
        divider.Margin(Thickness{0, 0, 0, 2});
        RowsHost().Children().Append(divider);
    }

    FrameworkElement F1Page::CreateRow(std::wstring const& key)
    {
        const Item* item = FindItem(key);
        if (!item)
        {
            return nullptr;
        }

        Border row;
        row.BorderThickness(Thickness{0, 0, 0, 1});
        row.BorderBrush(ResourceBrush(L"App.DividerBrush"));
        row.Padding(Thickness{0, 12, 0, 12});

        Grid grid;
        grid.ColumnSpacing(20);
        ColumnDefinition textColumn;
        textColumn.Width(GridLength(1, GridUnitType::Star));
        grid.ColumnDefinitions().Append(textColumn);
        ColumnDefinition controlColumn;
        controlColumn.Width(GridLength(250, GridUnitType::Pixel));
        grid.ColumnDefinitions().Append(controlColumn);

        StackPanel text;
        text.Spacing(2);

        StackPanel titleLine;
        titleLine.Orientation(Orientation::Horizontal);
        titleLine.Spacing(8);
        TextBlock title;
        title.Text(hstring(item->label));
        title.FontSize(13);
        title.FontWeight(FontWeights::SemiBold());
        title.Foreground(ResourceBrush(L"App.TextPrimaryBrush"));
        titleLine.Children().Append(title);
        if (item->live)
        {
            Border badge;
            badge.Padding(Thickness{6, 1, 6, 2});
            badge.VerticalAlignment(VerticalAlignment::Center);
            badge.Background(ResourceBrush(L"App.AccentSoftBrush"));
            TextBlock badgeText;
            badgeText.Text(L"LIVE");
            badgeText.FontSize(9);
            badgeText.FontWeight(FontWeights::SemiBold());
            badgeText.Foreground(ResourceBrush(L"App.AccentBrush"));
            badge.Child(badgeText);
            titleLine.Children().Append(badge);
        }
        text.Children().Append(titleLine);

        TextBlock keyText;
        keyText.Text(hstring(item->key));
        keyText.FontSize(10);
        keyText.Foreground(ResourceBrush(L"App.TextTertiaryBrush"));
        text.Children().Append(keyText);

        TextBlock impact;
        impact.Text(hstring(L"作用：" + item->impact));
        impact.FontSize(12);
        impact.TextWrapping(TextWrapping::Wrap);
        impact.Foreground(ResourceBrush(L"App.TextSecondaryBrush"));
        text.Children().Append(impact);

        TextBlock performance;
        performance.Text(hstring(L"性能：" + item->performance));
        performance.FontSize(12);
        performance.TextWrapping(TextWrapping::Wrap);
        performance.Foreground(ResourceBrush(L"App.TextSecondaryBrush"));
        text.Children().Append(performance);

        grid.Children().Append(text);
        Grid::SetColumn(text, 0);

        Control control = CreateControl(key);
        if (control)
        {
            control.VerticalAlignment(VerticalAlignment::Center);
            grid.Children().Append(control);
            Grid::SetColumn(control, 1);
        }

        row.Child(grid);
        return row;
    }

    Control F1Page::CreateControl(std::wstring const& key)
    {
        const Item* item = FindItem(key);
        if (!item)
        {
            return nullptr;
        }

        if (item->toggle)
        {
            ToggleSwitch toggle;
            toggle.HorizontalAlignment(HorizontalAlignment::Right);
            toggle.VerticalAlignment(VerticalAlignment::Center);
            toggle.IsOn(GetF1Value(key) == item->onValue);
            std::wstring onValue = item->onValue;
            std::wstring offValue = item->offValue;
            std::wstring defaultValue = item->defaultValue;
            toggle.Toggled([this, key, onValue, offValue, defaultValue](IInspectable const& sender, RoutedEventArgs const&)
            {
                if (loading_)
                {
                    return;
                }
                auto control = sender.try_as<ToggleSwitch>();
                if (!control)
                {
                    return;
                }
                SetF1Value(key, control.IsOn() ? onValue : offValue, defaultValue);
            });
            return toggle;
        }

        ComboBox combo;
        combo.HorizontalAlignment(HorizontalAlignment::Stretch);
        combo.VerticalAlignment(VerticalAlignment::Center);
        combo.Tag(box_value(hstring(key)));

        std::vector<Option> options = item->options;
        if (key == L"VICTORY_ADAPTER")
        {
            options.clear();
            options.push_back({L"", L"自动"});
            for (const GpuInfo& gpu : AppContext::Get().System().gpus)
            {
                std::wstring gb = Fmt(L"%llu", (gpu.vramBytes + (512ull << 20)) >> 30);
                options.push_back({gpu.name, gpu.name + L"  " + gb + L" GB"});
            }
        }

        std::wstring current = GetF1Value(key);
        int selected = -1;
        for (const Option& option : options)
        {
            ComboBoxItem comboItem;
            comboItem.Content(box_value(hstring(option.label)));
            comboItem.Tag(box_value(hstring(option.value)));
            combo.Items().Append(comboItem);
            if (selected < 0 && option.value == current)
            {
                selected = static_cast<int>(combo.Items().Size()) - 1;
            }
        }
        if (selected < 0 && !current.empty())
        {
            ComboBoxItem comboItem;
            comboItem.Content(box_value(hstring(L"当前：" + current)));
            comboItem.Tag(box_value(hstring(current)));
            combo.Items().Append(comboItem);
            selected = static_cast<int>(combo.Items().Size()) - 1;
        }
        if (selected >= 0)
        {
            combo.SelectedIndex(selected);
        }

        std::wstring defaultValue = item->defaultValue;
        combo.SelectionChanged([this, key, defaultValue](IInspectable const& sender, SelectionChangedEventArgs const&)
        {
            if (loading_)
            {
                return;
            }
            auto control = sender.try_as<ComboBox>();
            if (!control)
            {
                return;
            }
            int index = control.SelectedIndex();
            if (index < 0)
            {
                return;
            }
            auto selectedItem = control.Items().GetAt(index).try_as<ComboBoxItem>();
            if (!selectedItem || !selectedItem.Tag())
            {
                return;
            }
            SetF1Value(key, std::wstring(unbox_value<hstring>(selectedItem.Tag())), defaultValue);
        });
        return combo;
    }

    void F1Page::Reload()
    {
        loading_ = true;
        rows_.clear();
        currentGroup_.clear();
        RowsHost().Children().Clear();

        for (const Item& item : Items())
        {
            AddGroupHeader(item.group);
            FrameworkElement row = CreateRow(item.key);
            if (!row)
            {
                continue;
            }
            RowsHost().Children().Append(row);
            RowEntry entry;
            entry.search = ToLowerText(item.group + L" " + item.label + L" " + item.key + L" " + item.impact + L" " + item.performance);
            entry.element = row;
            rows_.push_back(std::move(entry));
        }

        CountText().Text(hstring(Fmt(L"%d 项设置", static_cast<int>(Items().size()))));
        loading_ = false;
        ApplyFilter();
        RefreshPresetSelection();
    }

    void F1Page::SaveAndRefresh()
    {
        AppContext::Get().Save();
        StatusText().Text(hstring(L"已保存。启动器会在下次启动时传入这些值；勾选 F1 同步时也会写入 victory-settings.txt。"));
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
        }
    }

    void F1Page::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void F1Page::OnSearchTextChanged(IInspectable const&, TextChangedEventArgs const&)
    {
        ApplyFilter();
    }

    void F1Page::ApplyFilter()
    {
        if (!SearchBox())
        {
            return;
        }
        std::wstring query = ToLowerText(std::wstring(SearchBox().Text()));
        for (const RowEntry& entry : rows_)
        {
            if (entry.element)
            {
                entry.element.Visibility(query.empty() || entry.search.find(query) != std::wstring::npos
                                             ? Visibility::Visible
                                             : Visibility::Collapsed);
            }
        }
    }

    void F1Page::OnPresetSelectionChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (loading_ || suppressPresetChange_ || presetDialogOpen_ || !PresetCombo())
        {
            return;
        }
        auto item = PresetCombo().SelectedItem().try_as<ComboBoxItem>();
        if (!item || !item.Tag())
        {
            return;
        }
        std::wstring id = std::wstring(unbox_value<hstring>(item.Tag()));
        if (id == L"custom")
        {
            PresetStatus().Text(hstring(L"当前：CUSTOM / 自定义。选择具体预设会先弹出覆盖确认。"));
            return;
        }
        ConfirmAndApplyPresetAsync(id);
    }

    winrt::fire_and_forget F1Page::ConfirmAndApplyPresetAsync(std::wstring id)
    {
        auto lifetime = get_strong();
        const Preset* preset = nullptr;
        for (const Preset& candidate : PresetList())
        {
            if (candidate.id == id)
            {
                preset = &candidate;
                break;
            }
        }
        if (!preset || presetDialogOpen_)
        {
            co_return;
        }
        presetDialogOpen_ = true;

        StackPanel content;
        content.Spacing(10);
        TextBlock intro;
        intro.TextWrapping(TextWrapping::Wrap);
        intro.Text(hstring(L"将把当前 F1 设置覆盖为：" + preset->label));
        content.Children().Append(intro);
        TextBlock summary;
        summary.TextWrapping(TextWrapping::Wrap);
        summary.Text(hstring(preset->summary));
        content.Children().Append(summary);
        TextBlock warning;
        warning.TextWrapping(TextWrapping::Wrap);
        warning.Text(hstring(L"只覆盖主机档位、分辨率、DLSS、光追、光照和重绘纹理检查；帧生成、全屏、输入、性能面板和其他高级项不会改动。\n\n当前值会立即被替换，不能撤销。预设需要重启游戏才生效。"));
        content.Children().Append(warning);

        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"应用预设：" + preset->label)));
        dialog.Content(content);
        dialog.PrimaryButtonText(L"覆盖并应用");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Primary);

        ContentDialogResult result = ContentDialogResult::None;
        try
        {
            result = co_await dialog.ShowAsync();
        }
        catch (...)
        {
            presetDialogOpen_ = false;
            RefreshPresetSelection();
            co_return;
        }
        presetDialogOpen_ = false;
        if (result != ContentDialogResult::Primary)
        {
            RefreshPresetSelection();
            co_return;
        }
        ApplyPreset(*preset);
    }

    void F1Page::OnSyncClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (!AppContext::Get().State().graphics.syncF1)
        {
            StatusText().Text(hstring(L"F1 同步已关闭。请先在「画面」页打开“同步 F1 设置”，再回来同步。"));
            return;
        }
        std::wstring error;
        if (AppContext::Get().SyncF1Settings(error))
        {
            StatusText().Text(hstring(L"已同步到 victory-settings.txt；同名键已覆盖，未知键保留。"));
        }
        else
        {
            StatusText().Text(hstring(L"同步失败：" + (error.empty() ? L"未知错误" : error)));
        }
    }
}
