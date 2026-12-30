<p align="center"><img src="docs/banner.png" width="760" alt="CinePaulo"></p>

<h1 align="center">CinePaulo — Android TV</h1>

<p align="center">
  <em>Feito com amor para Bruna e família.</em><br>
  <strong>Fork personalizado de alta performance para Android TV / Google TV</strong><br>
  <a href="https://github.com/PauloVitorMartins/origin-tv/releases/latest"><strong>Última Release</strong></a> ·
  <a href="https://origin-plus-sync.stardew-modpack-license-worker.workers.dev/tv"><strong>APK Universal Direto (Código Downloader: 6848700)</strong></a> ·
  <a href="https://origin-plus-sync.stardew-modpack-license-worker.workers.dev"><strong>Painel Web Cloud Sync</strong></a>
</p>

---

## Galeria Visual (Capturas Reais na TV)

| Seleção de Perfis & Avatares Circulares | Galeria com 3.360+ Avatares (incl. Steam & Meus Avatares) |
| :---: | :---: |
| ![Perfis CinePaulo](docs/screenshots/01-perfis.png) | ![Galeria de Avatares Steam](docs/screenshots/02-avatares-steam.png) |

| Home com Carrossel Fluido & Notas Trakt | Histórico Completo, Notas em Cascata & Juntar Episódios |
| :---: | :---: |
| ![Home CinePaulo](docs/screenshots/04-home.png) | ![Histórico CinePaulo](docs/screenshots/05-historico.png) |

| Conexão Trakt Obrigatória (QR 1-Toque & PKCE) | Aba Coleções (71 Sagas Auditadas + Terror & Catálogo OTA) |
| :---: | :---: |
| ![Trakt Gate QR 1-Toque](docs/screenshots/03-trakt-gate.png) | ![Aba Coleções](docs/screenshots/06-colecoes.png) |

| Streamings & Globoplay / Novelas | Coleção Prime: MCU & Multiverso (96 Títulos) |
| :---: | :---: |
| ![Aba Streamings e Globoplay](docs/screenshots/07-streamings.png) | ![Coleção Prime MCU](docs/screenshots/08-mcu.png) |

| Aba Letterboxd (Carrosséis Apple tvOS + 4-Poster Strips) | Lista Letterboxd com Selos Trakt & Play Direto |
| :---: | :---: |
| ![Aba Letterboxd Hub](docs/screenshots/09-letterboxd-hub.png) | ![Lista Letterboxd Filmes](docs/screenshots/10-letterboxd-list.png) |

---

## Instalação Rápida na Android TV / Google TV / Fire TV

O CinePaulo usa o package exclusivo `io.github.paulovitormartins.origin`, podendo ser instalado **lado a lado** sem conflitar com o Stremio ou com o Origin original.

| Recurso | Código / Link | Descrição |
| :--- | :--- | :--- |
| **Código Downloader (TV)** | **`6848700`** | Digite no app **Downloader** na TV para baixar sempre o APK Universal (`arm64` + `armv7`) mais recente |
| **Link Direto Permanente** | https://origin-plus-sync.stardew-modpack-license-worker.workers.dev/tv | Redireciona automaticamente para o APK Universal da última release |
| **Releases no GitHub** | https://github.com/PauloVitorMartins/origin-tv/releases/latest | APKs assinados por arquitetura (`arm64`, `armv7`, `x86_64` e Universal) |
| **Painel Web Cloud Sync** | https://origin-plus-sync.stardew-modpack-license-worker.workers.dev | Gerenciar perfis, avatares, temas, IPTV e conectar Trakt em 1 toque |
| **Galeria Pessoal de Avatares** | https://github.com/PauloVitorMartins/avatares-streaming | Suba PNG/JPG/WebP/GIF e atualize `manifest.json` para aparecer em `★ Meus Avatares` |
| **Backup Standalone Completo** | https://github.com/PauloVitorMartins/cinepaulo-standalone-backup | Cópia independente (não-fork) com todo o código-fonte, Worker Cloudflare, scripts e GitHub Actions |
| **Backup Avatares da Comunidade** | https://github.com/PauloVitorMartins/cinepaulo-avatars-community-backup | Espelho completo dos pacotes da comunidade (fallback automático no Cloudflare Worker) |

