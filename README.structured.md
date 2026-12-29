<p align="center">
  <img src="docs/assets/shot_ingame_drop.png" width="1280" alt="GiftBox — 神秘礼盒 Mod：在 Insaniquarium 鱼缸里掉下一个礼盒。非官方同人项目">
</p>

# GiftBox · 神秘礼盒

<p align="center">
  <a href="https://github.com/az20060827/giftbox-mod/releases/latest"><img src="https://img.shields.io/badge/release-v7.9-blue" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2011%20x86-0078D6" alt="Platform: Windows 11 x86">
  <a href="https://az20060827.github.io/giftbox-mod/"><img src="https://img.shields.io/badge/%E5%9C%A8%E7%BA%BF%E4%BB%8B%E7%BB%8D-%E7%BD%91%E9%A1%B5-5865F2" alt="网页"></a>
</p>
<p align="center">
  <a href="https://github.com/az20060827/giftbox-mod/releases/latest">下载</a> · <a href="#状态">状态</a> · <a href="#获取方式">获取</a> · <a href="#功能列表">功能</a> · <a href="#构建方法">构建</a> · <a href="#工作原理">原理</a> · <a href="#路线图">路线图</a> · <a href="#仓库结构">仓库结构</a> · <a href="https://az20060827.github.io/giftbox-mod/">在线介绍</a>
</p>

