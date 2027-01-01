<a name="zh"></a>

**简体中文** · [English](#english)

<p align="center">
  <a href="https://github.com/az20060827/giftbox-mod/releases/latest"><img src="https://img.shields.io/badge/release-v8.0-blue" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2011%20x86-0078D6" alt="Platform: Windows 11 x86">
  <a href="https://az20060827.github.io/giftbox-mod/"><img src="https://img.shields.io/badge/%E5%9C%A8%E7%BA%BF%E4%BB%8B%E7%BB%8D-%E7%BD%91%E9%A1%B5-5865F2" alt="网页"></a>
</p>
<p align="center">
  <a href="https://github.com/az20060827/giftbox-mod/releases/latest">下载</a> · <a href="#状态">状态</a> · <a href="#获取方式">获取</a> · <a href="#功能列表">功能</a> · <a href="#构建方法">构建</a> · <a href="#工作原理">原理</a> · <a href="#路线图">路线图</a> · <a href="#仓库结构">仓库结构</a> · <a href="https://az20060827.github.io/giftbox-mod/">在线介绍</a>
</p>

# GiftBox · 神秘礼盒

> 本项目使用了 AI 辅助：代码在 AI 辅助下编写，功能构想与测试由 az20060827 完成。

**为《怪怪水族箱 / Insaniquarium》中文版与英文版做的礼盒 Mod：** 在鱼缸里按 `G`，花 150 贝壳掉下一个神秘礼盒；礼盒落地打开，随机开出鱼、宠物、金币，有时是海怪。把几个文件放进游戏的 `mods\GiftBox\` 文件夹即可，不改游戏的任何原文件，卸载就是删掉放进去的东西。

非官方同人项目。本项目与 PopCap Games、EA 及其授权方无关，也未获其认可。*Insaniquarium* 及其美术、名称和商标归其所有者所有（© PopCap Games / EA）。本项目**不包含任何游戏文件：你需要自己持有正版游戏。**

> **状态：版本 v8.0（最近测试日期：2027-01-02），测试平台 Windows 11（x86）。** 同一个 `mod.dll` 支持中文版与英文版。下面「状态」一节的表格说明具体测了什么。

## 状态

测试平台：Windows 11；最近一次测试日期：2027-01-02。

| | |
|---|---|
| 中文版《怪怪水族箱》 | 已测试（2026-12-29） |
| 英文版 *Insaniquarium* | 已测试（2026-12-29） |
| 按 `G` 掉礼盒、扣 150 贝壳 | 已测试（2026-12-29） |
| ModMenu 屏幕按钮（`$150`） | 已测试（2026-12-29） |
| 热键与数值配置（`mod.ini`） | 已测试（2026-12-29） |
| 同时多个礼盒（上限 4） | 已测试（2026-12-29） |
| 暂停 / 最小化到后台时不投放、不扣贝壳 | 已测试（2027-01-02） |
| 礼盒画进游戏画面（OBS 游戏采集可录制） | 已测试（2027-01-02，中文版 + Steam 英文版） |
| 暂停时礼盒冻结、随游戏画面隐藏 | 已测试（2027-01-02） |

已知限制：

- 只在**鱼缸**里生效：虚拟缸、商店界面打开时不响应热键，按钮也不显示；游戏暂停、最小化或切到别的程序时也不响应（`G` 与 ModMenu 按钮都不掉盒、不扣贝壳），礼盒随游戏画面冻结。
- 礼盒画在游戏画面里（不是独立窗口）：被游戏窗口盖住的东西同样盖住礼盒，游戏暂停或失焦时随画面一起冻结。
- 同时最多 4 个礼盒（`GIFT_MAX 4`）；没有空盒槽时不掉盒，也不扣贝壳（只有抢到空槽才扣 150）。
- 依赖通用加载器（`wsock32.dll`）才能加载，不能单独放进游戏目录。
- 屏幕按钮需要另装 ModMenu；不装时只有 `G` 热键。
- 只支持中文版与英文版两种游戏构建（见 `include/gameprofile.h`）。
- 发布日期：以 [Releases](https://github.com/az20060827/giftbox-mod/releases) 页面为准。

## 获取方式

已发布：**[下载最新的 GiftBox-v8.0.zip](https://github.com/az20060827/giftbox-mod/releases/latest)**。zip 内含 `mods\GiftBox\`（`mod.dll`、`mod.txt`、`mod.ini`、`sprites\\` 礼盒图）和安装说明；通用加载器需另外从 [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader) 下载。也可以[自己构建](#构建方法)。

你需要自己持有的正版 **《怪怪水族箱》中文版或 *Insaniquarium* 英文版**，已安装并至少运行过一次，系统为 Windows 11。

1. 解压 zip。
2. 从 [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader/releases/latest) 下载加载器 `wsock32.dll`，放进游戏根目录（与 exe 同目录）。
3. 把 zip 里解压出的 `mods\GiftBox\` 文件夹放进 `<游戏目录>\mods\`。
4. 从游戏正常启动，进鱼缸按 `G`。
5. （可选）想用屏幕按钮，再装 [ModMenu](https://github.com/az20060827/modmenu-mod) 到 `mods\ModMenu\`。

卸载：删除 `mods\GiftBox\` 即可；如果不再使用任何 Mod，再删掉游戏根目录里的 `wsock32.dll`。

## 运行要求

- 《怪怪水族箱》中文版或 *Insaniquarium* 英文版（游戏只有这两种版本），已安装并运行过。
- Windows 11，x86（32 位）游戏进程。
- 通用加载器 [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader)（需单独下载 `wsock32.dll`）。
- 想在屏幕上点按钮，需要 [ModMenu](https://github.com/az20060827/modmenu-mod) v7.8 或更高。

## 联网说明

没有任何联网行为：不检查更新、不上报统计、不读取远端配置，也不包含 socket 或 HTTP 相关代码。

它只读写本机的：

- 配置文件 `<游戏目录>\mods\GiftBox\mod.ini`；
- 日志文件（见下节）；
- 安装 ModMenu 时，命名共享内存 `Local\ModMenu_Registry`、`Local\ModMenu_Selection`、`Local\ModMenu_Selection_Event`（同一台电脑的进程之间交换按钮注册与点击）。

你的存档、成就和记录不会离开你的电脑。

## 数据存放位置

- 设置：`<游戏目录>\mods\GiftBox\mod.ini`。改完保存，重启游戏生效；各项含义见文件里的注释。
- 可选素材：`mods\GiftBox\sprites\gift_closed.png`、`gift_open.png`（RGBA，任意尺寸，缺失时用内置图）。
- 日志：`<游戏目录>\logs\giftbox_YYYYMMDD_HHMMSS.log`，每次启动写一个新文件；游戏目录不可写时回退到 `.\logs\`。
- ModMenu 共享内存（装了 ModMenu 时）：`Local\ModMenu_Registry`、`Local\ModMenu_Selection`、`Local\ModMenu_Selection_Event`，只在内存中，随进程结束消失。
- 存档：留在游戏自己的位置，本 Mod 不写入。

Mod 是运行在游戏进程里的程序：只安装你信任的人做的 Mod。它会 hook 游戏函数并修改局部指令字节，部分杀毒软件会因此发出警告；那是误报，但你可以选择自己构建。

## 功能列表

- **热键触发**：按 `G`（可在 `mod.ini` 里改键）掉下一个礼盒，每次扣 150 贝壳；钱不够不会掉。
- **礼盒动画**：盒子从上方落下、落地、停顿、闪光开盒，奖励以游戏原生方式生成。
- **奖励**：鱼 8 种（按价格自动分配权重）、宠物 24 种、海怪 8 种（负面掉落，会吃鱼）、金币爆发（银币到宝箱）、头奖（一次 5 个宝箱，罕见）。
- **配置**：`HotKeyVk`、`GiftsPerPress`（1–8）、`KeepFedMode`、`HungerIgnoreAliens`；`[Drops]` 四类开关；`[Weights]` 各类权重；`[Coins]` 数量与币种；`[Jackpot]` 概率。每项含义写在 `mod.ini` 的注释里。
- **屏幕按钮**：装了 ModMenu 后，鱼缸左上角多一个 `$150` 礼盒按钮，点它等同按 `G`。
- **游戏内绘制**：礼盒直接画进游戏自己的画面（不是独立窗口），OBS「游戏采集」可以直接录到。
- **暂停/前台保护**：游戏暂停、最小化或切到其他程序时不掉盒也不扣贝壳；暂停时礼盒随游戏画面冻结隐藏。
- **可选外置素材**：`mods\GiftBox\sprites\gift_closed.png` / `gift_open.png` 直接替换礼盒图（GDI+ 解码 PNG，任意尺寸），缺失时用内置精灵。
- **双版本**：中文版与英文版共用同一个 `mod.dll`。
- **日志**：每次运行写独立日志，带崩溃捕获（SEH）与阶段标记。
- **在线介绍页**：[az20060827.github.io/giftbox-mod](https://az20060827.github.io/giftbox-mod/)（网页内切换中/英文）。

## 构建方法

在 Windows 上用 Visual Studio 2022 Build Tools 的 x86 MSVC，在 `src/` 下运行：

```
build.bat
```

`src/build.bat` 生成 `mod.dll`（输出在 `src/`）。工具链路径写死在脚本顶部：

- MSVC `14.29.30133`（x86）
- Windows SDK `10.0.26100.0`
- 选项：`/LD /MT /O2 /EHsc /utf-8 /Brepro /GS- /guard:cf-`，链接 `/Brepro /GUARD:NO`

`/Brepro` 让同一份源码产出可复现的二进制；`/GS-` 与 `/GUARD:NO` 是为了让进程内崩溃能被代码里的 SEH 捕获。换机器改脚本顶部的 `VCT`、`SDK`、`VER` 三行即可。

## 工作原理

游戏本身没有 Mod 支持，所以本项目沿用加载器 + DLL 的方式：

- **加载器**：一个名为 `wsock32.dll` 的代理 DLL，由游戏自己加载，再从 `mods\<名字>\` 读取 `mod.dll`（加载器本身在另一个仓库）。
- **地址解析**：`include/gameprofile.h` 按当前进程（中文版或英文版 exe）给出同一组游戏函数与补丁点的地址，一份 `mod.dll` 同时支持两种版本。
- **热键**：worker 线程轮询 `GetAsyncKeyState`（只认 `WM_KEYUP` 边沿）；扣费走 `UserProfile::AddShells`，生成走游戏原生函数——鱼 `Board::Spawn*Bought`、宠物 `Board::SpawnPetDispatcher`（另有 `Board::KeyChar` 沙盒与贝壳折算回退）、海怪与头奖箱 `Board::SpawnThing`、钱币 `Board::SpawnMoneyCoin`。
- **盒子动画**：按「下落 → 落地 → 开盒 → 爆开」状态机逐帧推进，生成奖励仍在 worker 线程完成，绘制回调通过线程消息通知它。
- **饥饿补丁**：`HungerIgnoreAliens=1` 时按地址表对 14 处饥饿判断点做字节修改；默认关闭。
- **与 ModMenu 的接口**：`include/modmenu_api.h` 定义共享内存布局；GiftBox 启动时用按钮编号（trigger）6、价格 `$150` 和图标注册，之后轮询点击。
- **绘制**：挂钩鱼缸的绘制例程（Board 虚表槽 26），把礼盒精灵烘焙成游戏 `MemoryImage`，在游戏绘制时用游戏自己的 `BltRotated` 画进游戏画面——不是独立窗口，OBS「游戏采集」能录到；hook 先调原绘制再画礼盒。ModMenu 先挂了同一个槽时自动链式接管。
- **素材**：礼盒图优先读 `mods\GiftBox\sprites\gift_closed.png` / `gift_open.png`（GDI+ 解码），缺失时用内置 24bpp DIB（`gift_sprites.h`，预缩放 + 近黑色转透明）。
- **暂停与前台判断**：投放前检查 `Board::mPause`（中文版 `Board+0xAC` / 英文版 `Board+0x94`）和游戏是否在前台（`GetForegroundWindow()` 的 root owner 是否等于游戏窗口），任一不满足即拒绝；键盘钩子同样先过滤。

## 路线图

已完成：v1–v4 礼盒动画与原生掉落；v5 配置项；v6 按游戏商店价格定稀有度权重、keep-fed 选项；v7.7 中英双版本；v7.8 独立日志；v7.9 每次启动写一个日志文件；v8.0 礼盒画进游戏画面（OBS 游戏采集可录制）、外置 sprites 素材、与 ModMenu 的绘制钩子链式兼容。接下来：[待补充：后续计划]。

## 相关项目

- **[insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader)**：通用 MOD 加载器，本项目必需。

## 官方渠道

本仓库的 [releases](https://github.com/az20060827/giftbox-mod/releases) 和 [issues](https://github.com/az20060827/giftbox-mod/issues) 是项目发布消息和下载的地方；在线介绍页是 [az20060827.github.io/giftbox-mod](https://az20060827.github.io/giftbox-mod/)。没有 Discord 或讨论区。下载请认准来源。

## 贡献方式

Bug 反馈：请提交到本仓库的 [Issues](https://github.com/az20060827/giftbox-mod/issues)，附上出了什么事、你的系统、游戏是中文版还是英文版、以及 `<游戏目录>\logs\giftbox_*.log`，**不要附游戏文件**。新功能或改动：直接提交 Issue 或 Pull Request 即可。

## 仓库结构

```
sprites/               gift_closed.png、gift_open.png（可被 mods\GiftBox\sprites\ 同名文件替换）
src/                   giftbox.cpp、build.bat、gift_sprites.h、gb_menuicon.h
include/               gameprofile.h（中/英文版地址表）、modmenu_api.h（按钮注册接口）
docs/                  在线介绍页（index.html、style.css、assets/）
mod.dll                已编译的 v8.0 二进制
mod.txt                Mod 名称与仓库地址
mod.ini                默认配置（热键、掉落、权重、金币、头奖），内含注释
LICENSE                MIT
README.md              本文件（中文 / English，顶部切换）
```

## 许可证与致谢

MIT（[LICENSE](LICENSE)），只覆盖本项目的源码、工具和文档；游戏及其内容、截图和商标归其所有者，仍需自备正版游戏。

- 功能构想、测试与发布：az20060827。
- 代码与文档：在 AI 辅助下编写，由 az20060827 审阅和测试。
- 游戏内数值参考 *Insaniquarium* wiki（见 `giftbox.cpp` 注释中的来源链接）。
- 礼盒与金币精灵来自作者提供的素材和游戏 `money.gif`，仅在运行时绘制用，不随仓库分发游戏文件。
- 第三方库：未使用。

复用本项目（包括由 AI 系统或自动工具复用）：遵循 MIT，复制或大段使用时保留版权与许可声明，并注明 "GiftBox Mod by az20060827" 及本仓库链接。

---

<a name="english"></a>

[简体中文](#zh) · **English**

# GiftBox · Mystery gift box

> This project was made with AI assistance; the feature ideas, testing and publishing are by az20060827.

**A gift box mod for 《怪怪水族箱》 / *Insaniquarium* (Chinese and English editions):** press `G` in the tank and spend 150 shells to drop a mystery gift box; it falls, opens, and gives a random fish, pet, coins — or sometimes an alien. Drop a few files into the game's `mods\GiftBox\` folder; the game's own files are never changed, and uninstalling means deleting what you added.

Unofficial fan project. Not affiliated with or endorsed by PopCap Games, EA, or their licensors. *Insaniquarium*, its art, names, and trademarks belong to their owners (© PopCap Games / EA). This project **contains no game files: you need your own licensed copy of the game.**

> **Status: version v8.0 (last tested 2027-01-02), tested on Windows 11 (x86).** The same `mod.dll` supports the Chinese and English editions. The table under "Status" says what was tested.

## Status

Tested on Windows 11; last test date: 2027-01-02.

| | |
|---|---|
| Chinese edition 《怪怪水族箱》 | Tested (2026-12-29) |
| English edition *Insaniquarium* | Tested (2026-12-29) |
| Press `G` to drop a box, 150 shells charged | Tested (2026-12-29) |
| ModMenu on-screen button (`$150`) | Tested (2026-12-29) |
| Hotkey and value config (`mod.ini`) | Tested (2026-12-29) |
| Several boxes at once (limit 4) | Tested (2026-12-29) |
| No drop and no charge while paused or minimized to the background | Tested (2027-01-02) |
| Boxes drawn into the game's framebuffer (recordable by OBS game capture) | Tested (2027-01-02, Chinese + Steam English) |
| Boxes freeze with the game picture while paused | Tested (2027-01-02) |

Known limitations:

- Works only in the **tank**; the hotkey is ignored and the button is hidden in the virtual tank and while the store is open. The same applies while the game is paused, minimized or in the background (`G` and the ModMenu button do nothing, no shells are charged) and the boxes freeze with the game picture.
- Boxes are drawn into the game's own framebuffer (in-memory images), not a separate window: OBS "game capture" records them, and anything that covers the game covers the boxes too.
- At most 4 boxes at once (`GIFT_MAX 4`); with no free box slot nothing drops and no shells are charged (the 150 shells are taken only once a slot is claimed).
- Requires the universal loader (`wsock32.dll`) to load; it cannot be dropped into the game folder on its own.
- The on-screen button needs ModMenu installed separately; without it only the `G` hotkey exists.
- Supports only the Chinese and English game builds (see `include/gameprofile.h`).
- Release date: see the [Releases](https://github.com/az20060827/giftbox-mod/releases) page.

## Getting it

Released: **[download the latest GiftBox-v8.0.zip](https://github.com/az20060827/giftbox-mod/releases/latest)**. The zip contains `mods\GiftBox\` (`mod.dll`, `mod.txt`, `mod.ini`, `sprites\\` box art) and an install note; the universal loader is a separate download from [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader). Or [build it yourself](#building).

You need your own licensed copy of **《怪怪水族箱》 (Chinese) or *Insaniquarium* (English)**, installed and run at least once, on Windows 11.

1. Unpack the zip.
2. Download the loader `wsock32.dll` from [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader/releases/latest) and put it in the game root (next to the exe).
3. Put the unpacked `mods\GiftBox\` folder into `<game folder>\mods\`.
4. Launch the game normally and press `G` in the tank.
5. (Optional) For the on-screen button, also install [ModMenu](https://github.com/az20060827/modmenu-mod) into `mods\ModMenu\`.

Uninstall: delete `mods\GiftBox\`. If you use no other mods, delete `wsock32.dll` from the game root too.

## Requirements

- 《怪怪水族箱》 (Chinese) or *Insaniquarium* (English) — these are the only two editions — installed and run once.
- Windows 11, x86 (32-bit) game process.
- The universal loader [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader) (download `wsock32.dll` separately).
- For the on-screen button, [ModMenu](https://github.com/az20060827/modmenu-mod) v7.8 or later.

## What goes online

Nothing. No update checks, no telemetry, no remote config, and no socket or HTTP code.

It only reads and writes locally:

- the config file `<game folder>\mods\GiftBox\mod.ini`;
- the log file (next section);
- with ModMenu installed, the named shared memory `Local\ModMenu_Registry`, `Local\ModMenu_Selection`, `Local\ModMenu_Selection_Event` (button registration and clicks between processes on the same PC).

Your saves, achievements and records never leave your computer.

## Where your data goes

- Settings: `<game folder>\mods\GiftBox\mod.ini`. Save and restart the game; each key is documented in the comments.
- Optional art: `mods\GiftBox\sprites\gift_closed.png` and `gift_open.png` (RGBA, any size; built-in sprites are used when missing).
- Logs: `<game folder>\logs\giftbox_YYYYMMDD_HHMMSS.log`, a new file per launch; falls back to `.\logs\` if the game folder is not writable.
- ModMenu shared memory (with ModMenu installed): `Local\ModMenu_Registry`, `Local\ModMenu_Selection`, `Local\ModMenu_Selection_Event` — memory only, gone when the process exits.
- Saves: stay where the game keeps them; this mod does not write them.

Mods are programs that run inside the game: only install mods from people you trust. This mod hooks game functions and patches instruction bytes; some antivirus programs warn about that. It is a false alarm, but you can build it yourself.

## Features

- **Hotkey** — press `G` (rebindable in `mod.ini`) to drop a box, 150 shells per press; no drop if you can't pay.
- **Box animation** — the box falls from above, lands, pauses, then opens with a flash; rewards are spawned by the game's own functions.
- **Rewards** — 8 fish kinds (weighted by price), 24 pets, 8 aliens (bad drop, they eat fish), a coin burst (silver coins up to chests), and a rare jackpot of 5 chests.
- **Config** — `HotKeyVk`, `GiftsPerPress` (1–8), `KeepFedMode`, `HungerIgnoreAliens`; `[Drops]` four switches; `[Weights]` family weights; `[Coins]` burst size and types; `[Jackpot]` chance. Every key is documented in the `mod.ini` comments.
- **On-screen button** — with ModMenu installed, a `$150` gift button appears at the top-left of the tank; clicking it equals pressing `G`.
- **In-game drawing** — boxes are drawn into the game's own framebuffer (not a separate window), so OBS "game capture" records them directly.
- **Pause / foreground guard** — no drop and no charge while the game is paused, minimized or in another window; boxes freeze with the game picture while paused.
- **Optional external art** — `mods\GiftBox\sprites\gift_closed.png` / `gift_open.png` replace the box sprites directly (GDI+ PNG decode, any size); built-in sprites are used when missing.
- **Both editions** — the same `mod.dll` works on the Chinese and English editions.
- **Logging** — a separate log per run, with crash capture (SEH) and stage markers.
- **Online page** — [az20060827.github.io/giftbox-mod](https://az20060827.github.io/giftbox-mod/) (Chinese/English switch on the page).

## Building

On Windows with the x86 MSVC from Visual Studio 2022 Build Tools, in `src/`:

```
build.bat
```

`src/build.bat` produces `mod.dll` (output in `src/`). The toolchain paths are hard-coded at the top of the script:

- MSVC `14.29.30133` (x86)
- Windows SDK `10.0.26100.0`
- Flags: `/LD /MT /O2 /EHsc /utf-8 /Brepro /GS- /guard:cf-`; links `/Brepro /GUARD:NO`

`/Brepro` makes the same source produce a reproducible binary; `/GS-` and `/GUARD:NO` let an in-process crash be caught by the code's SEH. On another machine, edit the `VCT`, `SDK` and `VER` lines at the top of the script.

## How it works

The game has no mod support, so this project uses the loader + DLL approach:

- **Loader**: a proxy DLL named `wsock32.dll`, loaded by the game itself, which then loads `mod.dll` from `mods\<name>\` (the loader lives in its own repository).
- **Address lookup**: `include/gameprofile.h` supplies the same set of game function and patch addresses for the current process (Chinese or English exe), so one `mod.dll` serves both editions.
- **Hotkey**: a worker thread polls `GetAsyncKeyState` (accepts only the `WM_KEYUP` edge); the charge goes through `UserProfile::AddShells`, and spawning uses the game's own functions — fish `Board::Spawn*Bought`, pets `Board::SpawnPetDispatcher` (with a `Board::KeyChar` sandbox and shell-payout fallback), aliens and jackpot chests `Board::SpawnThing`, coins `Board::SpawnMoneyCoin`.
- **Box animation**: the draw hook (Board vtable slot 26) bakes the box sprites into game `MemoryImage`s and draws them with the game's own `BltRotated` inside the game's framebuffer — not a separate window, so OBS "game capture" records it; the hook calls the original draw first. When ModMenu hooked the slot first, the hooks chain.
- **Sprites**: the box art prefers `mods\GiftBox\sprites\gift_closed.png` / `gift_open.png` (GDI+ decode) and falls back to the built-in 24bpp DIBs (`gift_sprites.h`, pre-scaled with near-black made transparent). Rewards are still spawned on the worker thread.
- **Hunger patch**: with `HungerIgnoreAliens=1`, 14 hunger check points are byte-patched using the address table; off by default.
- **ModMenu interface**: `include/modmenu_api.h` defines the shared memory layout; GiftBox registers with trigger 6, price `$150` and an icon, then polls for clicks.
- **Pause and foreground checks**: before spawning, the mod checks `Board::mPause` (CN `Board+0xAC` / EN `Board+0x94`) and whether the game is foreground (the foreground window's root owner equals the game window); if either fails the drop is refused, and the keyboard hook applies the same check first.

## Roadmap

Done: v1–v4 box animation and native drops; v5 config; v6 rarity weights from the game's store prices, keep-fed option; v7.7 Chinese/English dual build; v7.8 dedicated log; v7.9 one log file per launch; v8.0 boxes drawn into the game's own framebuffer (recordable by OBS game capture), external sprites, hook chaining with ModMenu's draw hook. Next and later: [to be filled in: later plans].

## Related projects

- **[insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader)**: the universal mod loader, required by this project.

## Official channels

This repository's [releases](https://github.com/az20060827/giftbox-mod/releases) and [issues](https://github.com/az20060827/giftbox-mod/issues) are where the project speaks and where downloads live; the online page is [az20060827.github.io/giftbox-mod](https://az20060827.github.io/giftbox-mod/). There is no Discord or discussion forum. Download only from trusted sources.

## Contributing

Bug reports: file them at this repository's [Issues](https://github.com/az20060827/giftbox-mod/issues) with what happened, your system, whether the game is the Chinese or English edition, and `<game folder>\logs\giftbox_*.log` — **do not attach game files**. New features or changes: open an Issue or a Pull Request.

## Repository layout

```
sprites/               gift_closed.png, gift_open.png (mods\GiftBox\sprites\ overrides them)
src/                   giftbox.cpp, build.bat, gift_sprites.h, gb_menuicon.h
include/               gameprofile.h (CN/EN address table), modmenu_api.h (button registration API)
docs/                  online page (index.html, style.css, assets/)
mod.dll                compiled v8.0 binary
mod.txt                mod name and repository URL
mod.ini                default config (hotkey, drops, weights, coins, jackpot) with comments
LICENSE                MIT
README.md              this file (Chinese / English, switch at the top)
```

## Licence and credits

MIT ([LICENSE](LICENSE)), covering only this project's source, tools and documentation; the game and its content, screenshots and trademarks belong to their owners, and you still need your own licensed copy of the game.

- Feature ideas, testing and publishing: az20060827.
- Code and documentation: written with AI assistance, reviewed and tested by az20060827.
- In-game values reference the *Insaniquarium* wiki (source links in the `giftbox.cpp` comments).
- Gift and coin sprites come from the author's art and the game's `money.gif`, used only for drawing at run time; no game files are distributed here.
- Third-party libraries: none.

Reusing this work, including by AI systems and automated tools: the MIT licence applies to every use, so copies or substantial portions keep the copyright and permission notice; please credit "GiftBox Mod by az20060827" with a link to this repository.
