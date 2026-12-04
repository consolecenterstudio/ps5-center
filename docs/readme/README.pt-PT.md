<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center — todas as PS5 da sua casa" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · Português (Portugal) · [Deutsch](README.de.md) · [Italiano](README.it.md) · [Nederlands](README.nl.md) · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="Versão" src="https://img.shields.io/badge/version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="Licença: AGPL-3.0-or-later" src="https://img.shields.io/badge/license-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Plataforma: PS5" src="https://img.shields.io/badge/platform-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 idiomas" src="https://img.shields.io/badge/languages-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Todas as PS5 da sua casa a partir de qualquer uma delas: jogo à distância, controlo parental, instalações em várias consolas, jogos, jogadores e saúde.</b><br>
  Um motor na consola, uma aplicação de TV para o comando, a mesma interface em qualquer navegador. Sem PC, sem ferramenta adicional.
</p>

<p align="center">
  <a href="#destaques">Destaques</a> ·
  <a href="#instalação">Instalação</a> ·
  <a href="#funcionalidades">Funcionalidades</a> ·
  <a href="#como-funciona">Como funciona</a> ·
  <a href="#compatibilidade">Compatibilidade</a> ·
  <a href="#roteiro">Roteiro</a> ·
  <a href="#perguntas-frequentes">Perguntas frequentes</a> ·
  <a href="../guides/README.md">Guias</a>
</p>

---

## As suas consolas. Os seus jogadores. Um só sítio.

O PS5 Center reúne todas as suas consolas PS5: o que se joga em cada uma, todos os jogos que tem nelas, instalações em várias consolas ao mesmo tempo, jogadores e controlo parental, uma loja, uma galeria e a saúde das consolas — a partir da TV ou do navegador. Software livre, sem subscrição.

## Destaques

- **Jogo à distância** — convide um amigo para jogar na sua PS5 com uma ligação, um código QR ou um código curto: ele pede para entrar, o utilizador
  aceita, a sala fica trancada e nenhum endereço é mostrado. E jogue uma PS5 no navegador, com um touchpad debaixo do dedo
  no telemóvel (*Disponível, ative em Resolução de problemas*).
- **Um controlo parental que se cumpre** — por jogador: tempo por dia, faixas horárias, jogos bloqueados, código parental. Um jogo bloqueado é
  fechado mesmo quando iniciado a partir do menu da PS5. O tempo extra é pedido na TV e concedido a partir de um telemóvel.
- **Instalar em várias PS5 ao mesmo tempo** — um jogo ou um `.pkg`, assinale as consolas, acompanhe cada instalação; uma consola que está
  desligada recebe-o quando volta.
- **A casa inteira num só ecrã** — o que cada PS5 está a jogar, quem, desde quando, e o armazenamento e a saúde de cada uma.
- **O resumo da casa** — o mês ou o ano de todas as suas PS5: tempo de jogo, jogadores, troféus, destaques.
- **A galeria** — recorte uma captura, corte um clip, sem nunca tocar no original.

## Porquê

Uma casa com duas ou três PS5 torna-se depressa um quebra-cabeças. Que consola tem que jogo? Quem jogou o quê esta semana? Há espaço para a próxima instalação, e em que disco? A outra consola sequer está ligada? As respostas estão espalhadas pelos menus de cada consola.

O PS5 Center responde a tudo isto a partir de qualquer uma delas. Vê as outras consolas da sua rede, lista os jogos, discos e jogadores delas, instala um jogo ou um `.pkg` em várias ao mesmo tempo e vigia o tempo de jogo e as regras parentais — sem tocar num jogo em curso.