> **Auto-atualização integrada:** dentro do app (*Configurações > Sobre*), o botão de atualização baixa exclusivamente as releases do **CinePaulo** (nunca sobrescrevendo com o Origin oficial). Há também um verificador separado que avisa quando sai versão nova no upstream `betterstremio/origin`.

---

## Principais Diferenciais do CinePaulo

### 1. Identidade Visual & Design Apple tvOS Liquid Glass
- **Branding CinePaulo (Preto & Branco):** monograma **CP**, animação de abertura fluida em 60 fps e tela inicial *"Quem está assistindo?"* com elevação física estilo Apple TV Focus Engine, dock unificado em Liquid Glass e assinatura *"feito com amor para Bruna e família"*.
- **Imagens sem Compressão (RGBA 32-bit):** desativação de compressão ETC1/ETC2 em pôsteres, fundos, prévias e avatares + reamostragem fracionária de área sem serrilhado + **suporte nativo a PNG transparente circular com sombra radial pura** (sem borda ou sombra quadrada) e **decodificação nativa de GIF**.
- **Card de Destaque Cinematográfico (Billboard em Início, Séries & Filmes):** bordas arredondadas `28px` com gradientes SDF sem nenhum vazamento quadrado, sombra suave em Liquid Glass, sinopse em 2 linhas, selos Trakt (`✓ Assistido` e `★` 3 níveis), **barras segmentadas estilo Netflix** com preenchimento de progresso ao vivo, rotação automática corrigida (`8s`, pausando apenas durante trailer ao vivo) e navegação 1-toque em ambos os sentidos (`‹` / `›`, Direcional e `CH±`/`FF`/`REW`).
- **Barra Superior em Carrossel Fluido:** navegação horizontal animada com todas as abas (`Início`, `Descobrir`, `Séries`, `Filmes`, `Novelas`, `Catálogo`, `Coleções`, `Streamings`, `Netflix`, `Apple TV+`, `Max`, `Prime Video`, `Disney+`, `Globoplay`, `Paramount+`, `Canais`, `Trakt`, `Histórico`, `Letterboxd`, `Minha Lista`, **`Recomendados`** e **`MCU`** sempre ao final).
- **Temas Sazonais Vetoriais em 60 fps:** *Ano Novo*, *Natal*, *Halloween* e *Automático por data* (suprimidos automaticamente dentro da aba MCU para preservar o visual do Multiverso).

### 2. Perfis Isolados + Editor Visual com 3.360+ Avatares na TV
- **Perfis 100% independentes (Local + Nuvem):** cada perfil mantém totalmente isolados — tanto localmente ao trocar de perfil na TV quanto sincronizados no Cloudflare D1 — seu próprio **Trakt**, **Letterboxd (`@usuário` + listas públicas salvas de qualquer pessoa)**, **Histórico**, **Continuar Assistindo**, **Avaliações**, **Listas**, **Addons**, **PIN**, **idioma de interface/áudio/legendas**, **estilo e tamanho de legendas**, **player/autoplay**, **cor de destaque**, **tema sazonal** e **abas visíveis** (aplicados instantaneamente na troca de perfil).
- **Galeria Integrada na TV (3.360+ avatares):** `★ Meus Avatares` (carregado via CDN com `manifest.json` + cache permanente no D1, imune a rate-limit do GitHub) + pacotes da comunidade (**Netflix**, **Disney+**, **Prime Video**, **Séries & Filmes**, **Paramount+**, **Crunchyroll**, **Xbox**, **PlayStation**, **Pop Culture** e **Steam** com 656 avatares GIF). Liberação automática de VRAM ao alternar entre abas.
- **Reordenação local na TV & Voltar Duplo:** segure OK ou use *Reordenar perfis* para organizar a ordem local daquela TV; apertar **Voltar** duas vezes na Home abre primeiro a troca de perfis antes de sair do app.
- **CinePaulo Watch Party Nativa (Cloudflare D1) + Convites ao Vivo + Código Curto (`CP-XXXX`):** crie salas de Watch Party direto do player sem precisar de conta Nuvio, convide qualquer perfil da família em 1 clique (com **banner Liquid Glass ao vivo** na tela da outra TV para entrar já no minuto/segundo sincronizado com as preferências de áudio/legenda daquela pessoa) ou entre digitando o código curto (`CP-4821`).
- **Recomendar para Perfis + Aba `Recomendados`:** recomende qualquer filme ou série para outros perfis da família (nos Detalhes ou segurando OK no card, com avatares circulares e etiquetas rápidas) e navegue nos carrosséis organizados por remetente na aba **`Recomendados`**.

