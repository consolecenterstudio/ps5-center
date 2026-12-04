<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center：家中的每一台 PS5" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Deutsch](README.de.md) · [Italiano](README.it.md) · [Nederlands](README.nl.md) · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · 繁體中文 · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="版本" src="https://img.shields.io/badge/version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="授權條款：AGPL-3.0-or-later" src="https://img.shields.io/badge/license-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="平台：PS5（自製軟體）" src="https://img.shields.io/badge/platform-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 種語言" src="https://img.shields.io/badge/languages-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>在任何一台 PS5 上管理家中所有的 PS5：遠端遊玩、家長監護、多台主機同時安裝、遊戲、玩家與狀態。</b><br>
  主機上一個引擎，電視上一個用控制器操作的應用程式，任何瀏覽器裡都是相同的介面。不需要電腦，也不需要額外工具。
</p>

<p align="center">
  <a href="#重點特色">重點特色</a> ·
  <a href="#安裝">安裝</a> ·
  <a href="#功能">功能</a> ·
  <a href="#運作方式">運作方式</a> ·
  <a href="#相容性">相容性</a> ·
  <a href="#發展藍圖">發展藍圖</a> ·
  <a href="#常見問題">常見問題</a> ·
  <a href="../guides/README.md">指南</a>
</p>

---

## 你的主機。你的玩家。一處掌握。

PS5 Center 把你所有的 PS5 主機集中在一起：每台主機正在玩什麼、各台主機上你擁有的所有遊戲、多台主機同時安裝、玩家與家長監護、商店、圖庫以及主機狀態，全都能在電視或瀏覽器上查看。自由軟體，不需訂閱。

## 重點特色

- **遠端遊玩**：透過連結、QR 碼或短代碼邀請好友在你的 PS5 上遊玩：對方提出加入要求，你
  接受後房間隨即鎖定，任何位址都不會顯示。也可以在瀏覽器中玩 PS5，在手機上用手指操作觸控板
  （*可用，需在疑難排解中開啟*）。
- **真正管用的家長監護**：依玩家設定：每日時間、時段、已封鎖遊戲、家長密碼。即使從 PS5 選單啟動，
  被封鎖的遊戲也會被關閉。額外時間在電視上提出要求，在手機上核准。
- **同時安裝到多台 PS5**：一款遊戲或一個 `.pkg`，勾選主機，追蹤每一項安裝；處於關機狀態的主機
  會在重新開機後收到它。
- **一個畫面看遍全家**：每台 PS5 在玩什麼、誰在玩、玩了多久，以及各自的儲存空間與狀態。
- **家庭回顧**：所有 PS5 的每月或每年回顧：遊戲時間、玩家、獎盃、精彩時刻。
- **圖庫**：裁剪擷圖、修剪影片，原始檔案始終不受影響。

## 為什麼

一個家裡有兩三台 PS5，很快就會變成一道難題。哪台主機上有哪款遊戲？這週誰玩了什麼？下一次安裝還有空間嗎，要放在哪顆硬碟？另一台主機到底有沒有開？答案分散在每台主機的各個選單裡。

PS5 Center 讓你在任何一台主機上找到答案。它會發現網路中的其他主機，列出它們的遊戲、硬碟和玩家，一次把遊戲或 `.pkg` 安裝到多台主機，並留意遊戲時間和家長規則，絕不干擾正在執行的遊戲。

