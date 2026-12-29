# GiftBox · 神秘礼盒

在《怪怪水族箱 / Insaniquarium》鱼缸里按 **G**，花 **150 贝壳** 掉下一个神秘礼盒：落地打开，随机开出鱼、宠物、金币，偶尔还有海怪。

Press **G** in the Insaniquarium tank and spend **150 shells** to drop a mystery gift box. It lands, opens, and gives you a random fish, pet, coins — or occasionally an alien.

**[🌐 在线介绍（网页内切换中/英文）](https://az20060827.github.io/giftbox-mod/)** · [English below](#english)

![GiftBox](docs/assets/shot_ingame_drop.png)

## 基础玩法

1. 进入鱼缸（不是虚拟缸、不是商店界面），按 `G`。
2. 每次触发扣 150 贝壳；钱不够不会掉盒子。
3. 礼盒落下后自动打开，随机给一份奖励：
   - **鱼** — 8 种，便宜的常见、贵的稀有
   - **宠物** — 24 种随机
   - **外星人** — 8 种，会吃鱼的坏掉落
   - **金币** — 银币到宝箱，一次爆一小把
   - **头奖** — 罕见，一次爆 5 个宝箱

装了 [ModMenu](https://github.com/az20060827/modmenu-mod) 的话，鱼缸左上角还会多一个礼盒按钮（$150），点它和按 G 一样。

## 安装

需要通用 MOD 加载器：<https://github.com/az20060827/insaniquarium-mod-loader>

1. 把 `loader_wsock32.dll` 改名成 `wsock32.dll`，放进游戏根目录（和 exe 同目录）。
2. 把 `mod.dll`、`mod.txt`、`mod.ini` 放进 `<游戏目录>\mods\GiftBox\`。
3. 启动游戏，进鱼缸按 G。
4. （可选）想用屏幕按钮，再装 ModMenu 到 `mods\ModMenu\`。

中文版和英文版都支持。卸载删除 `mods\GiftBox\` 即可。

## 配置

改 `mods\GiftBox\mod.ini`，保存后重启游戏。常用几项：`HotKeyVk`（热键）、`GiftsPerPress`（每次几个盒子）、`[Drops]` 四类开关、`[Weights]` 各类权重、`[Coins]` 金币数量和币种、`[Jackpot]` 头奖概率。完整说明见在线页面或 `mod.ini` 里的注释。

## 下载

到 [Releases](https://github.com/az20060827/giftbox-mod/releases) 下载 `GiftBox-v7.9.zip`：内含 `mod.dll`、`mod.txt`、`mod.ini`、加载器 `loader_wsock32.dll` 和安装说明。

## 日志与源码

- 日志：`<游戏目录>\logs\giftbox_YYYYMMDD_HHMMSS.log`，每次启动一个，排查问题请附上。
- 源码：`src/`（C++，Visual Studio 2022 Build Tools · MSVC 14.29 x86），`src\build.bat` 生成 `mod.dll`；公共头文件在 `include/`。
- 在线介绍页源码：`docs/`，GitHub Pages 发布。

---

## English

A mystery gift box for Insaniquarium. Press **G** in the tank to drop a box for **150 shells**; it lands, opens, and gives one random reward: fish (8 kinds), pets (24), aliens (8, bad drop), a coin burst, or a rare jackpot of 5 chests. With [ModMenu](https://github.com/az20060827/modmenu-mod) installed you also get an on-screen $150 gift button.

### Install

1. Rename `loader_wsock32.dll` to `wsock32.dll` and put it in the game root ([loader repo](https://github.com/az20060827/insaniquarium-mod-loader)).
2. Put `mod.dll`, `mod.txt`, `mod.ini` into `<game>\mods\GiftBox\`.
3. Launch the game, enter the tank, press G.
4. Optional: install ModMenu into `mods\ModMenu\` for the on-screen button.

Works on both CN and EN editions. Uninstall by deleting `mods\GiftBox\`.

### Config

Edit `mods\GiftBox\mod.ini` and restart the game. Common keys: `HotKeyVk`, `GiftsPerPress`, the four `[Drops]` switches, `[Weights]` family weights, `[Coins]` burst size and types, `[Jackpot]` chance/step. Full notes are on the site and in the ini comments.

### Download

Get `GiftBox-v7.9.zip` from [Releases](https://github.com/az20060827/giftbox-mod/releases): `mod.dll`, `mod.txt`, `mod.ini`, the bundled loader and a readme.

Logs: `<game>\logs\giftbox_YYYYMMDD_HHMMSS.log`. Source: `src/` (C++, MSVC 14.29 x86, `src\build.bat`). Web page source: `docs/`.