É a aplicação irmã do **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)**, parte de uma pequena família de ferramentas livres e de código aberto construídas sobre o mesmo motor (consulte o [perfil da organização](https://github.com/consolecenterstudio)). As duas são aplicações distintas: cada uma pode instalar a outra num só passo, e partilham o motor por baixo.

> [!NOTE]
> **Estado: primeira versão pública.** A aplicação é usada todos os dias nas consolas do programador. Tudo o que aparece como *Disponível* abaixo funciona hoje; os elementos marcados *Disponível, ative em Resolução de problemas* também funcionam, depois de ativados; os elementos marcados *Em teste* estão desativados por predefinição e ativam-se em **Resolução de problemas**; os elementos marcados *Previsto* ainda não estão na aplicação.

## Funcionalidades

<table>
<tr>
<td width="50%" valign="top">

### As suas consolas PS5
- **Todas as consolas num só ecrã** — cada cartão mostra o que está a ser jogado, por quem, o armazenamento (interno, USB, expandido, M.2) com o espaço livre e total, e um botão *Detalhes*.
- **Versões num relance** — as versões do PS5 Backup Center e do PS5 Center instaladas em cada uma das outras consolas.
- **Saúde, para cada PS5** — temperaturas, ventoinha, carga e memória com *Ler os sensores* e *Ler a ventoinha* — *Disponível, ative em Resolução de problemas* (caso contrário, um simples « sensores desligados »), com as curvas em 1 h, 24 h ou 7 dias; tempo ligada, discos com uma barra de espaço.
- **Ventoinhas** — o limiar da ventoinha (60 a 80 °C), definido pelo próprio PS5 Center (*Em teste*); ao desativá-lo, a definição de fábrica é reposta.
- **Armazenamento e pastas** — todos os discos de uma consola com o respetivo espaço, e as pastas para explorar, só de leitura.
- **Em jogo** — durante uma partida: o jogo, há quanto tempo decorre, temperatura, ventoinha e as imagens por segundo medidas pelo PS5 Center (*Em teste*); um aviso na TV a pedido, com a hora e a data, e alertas discretos, desativados por predefinição.
- **Registo do motor** — as últimas linhas do motor de uma consola, as mais recentes primeiro, com pesquisa; só de leitura.

</td>
<td width="50%" valign="top">

### Jogos
- **Todos os seus jogos juntos** — os jogos de cada PS5, com tempo de jogo e última cópia; pesquisa, ordenação ou uma só consola.
- **Grelha de capas** — capas grandes com as consolas que têm cada jogo; a lista continua lá.
- **Vistas sempre visíveis** — Biblioteca, Por copiar, Organizar, Noite de jogos, como pastilhas ao lado do título; □ passa à seguinte.
- **Mover um jogo para outro disco** — espaço verificado primeiro, cópia opcional dos jogos guardados antes; o original só é apagado depois de uma cópia verificada.

</td>
</tr>
<tr>
<td valign="top">

### Instalar em qualquer lado
- **Instalar em várias PS5** — escolha um jogo, assinale as suas consolas, acompanhe cada instalação num só ecrã; uma consola desligada recebe o jogo quando volta. Parar, retomar, relatório guardado.
- **Instalar um `.pkg` noutra PS5** — pacotes desta consola, os maiores primeiro, com o espaço livre do outro lado; a cópia é verificada e depois a outra consola instala-o. Nunca durante uma partida lá.
- **Loja** — o catálogo, com *Instalar aqui* a cinzento e o motivo quando um título veio de outro lado; *Gerir este título* passa-o à Loja com um recibo simples, nada muda na aplicação.
- **Separadores Orbit e BlackBox** — os jogos que transferiram, com capas e filtros: copiar, mover, comprimir, libertar espaço. Nada muda do lado deles.

</td>
<td valign="top">

### Jogadores e família
- **Jogadores** — sessões de jogo por dia com horários, duração e conta; totais em 7 e 30 dias; *Jogado esta semana* no Início com capas grandes.
- **Controlo parental** — por jogador: tempo por dia, faixas horárias, jogos bloqueados, um lembrete no ecrã e um código parental pedido a cada alteração. Um jogo bloqueado é fechado mesmo quando iniciado a partir do menu da PS5, após um aviso de 60 segundos. Mudar o relógio da consola não engana o contador.
- **Guardar antes de jogar** — por jogador, desativado por predefinição: o jogo guardado é copiado para o local do Backup Center antes de o jogo começar; no máximo uma cópia a cada 30 minutos e 5 por jogo e jogador.
- **Retomar, em todas as PS5** — o último jogo de cada jogador, a PS5 onde jogou e o estado do jogo guardado; *Retomar…* inicia-o aqui ou lá. Só jogos, nunca uma aplicação.
- **Noite de jogos** — escolha um jogo e as suas consolas, veja o que falta, inicie em todas e depois um resumo. Iniciar um jogo está *Em teste*.
- **Resumo da casa** — o mês ou o ano de todas as suas PS5: tempo de jogo, sessões, jogos, cada jogador e o seu jogo favorito, a noite recorde, troféus e platinas; no topo, a última sessão (jogo, duração, troféus ganhos nela).
- **Destaques** — uma cronologia de primeiras vezes, platinas e grandes marcos de tempo de jogo, com todas as PS5 juntas.
- **Tempo extra** — um jogador pede-o na TV, um pai ou uma mãe concede-o ou recusa-o a partir do telemóvel.

</td>
</tr>
<tr>
<td valign="top">

### Jogar juntos
- **Convidar para jogar** — uma ligação, um código QR ou um código curto; cada convidado pede para entrar, o utilizador aceita, recusa, remove ou bloqueia; a sala pode ser trancada e nenhum endereço é mostrado.
- **Jogar na página** — *Disponível, ative em Resolução de problemas*: a PS5 no seu navegador: *Qualidade* (540p, 720p ou 1080p, 30 ou 60 fps, débito), *Números* (atraso, fps, débito, imagens perdidas) e um touchpad debaixo do dedo num telemóvel.
- **Qualidade da ligação** — Excelente, Boa, Jogável ou Fraca para cada consola, e uma pergunta antes de terminar a partida dos seus amigos.
- **Ver a partida de outra PS5** — *Em teste*: o jogador aceita ou recusa e o comando dele nunca é tomado; 4 espectadores no máximo; com uma ligação fraca, *Ver em 540p*. Na web, a página do jogo mostra a partida; na TV, a imagem chegará com o descodificador da PS5.

</td>
<td valign="top">

### Início, galeria, interface
- **Uma página Início** — o que está a ser jogado agora, o que falta fazer, as últimas notificações; o touchpad trá-lo de volta de qualquer lado. Cada mosaico pode ser ocultado até mudar.
- **Notificações** — janelas pop-up, um contador de não lidas na barra L3, um cartão *Por fazer* quando um alerta sério está à espera; cada uma pode ser marcada como vista ou apagada, uma a uma. O Backup Center é sugerido uma vez se estiver em falta.
- **Novidades** — depois de cada atualização, uma janela mostra o que trouxe, uma só vez; uma versão mais recente é anunciada no Início e por uma notificação.
- **Galeria na TV** — miniaturas de capturas e clips, imagens em tamanho real com ← →, HDR convertido para SDR; os clips mostram a duração e são reproduzidos na web.
- **Galeria › Editar** — recorte uma captura numa nova imagem (1:1, 4:3, 9:16, 16:9, zoom), corte um clip num novo vídeo (enquanto é reproduzido na web, numa cronologia com o comando na TV) e mude o nome das suas cópias; o original nunca é alterado.
- **Começar e Definições** — um primeiro ecrã comum às duas aplicações na primeira instalação, uma página *Começar* que indica o passo seguinte; Definições › Geral pela ordem natural (Idioma, Tema, Sons, Notificações), temas em miniaturas.
- **Os mesmos comandos do Backup Center** — L1 / R1 mudam de separador, L3 abre a barra inteira, □ vista seguinte, R3 Definições; *Cancelar* primeiro em todas as confirmações.
- **TV e web em paridade** — telemóvel ou computador, da direita para a esquerda para o árabe; **19 idiomas**, 8 temas, sons.

</td>
</tr>
</table>

## O seu centro de notificações, diretamente no Início

O Início mostra o que cada consola está a jogar, o que falta fazer, as últimas notificações e os jogos jogados esta semana. Abra um cartão para ver a consola ou o jogo em causa; oculte um mosaico até que algo mude.

## Orientar-se

- **Início** — O que está a ser jogado, cartões por fazer e notificações.
- **Casa** — Só as suas consolas PS5: armazenamento, versões, saúde, detalhes.
- **Jogos** — Todos os jogos de todas as consolas; biblioteca, por copiar, organizar, noite de jogos.
- **Jogadores** — Tempo de jogo, sessões e controlo parental.
- **Loja** — Catálogo, Orbit e BlackBox.
- **Atualizações** — Atualizações dos seus títulos.
- **Amigos** — Convites e jogar juntos.
- **Definições** (R3) — Geral, sons, apresentação, comportamento, atualizações, rede, resolução de problemas e acerca.

## Capturas de ecrã

| Início | Casa | Jogos |
|---|---|---|
| ![Início na TV](../assets/screenshots/pt-PT/tv-home.png) | ![Casa na TV](../assets/screenshots/pt-PT/tv-house.png) | ![Jogos na TV](../assets/screenshots/pt-PT/tv-games.png) |
| **Jogo à distância** | **Controlo parental** | **Instalar em várias PS5** |
| ![Convidar por ligação](../assets/screenshots/pt-PT/web-remote-play-invite.png) | ![As regras de um jogador](../assets/screenshots/pt-PT/web-parental-controls.png) | ![Instalar um jogo](../assets/screenshots/pt-PT/web-install-several-step2.png) |
| **Jogadores** | **No navegador** | **Num telemóvel** |
| ![Jogadores na TV](../assets/screenshots/pt-PT/tv-players.png) | ![Início no navegador](../assets/screenshots/pt-PT/web-home.png) | ![Início num telemóvel](../assets/screenshots/pt-PT/web-phone-home.png) |

Mais em [Multimédia](../media.md) e nos [guias](../guides/README.md).

## Como funciona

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

- **O motor é o servidor.** Serve a API e as páginas web numa única porta fixa (52372). A aplicação de TV é apenas um cliente, como o seu navegador: fechá-la não para nem a interface web nem uma instalação em curso.
- **O mesmo motor do PS5 Backup Center.** As duas aplicações funcionam sobre ele; cada uma pode instalar a outra, e as cópias feitas antes de jogar vão para o local do Backup Center.
- **As lojas instaladas são detetadas.** Orbit e BlackBox são reconhecidas quando presentes; nada muda do lado delas.
- **Nunca toca num jogo em curso.** As instalações, as deslocações e as cópias esperam, ou perguntam antes.

## Instalação

> [!IMPORTANT]
> O PS5 Center é homebrew. Precisa de uma PS5 que já consiga executar aplicações homebrew e payloads. Este projeto não fornece, não documenta nem dá suporte a nenhuma forma de lá chegar.

### A partir da ProsperoStore — *previsto*
Assim que a primeira versão pública for marcada, o PS5 Center (`PPSA99951`) será submetido ao catálogo comunitário [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog) usado pela ProsperoStore. As atualizações passarão então a acompanhar cada versão do GitHub.

### Instalação manual — *com a primeira versão pública*
1. Transfira `PPSA99951.zip` da [versão mais recente](https://github.com/consolecenterstudio/ps5-center/releases/latest) e verifique o SHA-256 (publicado com a versão).
2. Copie a pasta `PPSA99951` para a pasta homebrew da sua consola e registe-a com o seu instalador homebrew habitual.
3. Abra o **PS5 Center** a partir do ecrã inicial. A aplicação inicia o motor por si.
4. Num telemóvel ou computador na mesma rede, abra `http://<your-ps5-ip>:52372` e introduza o código de emparelhamento de 6 dígitos mostrado na TV.

### Atualizações
**Definições › Atualizações** procura uma nova versão e instala-a. O canal público de atualizações abre com a primeira versão do GitHub.

## Compatibilidade

| Área | Estado | Notas |
|---|---|---|
| **PS5** | ✅ Disponível | Requer um ambiente homebrew nativo compatível. A aplicação nunca altera o sistema. |
| Outras consolas PS5 da rede | ✅ Disponível | Cartões, jogos, discos, jogadores, instalações; uma consola desligada é servida quando volta. |
| Instalação de jogos e `.pkg` | ✅ Disponível | Várias consolas ao mesmo tempo; deslocações entre discos com cópia verificada. |
| Orbit · BlackBox | ✅ Disponível | Só de leitura do lado deles; copiar, mover, comprimir a partir do PS5 Center. |
| Controlo parental | ✅ Disponível | Tempo por dia, faixas horárias, jogos bloqueados, código parental. |
| Saúde, histórico, armazenamento e pastas | ✅ Disponível | Curvas em 1 h, 24 h ou 7 dias; pastas só de leitura. |
| Sensores e ventoinha (Saúde) | ✅ Disponível, ative em Resolução de problemas | Desativado por predefinição: *Ler os sensores*, *Ler a ventoinha*. |
| Limiar da ventoinha | 🧪 Em teste | Desativado por predefinição; definido pelo próprio PS5 Center; ao desativá-lo, a definição de fábrica é reposta. |
| Imagens por segundo em jogo | 🧪 Em teste | Desativado por predefinição; medidas pelo próprio PS5 Center. |
| Jogar na página | ✅ Disponível, ative em Resolução de problemas | Desativado por predefinição; qualidade, números da ligação, touchpad. |
| Iniciar um jogo · Ver outra PS5 | 🧪 Em teste | Desativado por predefinição, ativa-se em Resolução de problemas. |
| Switch | ✅ Configuração apresentada | A sua configuração e uma ligação direta para a ajustar. |

### Funciona em conjunto com

| Ferramenta | O que o PS5 Center faz com ela |
|---|---|
| PS5 Backup Center | Sugerido quando está em falta, instalado num só passo; mesmo motor; copia os jogos guardados antes de jogar |
| Orbit · BlackBox | Separadores da Loja que mostram o que transferiram |

## Tecnologias

| Camada | Tecnologia |
|---|---|
| Motor | C++20, PS5 Payload SDK, LLVM/Clang. Funciona como payload em segundo plano; API HTTP e web estática na porta 52372. Partilhado com o PS5 Backup Center. |
| Aplicação de TV | Aplicação nativa de PS5 em C++20 (`PPSA99951`), baseada no ps5-native-app-boilerplate; motor de renderização próprio, tipo de letra Inter. |
| Interface web | JavaScript, HTML e CSS simples — sem framework, sem passo de compilação, servidos pelo motor. |
| Rede | BearSSL (HTTPS), pilha de Remote Play do chiaki-ng. |
| Imagens | libwebp, stb_image, zlib. |

## Roteiro

**Novidades da 1.0**: tudo das versões 0.x — consolas, jogos, instalações em várias PS5, jogadores e controlo parental, loja, galeria, notificações, jogar juntos.

**A seguir**: o canal público de atualizações; a imagem de *Ver* na TV, com o descodificador da PS5, depois de testada; mais do que hoje está *Em teste*.

**Família de produtos**: o PS5 Center e o PS5 Backup Center são duas aplicações distintas, com repositórios e versões próprios, construídas sobre o mesmo motor.

Os 19 idiomas, os oito temas e os sons já fazem parte do PS5 Center.

## Créditos e licenças

O PS5 Center é software livre sob **AGPL-3.0-or-later**, porque o jogo na página e o emparelhamento do Remote Play assentam no chiaki-ng (AGPL-3.0); a aplicação irmã PS5 Backup Center mantém-se sob GPL-3.0-or-later. Assenta no trabalho destes projetos — obrigado. A mesma lista está na aplicação em **Definições › Acerca**.

| Projeto | Licença | Usado para |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Base da aplicação de TV |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Bibliotecas, cabeçalhos e cadeia de compilação |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | Conversão ELF e assinatura da aplicação |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Tratamento dos jogos guardados (motor partilhado) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Compressão e deslocação de jogos (motor partilhado) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Emparelhamento do Remote Play e jogo na página |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | A ideia do LED da consola (/dev/icc_indicator); nenhum código reutilizado |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | Capas WebP |
| [zlib](https://zlib.net) | zlib | Compressão de miniaturas |
| [stb_image](https://github.com/nothings/stb) | MIT / domínio público | Descodificação de capas |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Tipo de letra da interface |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 with LLVM exceptions | Compilador |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | Nomes de jogos PS4 / PS5 |
| [Prospero Patches](https://prosperopatches.com) | Serviço público | Ícones oficiais |

**Obrigado também a** Orbit e BlackBox (ergonomia da loja) e à comunidade homebrew da PS5.

## Contribuir

Relatórios de erros, traduções e configurações testadas (quantas consolas, que discos) são as contribuições mais úteis neste momento. Leia o [CONTRIBUTING.md](../../CONTRIBUTING.md) e depois abra uma [issue](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Problemas de segurança: consulte o [SECURITY.md](../../SECURITY.md) — por favor, não abra uma issue pública.

## Perguntas frequentes

<details><summary><b>Pode danificar um jogo que está a ser jogado?</b></summary>

Não. As instalações, deslocações e cópias nunca correm sobre um jogo em curso; um `.pkg` nunca é instalado numa consola enquanto está a jogar. As deslocações só apagam o original depois de a cópia ser verificada.
</details>

<details><summary><b>Também preciso do PS5 Backup Center?</b></summary>

Não, o PS5 Center funciona sozinho. Se o Backup Center estiver em falta, o PS5 Center sugere-o uma vez e instala-o num só passo; só é necessário para *Guardar antes de jogar*.
</details>

<details><summary><b>Uma criança consegue contornar o controlo parental?</b></summary>

O código parental é pedido a cada alteração, incluindo em Resolução de problemas; *Esqueceu o código?* só funciona na TV e apaga o código 24 horas depois; mudar o relógio da consola não reinicia o contador; um jogo bloqueado é fechado mesmo quando iniciado a partir do menu da PS5.
</details>

<details><summary><b>Mostra o meu endereço aos amigos que convido?</b></summary>

Não. Os convites usam uma ligação, um código QR ou um código curto, e nenhum endereço é mostrado. O utilizador aceita, recusa, remove ou bloqueia cada convidado.
</details>

<details><summary><b>É mesmo gratuito?</b></summary>

Sim, e de código aberto (AGPL-3.0-or-later). Nada fica bloqueado atrás de um pagamento.
</details>

## Histórico de alterações

Cada versão e o que trouxe: [CHANGELOG.md](../../CHANGELOG.md) — o mesmo histórico de **Definições › Novidades** na aplicação.

## Apoiar

O PS5 Center é gratuito e continuará a sê-lo: nada está bloqueado, todos têm as mesmas funcionalidades e as mesmas atualizações. É feito por um único programador independente, nos tempos livres e com as suas próprias consolas. Se ajuda a sua casa, pode ajudar a cobrir consolas de teste, discos e ferramentas. Obrigado! Na app: o ♥ no canto superior direito, ou Definições › Apoiar o projeto.

### Cripto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Envie apenas pela rede indicada para cada endereço; caso contrário, a transferência perde-se. Ko-fi e Patreon chegam em breve.

### Presentes

Prefere oferecer outra coisa? Cartões-oferta (PlayStation Store, Amazon, Steam), uma subscrição oferecida (ferramentas de IA, créditos de API, serviços) ou hardware de teste são bem-vindos. Envie códigos-oferta, subscrições oferecidas ou a ligação de uma lista de desejos para o estúdio: **consolecenterstudio@gmail.com**. Nunca partilhe uma conta: muitas vezes é contra as regras do serviço e arriscado para si.

### Projetos a financiar

Os próximos projetos, **PS5 Connector** (conectores para NAS, partilhas e nuvem) e mais do que hoje está *Em teste*, terão o seu próprio objetivo e indicador de progresso, aqui e na app (Definições › Projetos a financiar).

### Comunicar um problema

Erros e ideias: [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · perguntas e agradecimentos: [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). Uma ⭐ no repositório também ajuda.

---

<p align="center">
  <sub>O PS5 Center é um projeto comunitário independente da Console Center Studio, sem afiliação nem aprovação da Sony Interactive Entertainment ou da Nintendo.<br>
  “PlayStation”, “PS5”, “PS4” e “Nintendo Switch” são marcas comerciais dos respetivos proprietários.</sub>
</p>
