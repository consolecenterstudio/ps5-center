# Nhà phát triển và dự án

PS5 Center được xây dựng thế nào, giấy phép của nó, và cách đóng góp.

## Tìm ở đâu

GitHub: kho mã PS5 Center, cùng các tệp README, CONTRIBUTING và SECURITY.

## Các bước

1. Engine chạy trên máy dưới dạng payload chạy nền. Nó phục vụ HTTP API và các trang web trên cổng 52372; ứng dụng TV là một máy khách, giống trình duyệt của bạn.
2. Engine được dùng chung với PS5 Backup Center. Ứng dụng TV (PPSA99951) là ứng dụng gốc C++20; giao diện web là JavaScript, HTML và CSS thuần, không framework, không bước build.
3. PS5 Center là phần mềm tự do theo AGPL-3.0-or-later, vì tính năng chơi trong trang web và ghép nối Remote Play dựa trên chiaki-ng.
4. Báo lỗi, bản dịch và cấu hình đã thử là những đóng góp hữu ích nhất. Đọc CONTRIBUTING, rồi mở một issue.
5. Vấn đề bảo mật: làm theo SECURITY và đừng mở issue công khai.

## An toàn và lưu ý

Đừng bao giờ đưa địa chỉ IP, mã ghép nối hay tên thật của máy hoặc người chơi vào một issue hay ảnh chụp màn hình.
