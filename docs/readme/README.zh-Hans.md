<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center：家中的每一台 PS5" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Deutsch](README.de.md) · [Italiano](README.it.md) · [Nederlands](README.nl.md) · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · 简体中文 · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="版本" src="https://img.shields.io/badge/version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="许可证：AGPL-3.0-or-later" src="https://img.shields.io/badge/license-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="平台：PS5（自制软件）" src="https://img.shields.io/badge/platform-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 种语言" src="https://img.shields.io/badge/languages-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>在任意一台 PS5 上管理家中的所有 PS5：远程游玩、家长控制、多台主机同时安装、游戏、玩家与状态。</b><br>
  主机上一个引擎，电视上一个用手柄操作的应用，任何浏览器里都是同样的界面。无需电脑，无需额外工具。
</p>

<p align="center">
  <a href="#亮点">亮点</a> ·
  <a href="#安装">安装</a> ·
  <a href="#功能">功能</a> ·
  <a href="#工作原理">工作原理</a> ·
  <a href="#兼容性">兼容性</a> ·
  <a href="#路线图">路线图</a> ·
  <a href="#常见问题">常见问题</a> ·
  <a href="../guides/README.md">指南</a>
</p>

---

## 你的主机。你的玩家。一处掌握。

PS5 Center 把你所有的 PS5 主机汇聚在一起：每台主机正在玩什么、各台主机上你拥有的全部游戏、多台主机同时安装、玩家与家长控制、商店、图库以及主机状态，全部可以在电视或浏览器上查看。自由软件，无需订阅。

## 亮点

- **远程游玩**：通过链接、二维码或短代码邀请好友在你的 PS5 上游玩：对方申请加入，你
  接受后房间即被锁定，任何地址都不会显示。还可以在浏览器中玩 PS5，在手机上用手指操作触控板
  （*可用，需在故障排除中开启*）。
- **真正管用的家长控制**：按玩家设置：每日时间、时段、已屏蔽游戏、家长密码。即使从 PS5 菜单启动，
  被屏蔽的游戏也会被关闭。额外时间在电视上申请，在手机上批准。
- **同时安装到多台 PS5**：一款游戏或一个 `.pkg`，勾选主机，跟踪每一项安装；处于关闭状态的主机
  会在重新开启后收到它。
- **一屏看遍全家**：每台 PS5 在玩什么、谁在玩、玩了多久，以及各自的存储和状态。
- **家庭回顾**：所有 PS5 的月度或年度回顾：游戏时间、玩家、奖杯、精彩时刻。
- **图库**：裁剪截图、剪辑视频，原文件始终不受影响。

## 为什么

一个家里有两三台 PS5，很快就会变成一道难题。哪台主机上有哪款游戏？这周谁玩了什么？下一次安装还有空间吗，放在哪个硬盘？另一台主机到底开着没有？答案分散在每台主机的各个菜单里。

PS5 Center 让你在任意一台主机上找到答案。它能发现网络中的其他主机，列出它们的游戏、硬盘和玩家，一次性把游戏或 `.pkg` 安装到多台主机，并留意游戏时间和家长规则，绝不打扰正在运行的游戏。

