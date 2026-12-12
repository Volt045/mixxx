# DJ App (baseado no Mixxx 2.5.6)

Esta branch (`djapp`) é o Mixxx 2.5.6, a última versão estável, com as personalizações do DJ App. O motor de áudio, os decks, o mixer, a análise de BPM e tom, o fone (pré-escuta), o key lock, os efeitos, a gravação e os mapeamentos de controladora são os do Mixxx. O mapeamento da **Numark Mixtrack Pro** já vem incluído.

O Mixxx é software livre sob a licença GPL v2 ou posterior. Esta versão segue a mesma licença (ver `LICENSE`).

## O que muda em relação ao Mixxx original

| Parte | Onde | Status |
|---|---|---|
| Item **Spotify** na barra lateral da biblioteca (curadoria) | `src/library/spotify/` | Implementado, compilado no Linux e com a comparação testada; falta testar no Windows com a sua conta |
| Variação de cor **DJ App** na skin LateNight | `res/skins/LateNight/skin.xml`, `style_djapp.qss` | Implementado (XML validado); falta ver na tela |
| Build automático do instalador para Windows | `.github/workflows/djapp-windows.yml` | Implementado; roda no seu fork do GitHub |

## Curadoria Spotify

1. Na biblioteca, clique em **Spotify** e depois em **Configurar**. Cole o Client ID do seu app no Spotify for Developers. Se quiser a prévia com vídeos dentro do app, cole também a chave da YouTube Data API.
2. O Redirect URI cadastrado no Spotify continua `http://127.0.0.1:8888/callback`.
3. Clique em **Conectar Spotify** e autorize no navegador. As suas playlists aparecem como subitens de "Spotify".
4. Ao clicar numa playlist, cada música aparece como **Tenho**, **Parecida** ou **Faltando**, comparando com a biblioteca do Mixxx:
   - "Deck 1 / Deck 2" carrega a música no deck. Duplo clique carrega no Deck 1.
   - "YouTube" abre a prévia para conferir a música. Nada é baixado.
   - "Beatport / Bandcamp / Apple" abre a busca na loja.
   - "Criar playlist no Mixxx" cria uma playlist com as músicas que você já tem.
   - "Exportar faltantes" gera um CSV.
5. A busca da biblioteca filtra a lista. O seletor no topo filtra por status.

## Gerar o instalador (.msi)

A cada envio para a branch `djapp`, o GitHub compila e gera o instalador:
1. No seu fork, abra a aba **Actions**.
2. Clique na execução mais recente de **DJ App - Windows**.
3. Quando ela terminar (leva de 1 a 2 horas), baixe o artefato **DJApp-Windows-Installer** no fim da página.

## Para usar

1. Instale o `.msi`.
2. Em Preferências → Interface, escolha a skin **LateNight** e o esquema de cores **DJ App**.
3. Em Preferências → Controladoras, selecione a Mixtrack Pro e o mapeamento **Numark MixTrack Pro**.
4. Em Preferências → Hardware de som, escolha a Mixtrack Pro como saída: o canal 1-2 é o Master e o 3-4 é o fone.

## Padrões de uma instalação nova (sem configuração anterior)
- Tema da skin LateNight: **DJ App**.
- Samplers: kit `res/djapp/samplers` (12 sons originais) carregado nos samplers 1–12.
- Efeitos: FX1 = Echo, Reverb, Filtro Moog · FX2 = Flanger, Phaser, Bitcrusher.
- Spotify: Client ID do app "DJ App" já preenchido (só clicar em Conectar).
- Controladora: escolher "Numark MixTrack Pro (DJ App)" em Preferências → Controladoras.
