# Desarrolladores y proyecto

Cómo está hecho PS5 Center, su licencia y cómo contribuir.

## Dónde encontrarlo

GitHub: el repositorio de PS5 Center, sus archivos README, CONTRIBUTING y SECURITY.

## Pasos

1. El motor funciona en la consola como payload en segundo plano. Sirve la API HTTP y las páginas web en el puerto 52372; la app de la tele es un cliente, como tu navegador.
2. El motor se comparte con PS5 Backup Center. La app de la tele (PPSA99951) es una app nativa en C++20; la interfaz web es JavaScript, HTML y CSS sencillos, sin framework ni paso de compilación.
3. PS5 Center es software libre bajo AGPL-3.0-or-later, porque el juego en la página y el emparejamiento Remote Play se basan en chiaki-ng.
4. Los informes de errores, las traducciones y las configuraciones probadas son las contribuciones más útiles. Lee CONTRIBUTING y abre una incidencia.
5. Problemas de seguridad: sigue SECURITY y no abras una incidencia pública.

## Seguridad y precauciones

Nunca pongas una dirección IP, un código de emparejamiento ni el nombre real de una consola o de un jugador en una incidencia o una captura de pantalla.