它是 **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)** 的姊妹应用，属于基于同一引擎打造的免费开源小工具家族（参见[组织主页](https://github.com/consolecenterstudio)）。两者是独立的应用：都能一步安装对方，并共享底层引擎。

> [!NOTE]
> **状态：首个公开版本。** 开发者的主机每天都在使用这款应用。下文标为*可用*的内容如今都能正常使用；标为*可用，需在故障排除中开启*的内容开启后同样可用；标为*试用*的内容默认关闭，可在**故障排除**中开启；标为*计划中*的内容尚未加入应用。

## 功能

<table>
<tr>
<td width="50%" valign="top">

### 你的 PS5 主机
- **所有主机一屏显示**：每张卡片显示正在玩的游戏、玩家、存储（内置、USB、扩展存储、M.2）的可用与总空间，以及*详情*按钮。
- **版本一目了然**：其他每台主机上安装的 PS5 Backup Center 和 PS5 Center 版本。
- **每台 PS5 的状态**：温度、风扇、负载和内存，通过*读取传感器*和*读取风扇*获取（*可用，需在故障排除中开启*，否则仅显示“传感器已关闭”），并提供 1 小时、24 小时或 7 天的曲线；开机时长，硬盘附带空间条。
- **风扇**：风扇阈值（60 至 80 °C），由 PS5 Center 自行设置（*试用*）；关闭后恢复出厂设置。
- **存储和文件夹**：主机的每个硬盘及其空间，以及可浏览的文件夹，只读。
- **游戏中**：游戏进行时显示：游戏、已运行时长、温度、风扇以及由 PS5 Center 测量的每秒帧数（*试用*）；可按需在电视上显示横幅（含时间和日期），提醒措辞谨慎，默认关闭。
- **引擎日志**：主机引擎的最新几行日志，最新的在前，可搜索；只读。

</td>
<td width="50%" valign="top">

### 游戏
- **所有游戏汇聚一处**：每台 PS5 的游戏，附游戏时间和上次备份；可搜索、排序，或只看一台主机。
- **封面网格**：大尺寸封面，并标出拥有该游戏的主机；列表视图依然保留。
- **视图始终可见**：游戏库、待备份、整理、游戏之夜，以标签形式显示在标题旁；按 □ 切换到下一个。
- **把游戏移到另一个硬盘**：先检查空间，可选择先备份存档；只有在复制经过校验后才会删除原文件。

</td>
</tr>
<tr>
<td valign="top">

### 随处安装
- **安装到多台 PS5**：选择一款游戏，勾选你的主机，在一个屏幕上跟踪每项安装；处于关闭状态的主机会在重新开启后收到游戏。可停止、重新开始，并保存报告。
- **把 `.pkg` 安装到另一台 PS5**：本机上的安装包，按大小从大到小排列，并显示对方的可用空间；复制经过校验后，由另一台主机进行安装。对方正在游戏时绝不进行。
- **商店**：游戏目录；对于来自其他来源的项目，*安装到这里*会显示为灰色并说明原因；*管理此项目*会把它交给商店并附上简单的回执，应用中不做任何更改。
- **Orbit 和 BlackBox 标签页**：它们下载的游戏，附封面和筛选：备份、移动、压缩、释放空间。不改动它们那边的任何内容。

</td>
<td valign="top">

### 玩家与家庭
- **玩家**：按天列出游戏时段，附时间、时长和账号；7 天和 30 天的总计；首页上以大封面显示*本周玩过*。
- **家长控制**：按玩家设置：每日时间、时段、已屏蔽游戏、屏幕提醒，每次更改都需输入家长密码。即使从 PS5 菜单启动，被屏蔽的游戏也会在 60 秒警告后被关闭。修改主机时钟骗不过计时器。
- **游戏前备份**：按玩家设置，默认关闭：游戏启动前，存档会被复制到 Backup Center 的存放位置；每 30 分钟最多一份，每款游戏每位玩家最多 5 份。
- **继续游玩，每台 PS5 都行**：每位玩家最近玩的游戏、所用的 PS5 及其存档状态；*继续…*可在本机或那台主机上启动。仅限游戏，绝不启动应用。
- **游戏之夜**：选择一款游戏和你的主机，查看缺少什么，在所有主机上启动，结束后查看回顾。启动游戏属于*试用*功能。
- **家庭回顾**：所有 PS5 的月度或年度回顾：游戏时间、游戏时段、游戏、每位玩家及其最爱的游戏、最长的一晚、奖杯和白金奖杯；最上方是最近一次游戏时段（游戏、时长、期间获得的奖杯）。
- **精彩时刻**：首次体验、白金奖杯和重要游戏时间里程碑的时间线，汇总所有 PS5。
- **额外时间**：玩家在电视上申请，家长在手机上批准或拒绝。

</td>
</tr>
<tr>
<td valign="top">

### 一起玩
- **邀请游玩**：链接、二维码或短代码；每位访客都需申请进入，你可以接受、拒绝、移除或屏蔽；房间可以锁定，任何地址都不会显示。
- **在网页中游玩**：*可用，需在故障排除中开启*：在浏览器中玩 PS5：*画质*（540p、720p 或 1080p，30 或 60 fps，码率）、*数据*（延迟、fps、码率、丢帧），在手机上还能用手指操作触控板。
- **连接质量**：每台主机显示极佳、良好、可玩或较弱，结束好友的游戏前会先询问。
- **观看另一台 PS5 的游戏**：*试用*：玩家可以接受或拒绝，绝不会占用其手柄；最多 4 位观众；连接较弱时可*以 540p 观看*。在网页上，游戏页面会显示画面；在电视上，画面将随 PS5 的解码器一同推出。

</td>
<td valign="top">

### 首页、图库、界面
- **首页**：正在玩什么、还有哪些待办、最新通知；按触控板可从任何位置返回。每个磁贴都可以隐藏，直到其内容发生变化。
- **通知**：弹出提示、L3 栏中的未读计数，有严重警报等待处理时显示*待办*卡片；每条通知都可以逐条标为已读或清除。如果缺少 Backup Center，会推荐一次。
- **新功能**：每次更新后，会有一个窗口展示本次更新的内容，只显示一次；有更新版本时会在首页和通知中告知。
- **电视上的图库**：截图和视频的缩略图，用 ← → 浏览全尺寸图片，HDR 转为 SDR 显示；视频会显示时长，并可在网页上播放。
- **图库 › 编辑**：把截图裁剪成新图片（1:1、4:3、9:16、16:9、缩放），把视频剪辑成新视频（网页上边播放边剪，电视上用手柄在时间轴上操作），并为副本重命名；原文件始终保持不变。
- **开始使用与设置**：首次安装时两款应用共用的首个画面，一个告诉你下一步该做什么的*开始使用*页面；设置 › 常规按自然顺序排列（语言、主题、声音、通知），主题以缩略图显示。
- **与 Backup Center 相同的操作**：L1 / R1 切换标签页，L3 打开完整的导航栏，□ 下一个视图，R3 设置；每个确认框中*取消*都排在最前。
- **电视与网页功能一致**：手机或电脑均可，阿拉伯语从右到左显示；**19 种语言**、8 种主题、声音。

</td>
</tr>
</table>

## 首页上的通知中心

首页显示每台主机正在玩什么、还有哪些待办、最新通知以及本周玩过的游戏。打开卡片即可查看相关的主机或游戏；隐藏某个磁贴，直到其内容发生变化。

## 快速导览

- **首页**：正在玩什么、待办卡片和通知。
- **家**：只显示你的 PS5 主机：存储、版本、状态、详情。
- **游戏**：每台主机上的每款游戏；游戏库、待备份、整理、游戏之夜。
- **玩家**：游戏时间、游戏时段和家长控制。
- **商店**：游戏目录、Orbit 和 BlackBox。
- **更新**：你所拥有项目的更新。
- **好友**：邀请和一起玩。
- **设置**（R3）：常规、声音、显示、行为、更新、网络、故障排除和关于。

## 截图

| 首页 | 家 | 游戏 |
|---|---|---|
| ![电视上的首页](../assets/screenshots/zh-Hans/tv-home.png) | ![电视上的家](../assets/screenshots/zh-Hans/tv-house.png) | ![电视上的游戏](../assets/screenshots/zh-Hans/tv-games.png) |
| **远程游玩** | **家长控制** | **安装到多台 PS5** |
| ![通过链接邀请](../assets/screenshots/zh-Hans/web-remote-play-invite.png) | ![某位玩家的规则](../assets/screenshots/zh-Hans/web-parental-controls.png) | ![安装游戏](../assets/screenshots/zh-Hans/web-install-several-step2.png) |
| **玩家** | **在浏览器中** | **在手机上** |
| ![电视上的玩家](../assets/screenshots/zh-Hans/tv-players.png) | ![浏览器中的首页](../assets/screenshots/zh-Hans/web-home.png) | ![手机上的首页](../assets/screenshots/zh-Hans/web-phone-home.png) |

更多内容见[媒体](../media.md)和[指南](../guides/README.md)。

## 工作原理

```
             ┌──────────────────────────── PS5 ───────────────────────────────┐
  TV app ───►│  Engine (payload, keeps running when the app is closed)        │◄─── Browser
 (PPSA99951) │   ├─ Consoles: discovery, cards, versions, health, disks       │     phone / PC
             │   ├─ Games and players: library, sessions, parental rules      │     port 52372
             │   ├─ Installs: multi-console jobs, .pkg, moves (verified)      │
             │   ├─ Store, gallery, notifications                             │
             │   └─ Same engine as PS5 Backup Center                          │
             └───────────────────┬────────────────────────┬────────────────────┘
                                 ▼                        ▼
                         Other PS5 consoles         USB · extended storage
```

- **引擎就是服务器。** 它在一个固定端口（52372）上同时提供 API 和网页。电视应用和你的浏览器一样，只是一个客户端：关闭它既不会停止网页界面，也不会中断正在进行的安装。
- **与 PS5 Backup Center 使用同一引擎。** 两款应用都运行在它之上；每款应用都能安装另一款，游戏前所做的备份会存放到 Backup Center 的存放位置。
- **自动识别已安装的商店。** Orbit 和 BlackBox 存在时会被识别；不会改动它们那边的任何内容。
- **绝不打扰正在运行的游戏。** 安装、移动和复制会等待，或先征求你的同意。

## 安装

> [!IMPORTANT]
> PS5 Center 是自制软件。它需要一台已经能够运行自制应用和有效载荷的 PS5。本项目不提供、不说明也不支持任何实现这一点的方法。

### 从 ProsperoStore 安装（*计划中*）
首个公开版本打上标签后，PS5 Center（`PPSA99951`）将提交到 ProsperoStore 所使用的社区目录 [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog)。之后，每次 GitHub 发布都会同步更新。

### 手动安装（*随首个公开版本提供*）
1. 从[最新版本](https://github.com/consolecenterstudio/ps5-center/releases/latest)下载 `PPSA99951.zip`，并核对其 SHA-256（随版本一同发布）。
2. 把 `PPSA99951` 文件夹复制到主机的自制软件文件夹，并用你常用的自制软件安装器进行注册。
3. 在主屏幕上启动 **PS5 Center**。应用会自行启动其引擎。
4. 在同一网络中的手机或电脑上打开 `http://<your-ps5-ip>:52372`，然后输入电视上显示的 6 位配对码。

### 更新
**设置 › 更新** 会检查新版本并进行安装。公开更新渠道将随首个 GitHub 版本开放。

## 兼容性

| 范围 | 状态 | 说明 |
|---|---|---|
| **PS5** | ✅ 可用 | 需要兼容的原生自制软件环境。应用绝不修改系统。 |
| 网络中的其他 PS5 主机 | ✅ 可用 | 卡片、游戏、硬盘、玩家、安装；处于关闭状态的主机会在重新开启后得到处理。 |
| 游戏和 `.pkg` 安装 | ✅ 可用 | 可同时安装到多台主机；在硬盘之间移动时会校验复制结果。 |
| Orbit · BlackBox | ✅ 可用 | 对它们那边只读；可在 PS5 Center 中备份、移动、压缩。 |
| 家长控制 | ✅ 可用 | 每日时间、时段、已屏蔽游戏、家长密码。 |
| 状态、历史、存储和文件夹 | ✅ 可用 | 1 小时、24 小时或 7 天的曲线；文件夹只读。 |
| 传感器和风扇（状态） | ✅ 可用，需在故障排除中开启 | 默认关闭：*读取传感器*、*读取风扇*。 |
| 风扇阈值 | 🧪 试用 | 默认关闭；由 PS5 Center 自行设置；关闭后恢复出厂设置。 |
| 游戏内每秒帧数 | 🧪 试用 | 默认关闭；由 PS5 Center 自行测量。 |
| 在网页中游玩 | ✅ 可用，需在故障排除中开启 | 默认关闭；画质、连接数据、触控板。 |
| 启动游戏 · 观看另一台 PS5 | 🧪 试用 | 默认关闭，在故障排除中开启。 |
| Switch | ✅ 显示配置 | 显示其设置，并提供直接调整的链接。 |

### 可搭配使用

| 工具 | PS5 Center 如何使用它 |
|---|---|
| PS5 Backup Center | 缺少时会推荐，一步即可安装；同一引擎；游戏前备份存档 |
| Orbit · BlackBox | 商店标签页显示它们下载的内容 |

## 技术栈

| 层 | 技术 |
|---|---|
| 引擎 | C++20、PS5 Payload SDK、LLVM/Clang。作为后台有效载荷运行；在端口 52372 上提供 HTTP API 和静态网页。与 PS5 Backup Center 共用。 |
| 电视应用 | C++20 原生 PS5 应用（`PPSA99951`），基于 ps5-native-app-boilerplate；自有渲染器，Inter 字体。 |
| 网页界面 | 原生 JavaScript、HTML 和 CSS：无框架、无构建步骤，由引擎提供。 |
| 网络 | BearSSL（HTTPS），来自 chiaki-ng 的 Remote Play 协议栈。 |
| 图像 | libwebp、stb_image、zlib。 |

## 路线图

**1.0 新增内容**：0.x 版本的全部功能：主机、游戏、多台 PS5 同时安装、玩家与家长控制、商店、图库、通知、一起玩。

**即将推出**：公开更新渠道；经过测试后，借助 PS5 的解码器在电视上显示*观看*画面；更多目前处于*试用*阶段的功能。

**产品家族**：PS5 Center 和 PS5 Backup Center 是两款独立的应用，各有自己的仓库和版本，基于同一引擎打造。

19 种语言、8 种主题和声音已经包含在 PS5 Center 中。

## 致谢与许可证

PS5 Center 是采用 **AGPL-3.0-or-later** 许可证的自由软件，因为网页内游玩和 Remote Play 配对基于 chiaki-ng（AGPL-3.0）；其姊妹应用 PS5 Backup Center 仍采用 GPL-3.0-or-later。它建立在以下项目的成果之上，谢谢你们。应用中的**设置 › 关于**里也有同样的列表。

| 项目 | 许可证 | 用途 |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | 电视应用的基础 |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | 库、头文件和工具链 |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | ELF 转换和应用签名 |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | 存档处理（共用引擎） |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | 游戏压缩和移动（共用引擎） |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Remote Play 配对和网页内游玩 |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | 主机指示灯的构想（/dev/icc_indicator）；未复用代码 |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | WebP 封面 |
| [zlib](https://zlib.net) | zlib | 缩略图压缩 |
| [stb_image](https://github.com/nothings/stb) | MIT / 公有领域 | 封面解码 |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | 界面字体 |
| [LLVM / Clang](https://llvm.org) | Apache-2.0（含 LLVM 例外条款） | 编译器 |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | PS4 / PS5 游戏名称 |
| [Prospero Patches](https://prosperopatches.com) | 公共服务 | 官方图标 |

**同样感谢** Orbit 和 BlackBox（商店的易用设计）以及 PS5 自制软件社区。

## 参与贡献

目前最有帮助的贡献是错误报告、翻译和经过测试的配置（几台主机、哪些硬盘）。请先阅读 [CONTRIBUTING.md](../../CONTRIBUTING.md)，然后提交一个[议题](https://github.com/consolecenterstudio/ps5-center/issues/new/choose)。安全问题：请参阅 [SECURITY.md](../../SECURITY.md)，请不要提交公开议题。

## 常见问题

<details><summary><b>它会损坏正在玩的游戏吗？</b></summary>

不会。安装、移动和复制绝不会针对正在进行的游戏执行；主机在游戏时绝不会安装 `.pkg`。移动操作只有在复制经过校验后才会删除原文件。
</details>

<details><summary><b>我还需要 PS5 Backup Center 吗？</b></summary>

不需要，PS5 Center 可以独立运行。如果缺少 Backup Center，PS5 Center 会推荐一次，并一步完成安装；只有*游戏前备份*才需要它。
</details>

<details><summary><b>孩子能绕过家长控制吗？</b></summary>

每次更改都需要输入家长密码，故障排除也不例外；*忘记密码*只能在电视上操作，并会在 24 小时后清除密码；修改主机时钟不会重置计时器；即使从 PS5 菜单启动，被屏蔽的游戏也会被关闭。
</details>

<details><summary><b>它会向我邀请的好友显示我的地址吗？</b></summary>

不会。邀请使用链接、二维码或短代码，任何地址都不会显示。每位访客都由你接受、拒绝、移除或屏蔽。
</details>

<details><summary><b>它真的免费吗？</b></summary>

是的，而且开源（AGPL-3.0-or-later）。没有任何功能需要付费解锁。
</details>

## 更新日志

每个版本及其带来的内容：[CHANGELOG.md](../../CHANGELOG.md)，与应用中**设置 › 新功能**的历史记录相同。

## 支持项目

PS5 Center 免费，并将一直免费：没有任何功能被锁定，所有人获得相同的功能和更新。它由一位独立开发者利用业余时间、在自己的主机上制作。如果它对你的家有帮助，你可以帮忙承担测试主机、硬盘和工具的费用。谢谢！应用内：右上角的 ♥，或 设置 › 支持本项目。

### 加密货币

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

只在每个地址标明的网络上发送，否则转账会丢失。Ko-fi 和 Patreon 即将推出。

### 礼物

想送点别的？欢迎礼品卡（PlayStation Store、Amazon、Steam）、赠送的订阅（AI 工具、API 额度、服务）或测试硬件。请将礼品码、赠送的订阅或心愿单链接发送给工作室：**consolecenterstudio@gmail.com**。请不要共享账号：这通常违反服务规则，对你也有风险。

### 待资助的项目

接下来的项目，**PS5 Connector**（用于 NAS、共享文件夹和云的连接器）以及更多目前处于*试用*阶段的功能，将拥有各自的目标和进度条，显示在这里和应用中（设置 › 待资助的项目）。

### 报告问题

错误和想法：[Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · 问题和感谢：[Discussions](https://github.com/consolecenterstudio/ps5-center/discussions)。给仓库点个 ⭐ 也很有帮助。

---

<p align="center">
  <sub>PS5 Center 是 Console Center Studio 的独立社区项目，与 Sony Interactive Entertainment 或 Nintendo 无关，也未获其认可。<br>
  “PlayStation”、“PS5”、“PS4”和“Nintendo Switch”是其各自所有者的商标。</sub>
</p>
