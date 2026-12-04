# 開發者與專案

PS5 Center 是如何打造的、它的授權，以及如何參與貢獻。

## 在哪裡找到

GitHub：PS5 Center 儲存庫，以及其中的 README、CONTRIBUTING 和 SECURITY 檔案。

## 步驟

1. 引擎以背景 payload 的形式在主機上執行。它在連接埠 52372 上提供 HTTP API 和網頁；電視應用程式和你的瀏覽器一樣只是用戶端。
2. 引擎與 PS5 Backup Center 共用。電視應用程式（PPSA99951）是原生 C++20 應用程式；網頁介面是純 JavaScript、HTML 和 CSS，沒有框架、沒有建置步驟。
3. PS5 Center 是採用 AGPL-3.0-or-later 的自由軟體，因為網頁內遊玩和 Remote Play 配對以 chiaki-ng 為基礎。
4. 錯誤回報、翻譯和測試過的配置是最有用的貢獻。請先閱讀 CONTRIBUTING，再開立 issue。
5. 安全性問題：請依照 SECURITY 處理，不要開立公開 issue。

## 安全與注意事項

切勿在 issue 或截圖中放入 IP 位址、配對碼或真實的主機名稱或玩家名稱。
