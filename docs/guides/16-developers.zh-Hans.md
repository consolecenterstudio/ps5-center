# 开发者与项目

PS5 Center 是如何构建的、它的许可证，以及如何参与贡献。

## 在哪里找到

GitHub：PS5 Center 仓库，以及其中的 README、CONTRIBUTING 和 SECURITY 文件。

## 步骤

1. 引擎作为后台 payload 运行在主机上。它在端口 52372 上提供 HTTP API 和网页；电视应用和你的浏览器一样只是客户端。
2. 引擎与 PS5 Backup Center 共用。电视应用（PPSA99951）是原生 C++20 应用；网页界面是纯 JavaScript、HTML 和 CSS，无框架、无构建步骤。
3. PS5 Center 是采用 AGPL-3.0-or-later 的自由软件，因为网页内游玩和 Remote Play 配对基于 chiaki-ng。
4. 错误报告、翻译和经过测试的配置是最有用的贡献。请先阅读 CONTRIBUTING，再提交 issue。
5. 安全问题：请按照 SECURITY 处理，不要提交公开 issue。

## 安全与注意事项

切勿在 issue 或截图中放入 IP 地址、配对码或真实的主机名或玩家名。