### 3. Trakt como Mestre Absoluto + QR de 1 Toque (Zero Bypass)
- **Tela Obrigatória de Conexão Trakt:** ao entrar em um perfil sem Trakt, o app exibe um painel Liquid Glass com:
  1. **QR Code Direto de 1 Toque** (`/api/profile/:id/trakt/quick-link` → `/q/:code`): aponte o celular e toque em *Autorizar* no Trakt — **sem precisar digitar senha nem Admin Token**, com verificação automática a cada 5s na TV.
  2. **Conexão Direta na TV (PKCE Device Flow):** gera código de 8 dígitos + QR de `auth.trakt.tv/activate` usando apenas o `Client ID` PKCE (sem exigir `Client Secret`).
  3. **Trava Anti-Bypass:** abrir Configurações pela tela do Trakt e voltar sem conectar reativa o bloqueio imediatamente.
- **Desconexão automática do Trakt da conta Stremio:** evita mistura de históricos quando vários perfis compartilham a mesma conta Stremio.
- **Sincronia em tempo real:** `/sync/last_activities` ultraleve a cada 75s + reconciliação estrita (`Sincronizar Trakt`) que remove fantasmas locais não assistidos no Trakt + proteção contra marcação duplicada dentro de 30 dias.
- **Calendário *"Quando você assistiu?"*:** escolha *Assistido agora*, *Na data de lançamento* ou *Data personalizada* ao marcar como visto.
- **Selo `✓` inteligente em Listas & Watchlist + Menu Segurar OK 100% Trakt:** tanto nos Detalhes quanto ao segurar OK em qualquer card do catálogo, o botão de listas mostra `✓` verde quando o título já está salvo, abre a Watchlist e suas listas pessoais do Trakt, permite **criar uma nova lista no Trakt já adicionando o título**, avaliar direto no Trakt ou recomendar para outro perfil.
- **Modal Inteligente de Avaliação no Trakt (Apple tvOS Liquid Glass):** mantém as 5 estrelas brancas fluidas estilo Disney (meia em meia estrela) com cápsula de escopo exibindo a **nota salva em cada aba (`Série`, `Temporada`, `Episódio`)**, seletores embutidos `‹ Temporada ›` e `‹ Episódio ›` para avaliar qualquer episódio de qualquer temporada sem sair do modal, badge explícito *"Sua nota salva"* / *"Ainda não avaliado"* e botão dedicado **`Remover nota`**.

### 4. Avaliações em Cascata (3 Níveis) & Aba Histórico Completa
- **Cascata inteligente em todo o app** (Home, Continuar Assistindo, Descobrir, Séries, Filmes, Coleções, Streamings, MCU, Minha Lista, Detalhes e Histórico):
  1. **Nota explícita** da Série (ou Filme);
  2. Se a série inteira não tiver nota → **média das Temporadas avaliadas** (arredondada de 0,5 em 0,5 estrela);
  3. Se nenhuma temporada tiver nota → **média dos Episódios avaliados** (e cada aba de Temporada nos Detalhes também exibe a média dos episódios daquela temporada quando ela não foi avaliada manualmente).