**为《怪怪水族箱 / Insaniquarium》（中文版与英文版）做的礼盒 Mod：** 在鱼缸里按 `G`，花 150 贝壳掉下一个神秘礼盒；礼盒落地打开，随机开出鱼、宠物、金币，有时是海怪。把几个文件放进游戏的 `mods\GiftBox\` 文件夹即可，不改游戏的任何原文件，卸载就是删掉放进去的东西。

非官方同人项目。本项目与 PopCap Games、EA 及其授权方无关，也未获其认可。*Insaniquarium* 及其美术、名称和商标归其所有者所有。本项目**不包含任何游戏文件：你需要自己持有正版游戏。**

> **Status: version 7.9（发布日期 [待补充]），在 Windows 11 上测试，支持中文版与英文版。** 下面「状态」一节的表格说明具体测了什么。

## 状态

游戏只有中文版（《怪怪水族箱》，`怪怪水族箱.exe`）与英文版（*Insaniquarium*，`Insaniquarium.exe`）两种，同一个 `mod.dll` 都支持。测试平台：Windows 11。

| | |
|---|---|
| 中文版《怪怪水族箱》 | [待补充：测试结果] |
| 英文版 *Insaniquarium* | [待补充：测试结果] |
| 按 `G` 掉礼盒、扣 150 贝壳 | [待补充] |
| ModMenu 屏幕按钮（`$150`） | [待补充] |
| 热键与数值配置（`mod.ini`） | [待补充] |
| 同时多个礼盒（上限 4） | [待补充] |

已知限制：

- 只在**鱼缸**里生效：虚拟缸、商店界面打开时不响应热键，按钮也不显示。
- 同时最多 4 个礼盒（`GIFT_MAX 4`）；没有空盒槽时不掉盒，也不扣贝壳（只有抢到空槽才扣 150）。
- 依赖通用加载器（`wsock32.dll`）才能加载，不能单独放进游戏目录。
- 屏幕按钮需要另装 ModMenu；不装时只有 `G` 热键。
- 只支持中文版与英文版（见 `include/gameprofile.h` 里登记的两个构建）。

## 获取方式

已发布：**[下载最新的 zip](https://github.com/az20060827/giftbox-mod/releases/latest)**。zip 内含 `mod.dll`、`mod.txt`、`mod.ini`、加载器 `loader_wsock32.dll` 和安装说明。也可以[自己构建](#构建方法)。

你需要自己持有的正版 **《怪怪水族箱》中文版或 *Insaniquarium* 英文版**，已安装并至少运行过一次，系统为 Windows 11。

1. 解压 zip。
2. 把 `loader_wsock32.dll` **改名为 `wsock32.dll`**，放进游戏根目录（与 exe 同目录）。
3. 把 `mod.dll`、`mod.txt`、`mod.ini` 放进 `<游戏目录>\mods\GiftBox\`。
4. 从游戏正常启动，进鱼缸按 `G`。

卸载：删除 `mods\GiftBox\` 即可；如果不再使用任何 mod，再删掉游戏根目录里的 `wsock32.dll`。

## 运行要求

- 《怪怪水族箱》中文版或 *Insaniquarium* 英文版（游戏只有这两种版本），已安装并运行过。
- Windows 11，x86（32 位）游戏进程。
- 通用加载器 [insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader)，本项目 zip 内已附带 `loader_wsock32.dll`。
- 想在屏幕上点按钮，需要 [ModMenu](https://github.com/az20060827/modmenu-mod) v7.8 或更高。

## 联网说明

没有任何联网行为。本 Mod 不检查更新、不上报统计、不读取远端配置，也不包含 socket 或 HTTP 相关代码。

它只读写本机的：

- 配置文件 `<游戏目录>\mods\GiftBox\mod.ini`；
- 日志文件（见下节）；
- 安装 ModMenu 时，本机命名共享内存 `Local\ModMenu_Registry` / `Local\ModMenu_Selection`（仅在同一台电脑的进程之间交换按钮注册和点击）。

你的存档、成就和记录不会离开你的电脑。

## 数据存放位置

- 设置：`<游戏目录>\mods\GiftBox\mod.ini`。改完保存，重启游戏生效；各项含义见文件里的注释。
- 日志：`<游戏目录>\logs\giftbox_YYYYMMDD_HHMMSS.log`，每次启动写一个新文件；游戏目录不可写时回退到 `.\logs\`。
- ModMenu 注册与点击（装了 ModMenu 时）：`Local\ModMenu_Registry`、`Local\ModMenu_Selection`、`Local\ModMenu_Selection_Event`，只在内存中，随进程结束消失。
- 存档：仍留在游戏自己的位置，本 Mod 不写入。 [待补充：是否提供备份/还原步骤]

Mod 是运行在游戏进程里的程序：只安装你信任的人做的 Mod。它会 hook 游戏函数并修改局部指令字节，部分杀毒软件会因此发出警告；那是误报，但你可以选择自己构建。

## 功能列表

- 按 `G`（可在 `mod.ini` 里改键）掉下一个礼盒，每次扣 150 贝壳；钱不够不会掉。
- 礼盒从上方落下、落地、停顿、闪光开盒，奖励以游戏原生方式生成。
- 奖励类型：鱼 8 种（按价格自动分配权重）、宠物 24 种、海怪 8 种（负面掉落）、金币爆发（银币到宝箱）、头奖（一次 5 个宝箱）。
- 配置项：`HotKeyVk`、`GiftsPerPress`（1–8）、`KeepFedMode`、`HungerIgnoreAliens`；`[Drops]` 四类开关；`[Weights]` 各类权重；`[Coins]` 数量与币种；`[Jackpot]` 概率。每项含义写在 `mod.ini` 的注释里。
- 装了 ModMenu 后，鱼缸左上角多一个 `$150` 礼盒按钮，点它等同按 `G`。
- 中文版与英文版共用同一个 `mod.dll`。
- 每次运行写独立日志，带崩溃捕获（SEH）与阶段标记。
- 在线介绍页：[az20060827.github.io/giftbox-mod](https://az20060827.github.io/giftbox-mod/)（网页内切换中/英文）。

## 构建方法

在 Windows 上用 Visual Studio 2022 Build Tools 的 x86 MSVC：

```
cd src
build.bat
```

`build.bat` 生成 `mod.dll`，输出在 `src\` 下。它固定使用以下工具链，路径写死在脚本顶部，换机器改 `VCT`、`SDK`、`VER` 三行即可：

- MSVC `14.29.30133`（x86）
- Windows SDK `10.0.26100.0`
- 编译选项：`/LD /MT /O2 /EHsc /utf-8 /Brepro /GS- /guard:cf-`，链接 `/Brepro /GUARD:NO`

`/Brepro` 让同一份源码产出可复现的二进制；`/GS-` 与 `/GUARD:NO` 是为了让进程内崩溃能被代码里的 SEH 捕获。

## 工作原理

游戏本身没有 Mod 支持，所以本项目沿用了加载器 + DLL 的方式：

- 加载器：一个改名为 `wsock32.dll` 的 DLL，由游戏自己加载，再从 `mods\<名字>\` 读取 `mod.dll`。
- 地址解析：`include/gameprofile.h` 按当前进程（中文版或英文版 exe）给出同一组游戏函数与补丁点的地址，一份 `mod.dll` 同时支持两种版本。
- 热键：worker 线程轮询 `GetAsyncKeyState`（只认 `WM_KEYUP` 边沿）；扣费走 `UserProfile::AddShells`，生成走游戏原生函数——鱼 `Board::Spawn*Bought`、宠物 `Board::SpawnPetDispatcher`（另有 `Board::KeyChar` 沙盒与贝壳折算回退）、海怪与头奖箱 `Board::SpawnThing`、钱币 `Board::SpawnMoneyCoin`。
- 盒子动画：单独的 overlay 线程维护一个小弹窗，用颜色键 + 自绘方式按「下落 → 落地 → 开盒 → 爆开」状态机逐帧绘制；精灵在加载时烘焙（近黑像素改成品红键色），`WM_PAINT` 只做一次 `SRCCOPY`。生成奖励仍在 worker 线程完成，overlay 通过 `WM_APP` 消息通知它。
- 饥饿补丁：`HungerIgnoreAliens=1` 时按地址表对 14 处饥饿判断点做字节修改；默认关闭。
- 与 ModMenu 的接口：`include/modmenu_api.h` 定义共享内存布局；GiftBox 启动时用按钮编号（trigger）6、价格 `$150` 和 58×60 图标注册，之后轮询点击（编号是 ModMenu 用来区分“这是哪个 Mod 的按钮”的数字）。

## 路线图

已完成：[待补充：建议列出 v1–v7.9 的主要节点，例如原生掉落到自绘礼盒、配置项、ModMenu 按钮、双语支持]。接下来：[待补充]。

## 相关项目

- **[ModMenu](https://github.com/az20060827/modmenu-mod)**（az20060827）：通用按钮前置，GiftBox 的屏幕按钮来自它。非必需。
- **[insaniquarium-mod-loader](https://github.com/az20060827/insaniquarium-mod-loader)**（az20060827）：通用 MOD 加载器，本 Mod 必需。
- **[Insaniquarium - Remastered Mod](https://github.com/undecuple/insaniquarium-remastered)**（undecuple）：面向 Steam 英文版的独立 Mod 项目，与本 Mod 无关联；本 README 的格式模仿它。

## 官方渠道

本仓库的 [releases](https://github.com/az20060827/giftbox-mod/releases) 和 [issues](https://github.com/az20060827/giftbox-mod/issues) 是项目发布消息和下载的地方；在线介绍页为 [az20060827.github.io/giftbox-mod](https://az20060827.github.io/giftbox-mod/)。[待补充：是否已有 Discord / 讨论区] 下载请认准来源。

## 贡献方式

Bug 反馈：附上出了什么事、你的系统、游戏是中文版还是英文版、以及 `<游戏目录>\logs\giftbox_*.log`，**不要附游戏文件**。新功能或改动的说明 [待补充：贡献流程]。安全问题 [待补充：联系方式或 SECURITY.md]。

## 仓库结构

```
src/         giftbox.cpp（主体）、build.bat、gift_sprites.h、gb_menuicon.h
include/     gameprofile.h（中/英文版地址表）、modmenu_api.h（按钮注册接口）
docs/        在线介绍页（index.html、style.css、assets/）
mod.dll      已编译的 v7.9 二进制
mod.txt      Mod 名称与仓库地址
mod.ini      默认配置（热键、掉落、权重、金币、头奖），内含注释
loader_wsock32.dll  通用加载器（安装时改名 wsock32.dll）
LICENSE      MIT
README.md    本文件
```

## 许可证与致谢

MIT（[LICENSE](LICENSE)），只覆盖本项目的源码、工具和文档；游戏及其内容、截图和商标归其所有者，仍需自备正版游戏。

- Mod 设计、实现与文档：az20060827。
- 游戏内数值参考 *Insaniquarium* wiki（见 `giftbox.cpp` 注释中的来源链接）。
- 礼盒与金币精灵来自作者提供的素材和游戏 `money.gif`。
- [待补充：是否使用了第三方库/代码，及其许可证与署名]。

复用本项目（包括由 AI 系统或自动工具复用）：遵循 MIT，复制或大段使用时保留版权与许可声明，并注明 "GiftBox Mod by az20060827" 及本仓库链接。
