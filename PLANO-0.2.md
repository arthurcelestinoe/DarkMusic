# Plano da 0.2 (branch dev)

## Antes de começar
- Ver na tela se a página de uma playlist sua perdeu "Play" e "Shuffle" (o `actions:` dela substitui os do TrackListPage). Se perdeu, é correção para o patch.
- Ler no fork NPP-exe do Harmony Music como ele faz a página inicial, os rádios e os downloads. Isso mostra os endpoints do InnerTube que funcionam hoje.

## 1. Favoritos como as outras playlists
- Ordenar (título, duração, data) e reordenar arrastando, com "Desfazer".
- "Manter offline", com o mesmo OfflineAudio das playlists.
- Decidido: favoritos viram uma playlist de verdade no banco, para não duplicar a lógica. Uma migração nova leva os favoritos atuais para ela, sem perder a data em que cada um foi favoritado, com um teste de upgrade da versão 4.
- Ela é fixa: não pode ser renomeada nem apagada, e a estrela continua sendo o jeito de pôr e tirar músicas dela.

## 2. Página inicial
- Começa pelos destaques do YouTube Music (a home do YTM ou as paradas), depois algumas playlists em alta, depois as do usuário: playlists próprias, mais tocadas, tocadas recentemente.
- Passa a ser a página de abertura, no lugar da busca vazia; a busca continua no menu.
- Dados do YouTube num cache com validade, para abrir rápido e funcionar mal-e-mal sem rede.

## 3. Rádios
- "Iniciar rádio" a partir de uma música, um artista ou um álbum, pela `/next` do InnerTube (as listas `RDAMVM…`).
- A fila continua sozinha quando acaba, buscando a próxima página da rádio.

## 4. Exportar e importar uma playlist (JSON)
- "Exportar" no menu da playlist; "Importar" na página de playlists.
- Formato próprio e versionado: nome, músicas (videoId, título, artistas, álbum, duração), ordem.
- No Android, salvar e abrir pelo seletor de arquivos do sistema (sem permissão de armazenamento).

## 5. Backup e restauração globais (nas configurações)
- Todos os dados (biblioteca, playlists, favoritos, histórico, configurações), sem os arquivos de áudio.
- Um JSON (ou zip com JSON), feito a partir do banco e não copiando o .sqlite, para restaurar em versões futuras.
- Restaurar: substituir tudo ou juntar ao que já existe; perguntar antes.

## 6. Baixar músicas para o armazenamento
- Uma música ou uma playlist inteira, como arquivos para outros apps: Linux em ~/Música/DarkMusic, Android em Music/DarkMusic pelo MediaStore.
- Separado do offline: estes são do usuário, e o app não os apaga.
- Formato: o que o YouTube serve (Opus/WebM ou AAC/M4A), sem converter.
- Decidido: já com etiquetas (título, artista, álbum, capa) pelo TagLib. É uma dependência nova: adicionar no Containerfile, no blueprint da Craft, nos pacotes deb/rpm/Arch e conferir a licença (LGPL/MPL).

## 7. Configurações
- Já existentes: offline só no Wi-Fi, tamanho do cache de áudio; talvez a qualidade do áudio.
- Backup e restauração (item 5) e a pasta dos downloads (item 6).
- "Sobre": versão, autor, agradecimentos (Harmony Music, KDE, LRCLIB), licença, links. O Kirigami.AboutPage já usa o KAboutData que temos.

## Ordem (aprovada)
- 7 (configurações e Sobre, base para os outros), 1, 4, 5, 2, 3, 6.

## Como trabalhar
- Um item por vez no dev, com testes, verificação na tela (desktop e celular) e uma interface do core para os fakes.
- Kirigami 6.16 como mínimo: conferir a API antes de usar.
- No fim: versão 0.2.0, metainfo com as notas, pacotes e APK como na 0.1.1.

## Decisões
- Favoritos viram playlist no banco. Downloads com etiquetas na 0.2. Ordem aprovada.