- **Aba Histórico (`Histórico`):**
  - **Carrossel Continuar Assistindo** no topo (com nota da série/média ou filme e opção de zerar para `00:00` ou marcar como nunca assistido).
  - **Grade completa paginada** (até 2.400 registros) com **nota da série + nota individual do episódio (`Ep ★`)** e ícone minimalista de **estrela cortada** sempre que não avaliado.
  - **Botão `Juntar episódios` + Edição Avançada de Grupos:** colapsa episódios **estritamente consecutivos** da mesma série em 1 único card exibindo apenas o último episódio da sequência (ex.: `S01E06`) e a nota da série/média; ao editar um card agrupado, um modal Liquid Glass oferece **remover todos os episódios do grupo de uma vez** ou abrir o **seletor multi-seleção** para escolher exatamente quais episódios daquela sequência remover.
  - **Modo `Editar histórico` sem piscar nem perder posição:** remova reproduções individuais, grupos ou títulos completos direto no Trakt mantendo o foco e a rolagem exatamente onde você está (ideal para editar itens no final do histórico).

### 5. Coleções Auditadas, MCU Prime, Streamings, Novelas & Canais
- **Coleção Prime: MCU & Multiverso (`MCU`):** sempre na última aba da barra superior, com **96 títulos Marvel pós-2000** (filmes e séries, sem os derivados mal avaliados da Sony) em ordem cronológica auditada, filtros *Multiverso Completo*, *Universo Principal (616)* e *Navegando o Multiverso*, além de *Filmes & Séries / Só Filmes / Só Séries* e progresso da maratona integrado ao Trakt.
- **Aba Coleções (`Collections`) + Categoria Dedicada `Terror` + Catálogo Remoto OTA:** **71 sagas auditadas (1.028 títulos verificados ao vivo no Cinemeta)** + busca ao vivo no TMDB + atualização instantânea via **`catalogs/sagas.json`** direto da CDN do GitHub (`raw.githubusercontent.com`, 0% de carga no Cloudflare Worker, cache local em disco de 0 ms e fallback automático para o backup standalone e para o catálogo embutido):
  - ***Categoria Especial Terror & Suspense (19 Coleções Completas):*** *Residência Hill & Universo Mike Flanagan* (*A Maldição da Residência Hill*, *Mansão Bly*, *Missa da Meia-Noite*, *Clube da Meia-Noite*, *A Queda da Casa de Usher* + filmes), *Universo Invocação do Mal (9)*, *Pânico / Scream (6)*, *Premonição (6)*, *Jogos Mortais / Saw (10)*, *Halloween (13)*, *Sexta-Feira 13 (12)*, *A Hora do Pesadelo / Freddy Krueger (9)*, *Brinquedo Assassino / Chucky (9)*, *Sobrenatural / Insidious (5)*, *Um Lugar Silencioso (3)*, *Atividade Paranormal (7)*, *O Exorcista & Possessões (10)*, *O Massacre da Serra Elétrica (8)*, *A Morte do Demônio / Evil Dead (6)*, *Terror de Stephen King (16)*, *Terror Moderno Aclamado A24 & Blumhouse (28)*, *Apocalipse Zumbi & Infectados (17)* e *Séries de Terror Obrigatórias (16 — From, AHS, Marianne, Hannibal, Penny Dreadful, Evil, etc.)*.
  - ***Clássicos TV Cultura, Futura & Discovery Kids (95 títulos):*** *Castelo Rá-Tim-Bum*, *Cocoricó*, *Mundo da Lua*, *Os Sete Monstrinhos*, *Os Backyardigans*, *Charlie e Lola*, *As Pistas de Blue*, *Dora*, *Barney*, *Bob o Construtor*, *LazyTown*, *Hi-5*, *Pinky Dinky Doo*, *Sid o Cientista*, *Super Why!*, *Sagwa*, *Urso na Casa Azul*, *Historinhas de Dragões*, *O Pequeno George*, *Wishbone*, *Carmen Sandiego*, *Teca na TV*, *Cyberchase*, *Zoboomafoo*, *O Mundo de Beakman*, *O Ônibus Mágico*, *Pingu*, *Pequeno Urso*, *Kipper*, *Peixonauta*, *Show da Luna*, *Irmão do Jorel*, *Tromba Trem*, etc.
  - ***Desenhos Clássicos de Baixo Estímulo (65 títulos):*** *O Pequeno Urso*, *Os Sete Monstrinhos*, *Charlie e Lola*, *Os Backyardigans*, *Pingu*, *Kipper*, *Bluey*, *Puffin Rock*, *Hilda*, *Tumble Leaf*, *Sarah & Duck*, *Oswald*, *Maisy*, *Max & Ruby*, *George o Curioso*, *Pocoyo*, *Stillwater*, *Sapo e Sapão*, etc.
  - ***Sagas Completas:*** *Barbie Completo (48 filmes e séries, de Quebra-Nozes 2001 até 2025 + Live-Action)*, *Monster High, Ever After High & Clube das Winx (16)*, *Transformers (8)*, *Clássicos Disney (65 filmes)*, *Pixar (28)*, *DreamWorks (44)*, *Looney Tunes (21)*, *Tom & Jerry (13)*, *Scooby-Doo (27)*, *Cartoon Network (37)*, *Hanna-Barbera (29)*, *Nickelodeon & Disney Channel (30)*, *Terra-Média (Senhor dos Anéis & Hobbit, sem Anéis de Poder)*, *Harry Potter (12)*, *Jogos Vorazes*, *007 James Bond (25)*, *Exterminador do Futuro (8)*, *Alien & Predador (13)*, *Planeta dos Macacos (9)*, *DC Snyderverse (16)*, *DCU*, *Gotham & Cavaleiro das Trevas (12)*, *Animações DC (30)*, *Star Wars (21)*, *Jogos Mortais (10)*, *Premonição (6)*, *Invocação do Mal (9)* e dezenas de outras.
