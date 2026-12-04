# 개발자와 프로젝트

PS5 Center가 만들어지는 방식, 라이선스, 기여하는 방법.

## 찾는 곳

GitHub: PS5 Center 저장소와 그 README, CONTRIBUTING, SECURITY 파일.

## 단계

1. 엔진은 콘솔에서 백그라운드 페이로드로 실행됩니다. 포트 52372에서 HTTP API와 웹 페이지를 제공하며, TV 앱은 브라우저와 같은 클라이언트입니다.
2. 엔진은 PS5 Backup Center와 공유됩니다. TV 앱 (PPSA99951)은 네이티브 C++20 앱이고, 웹 인터페이스는 프레임워크나 빌드 단계 없는 순수 JavaScript, HTML, CSS입니다.
3. PS5 Center는 AGPL-3.0-or-later 자유 소프트웨어입니다. 웹 페이지 플레이와 Remote Play 페어링이 chiaki-ng를 기반으로 하기 때문입니다.
4. 버그 신고, 번역, 테스트한 구성이 가장 유용한 기여입니다. CONTRIBUTING을 읽은 다음 이슈를 여세요.
5. 보안 문제: SECURITY를 따르고 공개 이슈를 열지 마세요.

## 안전과 주의

이슈나 스크린샷에 IP 주소, 페어링 코드, 실제 콘솔 이름이나 플레이어 이름을 절대 넣지 마세요.