它是 **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)** 的姊妹應用程式，屬於以同一個引擎打造的免費開放原始碼小工具家族（請參閱[組織簡介](https://github.com/consolecenterstudio)）。兩者是各自獨立的應用程式：都能一步安裝對方，並共用底層引擎。

> [!NOTE]
> **狀態：首個公開版本。** 開發者的主機每天都在使用這款應用程式。下方標示為*可用*的內容現在都能正常使用；標示為*可用，需在疑難排解中開啟*的內容開啟後同樣可用；標示為*試用*的內容預設關閉，可在**疑難排解**中開啟；標示為*規劃中*的內容尚未加入應用程式。

## 功能

<table>
<tr>
<td width="50%" valign="top">

### 你的 PS5 主機
- **所有主機一個畫面呈現**：每張卡片顯示正在玩的遊戲、玩家、儲存空間（內建、USB、延伸儲存空間、M.2）的可用與總容量，以及*詳細資料*按鈕。
- **版本一目了然**：其他每台主機上安裝的 PS5 Backup Center 和 PS5 Center 版本。
- **每台 PS5 的狀態**：溫度、風扇、負載和記憶體，透過*讀取感測器*和*讀取風扇*取得（*可用，需在疑難排解中開啟*，否則僅顯示「感測器已關閉」），並提供 1 小時、24 小時或 7 天的曲線；開機時間，硬碟附有空間列。
- **風扇**：風扇門檻（60 至 80 °C），由 PS5 Center 自行設定（*試用*）；關閉後恢復原廠設定。
- **儲存空間與資料夾**：主機的每顆硬碟及其空間，以及可瀏覽的資料夾，唯讀。
- **遊戲中**：遊戲進行時顯示：遊戲、已執行時間、溫度、風扇以及由 PS5 Center 測量的每秒影格數（*試用*）；可依需求在電視上顯示橫幅（含時間和日期），提醒用語謹慎，預設關閉。
- **引擎紀錄**：主機引擎最新的幾行紀錄，最新的在前，可搜尋；唯讀。

</td>
<td width="50%" valign="top">

### 遊戲
- **所有遊戲集中一處**：每台 PS5 的遊戲，附遊戲時間和上次備份；可搜尋、排序，或只看一台主機。
- **封面格狀檢視**：大尺寸封面，並標示擁有該遊戲的主機；清單檢視依然保留。
- **檢視方式隨時可見**：遊戲庫、待備份、整理、遊戲之夜，以標籤形式顯示在標題旁；按 □ 切換到下一個。
- **把遊戲移到另一顆硬碟**：先檢查空間，可選擇先備份存檔；只有在複製經過驗證後才會刪除原始檔案。

</td>
</tr>
<tr>
<td valign="top">

### 隨處安裝
- **安裝到多台 PS5**：選擇一款遊戲，勾選你的主機，在一個畫面上追蹤每項安裝；處於關機狀態的主機會在重新開機後收到遊戲。可停止、重新開始，並儲存報告。
- **把 `.pkg` 安裝到另一台 PS5**：本機上的安裝包，依大小由大到小排列，並顯示對方的可用空間；複製經過驗證後，由另一台主機進行安裝。對方正在遊戲時絕不進行。
- **商店**：遊戲目錄；對於來自其他來源的項目，*安裝到這裡*會顯示為灰色並說明原因；*管理此項目*會將它交給商店並附上簡單的收據，應用程式中不做任何變更。
- **Orbit 和 BlackBox 分頁**：它們下載的遊戲，附封面和篩選條件：備份、移動、壓縮、釋放空間。不會變更它們那邊的任何內容。

</td>
<td valign="top">

### 玩家與家庭
- **玩家**：依日期列出遊戲時段，附時間、長度和帳號；7 天和 30 天的總計；首頁上以大封面顯示*本週玩過*。
- **家長監護**：依玩家設定：每日時間、時段、已封鎖遊戲、螢幕提醒，每次變更都需輸入家長密碼。即使從 PS5 選單啟動，被封鎖的遊戲也會在 60 秒警告後被關閉。修改主機時鐘騙不過計時器。
- **遊戲前備份**：依玩家設定，預設關閉：遊戲啟動前，存檔會被複製到 Backup Center 的存放位置；每 30 分鐘最多一份，每款遊戲每位玩家最多 5 份。
- **繼續遊玩，每台 PS5 都行**：每位玩家最近玩的遊戲、所用的 PS5 及其存檔狀態；*繼續…*可在本機或那台主機上啟動。僅限遊戲，絕不啟動應用程式。
- **遊戲之夜**：選擇一款遊戲和你的主機，查看缺少什麼，在所有主機上啟動，結束後查看回顧。啟動遊戲屬於*試用*功能。
- **家庭回顧**：所有 PS5 的每月或每年回顧：遊戲時間、遊戲時段、遊戲、每位玩家及其最愛的遊戲、最長的一晚、獎盃和白金獎盃；最上方是最近一次遊戲時段（遊戲、長度、期間獲得的獎盃）。
- **精彩時刻**：首次體驗、白金獎盃和重要遊戲時間里程碑的時間軸，彙整所有 PS5。
- **額外時間**：玩家在電視上提出要求，家長在手機上核准或拒絕。

</td>
</tr>
<tr>
<td valign="top">

### 一起玩
- **邀請遊玩**：連結、QR 碼或短代碼；每位訪客都需提出加入要求，你可以接受、拒絕、移除或封鎖；房間可以鎖定，任何位址都不會顯示。
- **在網頁中遊玩**：*可用，需在疑難排解中開啟*：在瀏覽器中玩 PS5：*畫質*（540p、720p 或 1080p，30 或 60 fps，位元率）、*數據*（延遲、fps、位元率、遺失影格），在手機上還能用手指操作觸控板。
- **連線品質**：每台主機顯示極佳、良好、可玩或較弱，結束好友的遊戲前會先詢問。
- **觀看另一台 PS5 的遊戲**：*試用*：玩家可以接受或拒絕，絕不會佔用其控制器；最多 4 位觀眾；連線較弱時可*以 540p 觀看*。在網頁上，遊戲頁面會顯示畫面；在電視上，畫面將隨 PS5 的解碼器一同推出。

</td>
<td valign="top">

### 首頁、圖庫、介面
- **首頁**：正在玩什麼、還有哪些待辦、最新通知；按觸控板可從任何地方返回。每個方塊都可以隱藏，直到其內容有所變化。
- **通知**：彈出提示、L3 列中的未讀計數，有嚴重警示等待處理時顯示*待辦*卡片；每則通知都能逐一標示為已讀或清除。如果缺少 Backup Center，會推薦一次。
- **新功能**：每次更新後，會有一個視窗介紹本次更新的內容，只顯示一次；有更新的版本時會在首頁和通知中告知。
- **電視上的圖庫**：擷圖和影片的縮圖，用 ← → 瀏覽全尺寸圖片，HDR 轉為 SDR 顯示；影片會顯示長度，並可在網頁上播放。
- **圖庫 › 編輯**：把擷圖裁剪成新圖片（1:1、4:3、9:16、16:9、縮放），把影片修剪成新影片（網頁上邊播放邊修剪，電視上用控制器在時間軸上操作），並為副本重新命名；原始檔案始終保持不變。
- **開始使用與設定**：首次安裝時兩款應用程式共用的第一個畫面，一個告訴你下一步該做什麼的*開始使用*頁面；設定 › 一般依自然順序排列（語言、主題、聲音、通知），主題以縮圖顯示。
- **與 Backup Center 相同的操作**：L1 / R1 切換分頁，L3 開啟完整的導覽列，□ 下一個檢視，R3 設定；每個確認視窗中*取消*都排在最前面。
- **電視與網頁功能一致**：手機或電腦皆可，阿拉伯文由右至左顯示；**19 種語言**、8 種主題、聲音。

</td>
</tr>
</table>

## 首頁上的通知中心

首頁顯示每台主機正在玩什麼、還有哪些待辦、最新通知以及本週玩過的遊戲。開啟卡片即可查看相關的主機或遊戲；隱藏某個方塊，直到其內容有所變化。

## 快速導覽

- **首頁**：正在玩什麼、待辦卡片和通知。
- **家**：只顯示你的 PS5 主機：儲存空間、版本、狀態、詳細資料。
- **遊戲**：每台主機上的每款遊戲；遊戲庫、待備份、整理、遊戲之夜。
- **玩家**：遊戲時間、遊戲時段和家長監護。
- **商店**：遊戲目錄、Orbit 和 BlackBox。
- **更新**：你所擁有項目的更新。
- **好友**：邀請和一起玩。
- **設定**（R3）：一般、聲音、顯示、行為、更新、網路、疑難排解和關於。

## 螢幕擷圖

| 首頁 | 家 | 遊戲 |
|---|---|---|
| ![電視上的首頁](../assets/screenshots/zh-Hant/tv-home.png) | ![電視上的家](../assets/screenshots/zh-Hant/tv-house.png) | ![電視上的遊戲](../assets/screenshots/zh-Hant/tv-games.png) |
| **遠端遊玩** | **家長監護** | **安裝到多台 PS5** |
| ![透過連結邀請](../assets/screenshots/zh-Hant/web-remote-play-invite.png) | ![某位玩家的規則](../assets/screenshots/zh-Hant/web-parental-controls.png) | ![安裝遊戲](../assets/screenshots/zh-Hant/web-install-several-step2.png) |
| **玩家** | **在瀏覽器中** | **在手機上** |
| ![電視上的玩家](../assets/screenshots/zh-Hant/tv-players.png) | ![瀏覽器中的首頁](../assets/screenshots/zh-Hant/web-home.png) | ![手機上的首頁](../assets/screenshots/zh-Hant/web-phone-home.png) |

更多內容請見[媒體](../media.md)和[指南](../guides/README.md)。

## 運作方式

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

- **引擎就是伺服器。** 它在一個固定連接埠（52372）上同時提供 API 和網頁。電視應用程式和你的瀏覽器一樣，只是一個用戶端：關閉它既不會停止網頁介面，也不會中斷進行中的安裝。
- **與 PS5 Backup Center 使用同一個引擎。** 兩款應用程式都在它之上執行；每款應用程式都能安裝另一款，遊戲前所做的備份會存放到 Backup Center 的存放位置。
- **自動偵測已安裝的商店。** Orbit 和 BlackBox 存在時會被辨識；不會變更它們那邊的任何內容。
- **絕不干擾正在執行的遊戲。** 安裝、移動和複製會等待，或先徵求你的同意。

## 安裝

> [!IMPORTANT]
> PS5 Center 是自製軟體。它需要一台已經能夠執行自製應用程式和酬載的 PS5。本專案不提供、不說明也不支援任何達成這一點的方法。

### 從 ProsperoStore 安裝（*規劃中*）
首個公開版本加上標籤後，PS5 Center（`PPSA99951`）將提交到 ProsperoStore 所使用的社群目錄 [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog)。之後，每次 GitHub 發布都會同步更新。

### 手動安裝（*隨首個公開版本提供*）
1. 從[最新版本](https://github.com/consolecenterstudio/ps5-center/releases/latest)下載 `PPSA99951.zip`，並核對其 SHA-256（隨版本一同發布）。
2. 將 `PPSA99951` 資料夾複製到主機的自製軟體資料夾，並用你慣用的自製軟體安裝程式進行註冊。
3. 在主畫面上啟動 **PS5 Center**。應用程式會自行啟動其引擎。
4. 在同一網路中的手機或電腦上開啟 `http://<your-ps5-ip>:52372`，然後輸入電視上顯示的 6 位數配對碼。

### 更新
**設定 › 更新** 會檢查新版本並進行安裝。公開更新管道將隨首個 GitHub 版本開放。

## 相容性

| 範圍 | 狀態 | 說明 |
|---|---|---|
| **PS5** | ✅ 可用 | 需要相容的原生自製軟體環境。應用程式絕不修改系統。 |
| 網路中的其他 PS5 主機 | ✅ 可用 | 卡片、遊戲、硬碟、玩家、安裝；處於關機狀態的主機會在重新開機後獲得處理。 |
| 遊戲和 `.pkg` 安裝 | ✅ 可用 | 可同時安裝到多台主機；在硬碟之間移動時會驗證複製結果。 |
| Orbit · BlackBox | ✅ 可用 | 對它們那邊唯讀；可在 PS5 Center 中備份、移動、壓縮。 |
| 家長監護 | ✅ 可用 | 每日時間、時段、已封鎖遊戲、家長密碼。 |
| 狀態、歷史、儲存空間與資料夾 | ✅ 可用 | 1 小時、24 小時或 7 天的曲線；資料夾唯讀。 |
| 感測器和風扇（狀態） | ✅ 可用，需在疑難排解中開啟 | 預設關閉：*讀取感測器*、*讀取風扇*。 |
| 風扇門檻 | 🧪 試用 | 預設關閉；由 PS5 Center 自行設定；關閉後恢復原廠設定。 |
| 遊戲內每秒影格數 | 🧪 試用 | 預設關閉；由 PS5 Center 自行測量。 |
| 在網頁中遊玩 | ✅ 可用，需在疑難排解中開啟 | 預設關閉；畫質、連線數據、觸控板。 |
| 啟動遊戲 · 觀看另一台 PS5 | 🧪 試用 | 預設關閉，在疑難排解中開啟。 |
| Switch | ✅ 顯示設定 | 顯示其設定，並提供直接調整的連結。 |

### 可搭配使用

| 工具 | PS5 Center 如何運用它 |
|---|---|
| PS5 Backup Center | 缺少時會推薦，一步即可安裝；同一個引擎；遊戲前備份存檔 |
| Orbit · BlackBox | 商店分頁顯示它們下載的內容 |

## 技術堆疊

| 層級 | 技術 |
|---|---|
| 引擎 | C++20、PS5 Payload SDK、LLVM/Clang。以背景酬載執行；在連接埠 52372 上提供 HTTP API 和靜態網頁。與 PS5 Backup Center 共用。 |
| 電視應用程式| C++20 原生 PS5應用程式（`PPSA99951`），以 ps5-native-app-boilerplate 為基礎；自有渲染器，Inter 字型。 |
| 網頁介面 | 原生 JavaScript、HTML 和 CSS：沒有框架、沒有建置步驟，由引擎提供。 |
| 網路 | BearSSL（HTTPS），來自 chiaki-ng 的 Remote Play 協定堆疊。 |
| 影像 | libwebp、stb_image、zlib。 |

## 發展藍圖

**1.0 新增內容**：0.x 版本的所有功能：主機、遊戲、多台 PS5 同時安裝、玩家與家長監護、商店、圖庫、通知、一起玩。

**即將推出**：公開更新管道；經過測試後，透過 PS5 的解碼器在電視上顯示*觀看*畫面；更多目前處於*試用*階段的功能。

**產品家族**：PS5 Center 和 PS5 Backup Center 是兩款獨立的應用程式，各有自己的儲存庫和版本，以同一個引擎打造。

19 種語言、8 種主題和聲音已經包含在 PS5 Center 中。

## 致謝與授權條款

PS5 Center 是採用 **AGPL-3.0-or-later** 授權條款的自由軟體，因為網頁內遊玩和 Remote Play 配對以 chiaki-ng（AGPL-3.0）為基礎；其姊妹應用程式PS5 Backup Center 仍採用 GPL-3.0-or-later。它建立在以下專案的成果之上，謝謝你們。應用程式中的**設定 › 關於**裡也有相同的清單。

| 專案 | 授權條款 | 用途 |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | 電視應用程式的基礎 |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | 程式庫、標頭檔和工具鏈 |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | ELF 轉換和應用程式簽署 |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | 存檔處理（共用引擎） |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | 遊戲壓縮和移動（共用引擎） |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Remote Play 配對和網頁內遊玩 |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | 主機指示燈的構想（/dev/icc_indicator）；未重複使用程式碼 |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | WebP 封面 |
| [zlib](https://zlib.net) | zlib | 縮圖壓縮 |
| [stb_image](https://github.com/nothings/stb) | MIT / 公有領域 | 封面解碼 |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | 介面字型 |
| [LLVM / Clang](https://llvm.org) | Apache-2.0（含 LLVM 例外條款） | 編譯器 |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | PS4 / PS5 遊戲名稱 |
| [Prospero Patches](https://prosperopatches.com) | 公共服務 | 官方圖示 |

**同樣感謝** Orbit 和 BlackBox（商店的易用設計）以及 PS5 自製軟體社群。

## 參與貢獻

目前最有幫助的貢獻是錯誤回報、翻譯和經過測試的配置（幾台主機、哪些硬碟）。請先閱讀 [CONTRIBUTING.md](../../CONTRIBUTING.md)，然後建立一個[議題](https://github.com/consolecenterstudio/ps5-center/issues/new/choose)。安全性問題：請參閱 [SECURITY.md](../../SECURITY.md)，請勿建立公開議題。

## 常見問題

<details><summary><b>它會損壞正在玩的遊戲嗎？</b></summary>

不會。安裝、移動和複製絕不會對進行中的遊戲執行；主機在遊戲時絕不會安裝 `.pkg`。移動操作只有在複製經過驗證後才會刪除原始檔案。
</details>

<details><summary><b>我還需要 PS5 Backup Center 嗎？</b></summary>

不需要，PS5 Center 可以獨立運作。如果缺少 Backup Center，PS5 Center 會推薦一次，並一步完成安裝；只有*遊戲前備份*才需要它。
</details>

<details><summary><b>孩子能繞過家長監護嗎？</b></summary>

每次變更都需要輸入家長密碼，疑難排解也不例外；*忘記密碼*只能在電視上操作，並會在 24 小時後清除密碼；修改主機時鐘不會重設計時器；即使從 PS5 選單啟動，被封鎖的遊戲也會被關閉。
</details>

<details><summary><b>它會向我邀請的好友顯示我的位址嗎？</b></summary>

不會。邀請使用連結、QR 碼或短代碼，任何位址都不會顯示。每位訪客都由你接受、拒絕、移除或封鎖。
</details>

<details><summary><b>它真的免費嗎？</b></summary>

是的，而且開放原始碼（AGPL-3.0-or-later）。沒有任何功能需要付費解鎖。
</details>

## 更新紀錄

每個版本及其帶來的內容：[CHANGELOG.md](../../CHANGELOG.md)，與應用程式中**設定 › 新功能**的歷史紀錄相同。

## 支持專案

PS5 Center 免費，並將一直免費：沒有任何功能被鎖定，所有人都獲得相同的功能與更新。它由一位獨立開發者利用閒暇時間、在自己的主機上製作。如果它對你的家有幫助，你可以幫忙負擔測試主機、硬碟與工具的費用。謝謝！應用程式內：右上角的 ♥，或 設定 › 支持本專案。

### 加密貨幣

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

只在每個地址標示的網路上傳送，否則轉帳會遺失。Ko-fi 與 Patreon 即將推出。

### 禮物

想送點別的？歡迎禮物卡（PlayStation Store、Amazon、Steam）、贈送的訂閱（AI 工具、API 額度、服務）或測試硬體。請將禮物序號、贈送的訂閱或願望清單連結寄給工作室：**consolecenterstudio@gmail.com**。請不要共用帳號：這通常違反服務規則，對你也有風險。

### 待資助的專案

接下來的專案，**PS5 Connector**（用於 NAS、共用資料夾與雲端的連接器）以及更多目前處於*試用*階段的功能，將擁有各自的目標與進度條，顯示在這裡與應用程式中（設定 › 待資助的專案）。

### 回報問題

錯誤與想法：[Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · 問題與感謝：[Discussions](https://github.com/consolecenterstudio/ps5-center/discussions)。為儲存庫點個 ⭐ 也很有幫助。

---

<p align="center">
  <sub>PS5 Center 是 Console Center Studio 的獨立社群專案，與 Sony Interactive Entertainment 或 Nintendo 無關，也未獲其認可。<br>
  「PlayStation」、「PS5」、「PS4」和「Nintendo Switch」是其各自所有者的商標。</sub>
</p>