- **Streamings + Abas Diretas + Novelas Brasileiras:** hubs gratuitos para **Netflix**, **Apple TV+**, **Max**, **Prime Video**, **Disney+**, **Globoplay** (preservando TV aberta + Globoplay) e **Paramount+** + aba dedicada **Novelas** (47 clássicas e atuais verificadas como *O Cravo e a Rosa*, *Mulheres de Areia*, *Por Amor*, *Laços de Família*, *Avenida Brasil*, *Pantanal*, *Todas as Flores*, etc.) com rolamento infinito sustentável (0% de carga no Cloudflare Worker), filtro estrito de **Originais** e **assinatura (`flatrate`)** sem aluguel misturado, **selos Trakt (`✓` e `★`) imediatos em todos os cards TMDB**, selo Liquid Glass **`Em breve`** nos Detalhes de lançamentos futuros e **Busca localizada em PT-BR no TMDB** (`/search/multi`).
- **Canais ao Vivo (`Canais`):** suporte a até 3 listas M3U gratuitas + EPG XMLTV configuráveis no Painel Web (com carregamento em 1 clique da lista gratuita **IPTV-Org Brasil**).
- **Aba Letterboxd (`Letterboxd`) — Carrosséis Apple tvOS + Listas de Qualquer Usuário:**
  - **Design em Carrosséis Horizontais + Cards de 4 Pôsteres (4-Poster Strips):** palco Hero 16:9 dinâmico + pílulas compactas `@usuário` e `+ Adicionar lista` no topo direito + até 5 carrosséis fluidos (**Minha Watchlist**, **Meu Diário & Avaliações**, **Minhas Listas & Listas Salvas**, **Rankings Oficiais Letterboxd** e **Estúdios & Gêneros**).
  - **Salve qualquer lista pública de terceiros:** achou uma lista de terror ou sci-fi de outra pessoa no Letterboxd? Cole a URL no **Painel Web Cloud Sync** ou digite `usuario/slug` no botão **`+ Adicionar lista`** na TV — o Worker busca automaticamente título, contagem e os 4 pôsteres da capa, salvando no perfil e sincronizando entre todas as TVs.
  - **16 listas oficiais e curadas prontas de fábrica:** *Letterboxd Top 500*, *Top 250 Mais Favoritados*, *Todos os Filmes da A24*, *Mais Rápidos a 1M*, *IMDb Top 250*, *Top 250 Sci-Fi / Terror / Animação / Ação / Crime / Mistério / Guerra / Documentários*, *The Criterion Collection*, *Edgar Wright's 1000 Favorites* e *Para Ver Antes de Morrer*.
  - **Zero sobrecarga no Cloudflare:** resolução de filmes para IMDb/TMDB com **cache permanente em D1** + cache de página por 6 horas; qualquer filme abre direto na tela de Detalhes do CinePaulo pronto para assistir com seus addons/Debrid e marcar no Trakt.
