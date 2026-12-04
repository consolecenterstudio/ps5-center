# Geliştiriciler ve proje

PS5 Center'ın nasıl yapıldığı, lisansı ve nasıl katkıda bulunulacağı.

## Nerede bulunur

GitHub: PS5 Center deposu, README, CONTRIBUTING ve SECURITY dosyaları.

## Adımlar

1. Motor konsolda arka planda çalışan bir payload olarak çalışır. HTTP API'yi ve web sayfalarını 52372 portunda sunar; TV uygulaması, tarayıcınız gibi bir istemcidir.
2. Motor PS5 Backup Center ile ortaktır. TV uygulaması (PPSA99951) yerel bir C++20 uygulamasıdır; web arayüzü çerçevesiz ve derleme adımı olmadan düz JavaScript, HTML ve CSS'tir.
3. PS5 Center AGPL-3.0-or-later lisanslı özgür yazılımdır, çünkü sayfada oynama ve Remote Play eşleştirmesi chiaki-ng üzerine kuruludur.
4. En yararlı katkılar hata bildirimleri, çeviriler ve denenmiş kurulumlardır. CONTRIBUTING dosyasını okuyun, sonra bir sorun kaydı açın.
5. Güvenlik sorunları: SECURITY dosyasını izleyin ve herkese açık bir sorun kaydı açmayın.

## Güvenlik ve dikkat

Bir sorun kaydına ya da ekran görüntüsüne asla bir IP adresi, eşleştirme kodu ya da gerçek bir konsol veya oyuncu adı koymayın.