- **Autoplay Full HD Universal (incl. HEVC), Sincronia de Legendas por Áudio Real (FFmpeg Audio-VAD) & Seek Previews:**
  - **Seleção Automática de Fontes (`best.c`):** prioriza arquivos **Debrid/Direct em cache de alto bitrate** (`10–22 GB` 1080p BluRay/WEB-DL), aplica fator justo de `0,65×` para encodes **HEVC/x265** (evitando penalizar bons releases 10-bit x265), penaliza micro-rips supercomprimidos (YTS/1 GB) e impede *early-pick* prematuro enquanto outros addons respondem.
  - **Auto-Sync de Legendas em 3 Camadas com Motor Nativo de Áudio-VAD (`ffsubsync` em C via FFmpeg 7.1.1):**
    1. **Camada 1 — Referência MKV Ampliada (`mkvsubs.c` + `subsync.c`):** ignora trilhas *Forced/Signs*, coleta até **6 minutos à frente** (evitando falha em aberturas longas) e faz ajuste fino de `25 ms` calibrado para PT-BR ↔ EN.
    2. **Camada 2 — Sincronia Direta pelo Áudio Real do Filme (`tools/seek-decoder.c` + `subsync_correlate_vad`):** decodifica 3 trechos de 40s de áudio direto do stream via HTTP Range em background (`AAC`, `AC3`, `EAC3`, `Opus`, `Vorbis`, `MP3`, `DTS`, `FLAC`), aplica **ênfase de `1,65×` no canal Central (5.1/7.1)** + **filtro passa-banda vocal `300–3400 Hz`** + **correlação cruzada de Pearson** (`±120 s` + detecção automática de drift `23.976 ↔ 25 fps` com precisão de `25 ms`). Funciona em **qualquer MP4, BluRay Remux PGS ou MKV sem legendas embutidas**, em qualquer idioma e até com **HDMI Passthrough ativado**!
    3. **Camada 3 — Referência Externa + Fallback para 2ª Melhor Legenda:** se necessário, cruza com legenda de referência por hash/release ou testa automaticamente a 2ª melhor legenda do idioma.
  - **Prévia de Cenas ao Avançar/Voltar (`Seek Previews` via `libseekpreview.so`) + Diagnóstico ao Vivo:** liberação completa de texturas RGBA da interface ao iniciar o vídeo (`img_background()`), compatibilidade com chunks HTTP Range 206 de CDNs/Debrid (`net_range_strict(0)`), correção do bloqueio durante aquecimento do índice (`busy == 2`), card Liquid Glass 16:9 enquanto carrega e linhas ao vivo `Seek preview:` e `Sub sync:` nas **Estatísticas para Nerds**.
  - **Idiomas de Áudio e Legendas (1º / 2º / 3º) + Modo Unificado + Cloud Sync:** em *Configurações > Preferências*, escolha até **3 idiomas prioritários de Áudio** e **3 idiomas prioritários de Legenda** de forma independente — ou ative **"Mesmos idiomas para Áudio e Legendas"** para gerenciar uma única lista unificada. O filtro **"Legendas exibidas: Meus idiomas preferidos"** oculta definitivamente idiomas fora das suas escolhas e sincroniza 100% por perfil na nuvem Cloudflare D1.
  - **Tradutor Nativo de Legendas em Tempo Real (0% Cloudflare):** sem legenda em Português em desenhos clássicos (como *KND*, *Laboratório de Dexter*, *Ben 10*) ou filmes antigos? O CinePaulo traduz automaticamente legendas **externas ou embutidas em MKV** (de Inglês, Espanhol, etc. para seu 1º idioma) preservando 100% das marcações de tempo, priorizando as falas próximas ao ponto atual em < 0,5 s — e também oferece o botão manual **"Traduzir legenda"** direto no menu de Legendas do player.
  - **Player & Android TV:** avaliação rápida de episódio/temporada/filme ao final da reprodução e fileira **Continuar Assistindo na tela inicial da Android TV (`Watch Next`)**.

---

## Arquitetura Cloudflare D1 + Trakt Master

| Camada | O que sincroniza | Custo / Limite |
| :--- | :--- | :--- |
| **Cloudflare Worker + D1 (`worker/`)** | Perfis, avatares, temas, addons isolados por perfil, tokens Trakt protegidos (nunca sobrescritos por `null`), chaves TMDB/Trakt, preferências de player/legendas/abas e listas IPTV M3U | **100% gratuito** (Cloudflare Free Tier — catálogos, pôsteres, streams e rolamento infinito vão direto da TV para Cinemeta/TMDB/Trakt/Debrid, sem passar pelo Worker) |
| **Trakt API (por perfil)** | Histórico completo, Continuar Assistindo (`playback`), avaliações (filme/série/temporada/episódio), Watchlist, listas pessoais e recomendações | **100% gratuito** — 1 único `Client ID` PKCE criado em https://trakt.tv/oauth/applications atende todos os perfis |
| **TMDB API v3 (opcional)** | Recomendações *For You*, títulos/sinopses em português, pesquisa ao vivo de coleções e rolamento infinito completo em Streamings/Novelas | **100% gratuito** — chave gerada em https://www.themoviedb.org/settings/api e salva 1 vez no Painel Web |

### Como configurar o Cloud Sync + Trakt em 2 minutos
1. Abra o **Painel Web**: https://origin-plus-sync.stardew-modpack-license-worker.workers.dev e entre com seu `ADMIN_TOKEN`.
2. Cole o **Trakt Client ID** (PKCE — Callback URL: `https://origin-plus-sync.stardew-modpack-license-worker.workers.dev/api/trakt/callback`) e, opcionalmente, sua chave gratuita do **TMDB**.
3. Crie os perfis da família e clique em **Gerar Código de 6 Dígitos** no painel.
4. Na TV, toque em **Sincronizar Perfis na Nuvem** e digite o código — todos os perfis, avatares, configurações e chaves descem automaticamente.
5. Ao abrir um perfil pela primeira vez, escaneie o **QR Code de 1 Toque** com o celular e autorize o Trakt daquela pessoa. Pronto!

---

## Compilação & Testes Locais

### Rodar toda a suíte de testes (CinePaulo + Core)
```bash
bash tests/cinepaulo/run.sh
```

### Gerar APK Android TV localmente
```bash
export ANDROID_HOME=~/Android/Sdk ANDROID_SDK=~/Android/Sdk
NDK=$(ls -d "$ANDROID_HOME"/ndk/* | sort -V | tail -n1)
NDK="$NDK" SB_VERSION=4.10.0 ABIS=x86_64 bash tools/android/build-apk.sh
```
Para publicar a release assinada multi-ABI (`arm64` + `armv7` + `x86_64` + Universal), execute a workflow [`android-custom-release.yml`](.github/workflows/android-custom-release.yml) no GitHub Actions informando o número da versão.

### Deploy do Cloudflare Worker
```bash
cd worker && npx wrangler deploy
```

---

## Créditos & Licença

- Baseado no excelente trabalho open-source de [betterstremio/origin](https://github.com/betterstremio/origin) (GPL-3.0).
- Motor de vídeo Android: [AndroidX Media3 / ExoPlayer](https://github.com/androidx/media) (Apache-2.0) · Janela/Input: [SDL2](https://libsdl.org) (zlib) · Rede: [libcurl](https://curl.se) + [Mbed TLS](https://github.com/Mbed-TLS/mbedtls).
- Metadados opcionais via [TMDB API](https://www.themoviedb.org/) (este produto utiliza a API do TMDB, mas não é endossado nem certificado pelo TMDB) e [Trakt API](https://trakt.tv/).
- Licença: **GPL-3.0** — veja [LICENSE](LICENSE).
