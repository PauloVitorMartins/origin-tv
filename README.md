<p align="center">
  <img src="docs/banner.png" width="840" alt="CinePaulo — Cinema em Casa para Android TV">
</p>

<h1 align="center">CinePaulo</h1>

<p align="center">
  <em>Feito com amor para Bruna e família.</em><br>
  <strong>Experiência cinematográfica de alto nível para Android TV, Google TV e Fire TV — com perfis isolados na nuvem, Trakt como mestre absoluto, catálogos curados em ordem cronológica, ecossistema social familiar, Letterboxd e player profissional em C + OpenGL ES 2.0.</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/vers%C3%A3o-v4.22.0-111115?style=flat-square&labelColor=050507&color=ffffff" alt="v4.22.0">
  <img src="https://img.shields.io/badge/Downloader_TV-6848700-111115?style=flat-square&labelColor=050507&color=ffffff" alt="Downloader 6848700">
  <img src="https://img.shields.io/badge/Android_TV-arm64%20%7C%20armv7%20%7C%20x86__64-111115?style=flat-square&labelColor=050507&color=22222a" alt="Android TV">
  <img src="https://img.shields.io/badge/Motor-C%20%2B%20OpenGL%20ES2%20%2B%20Media3-111115?style=flat-square&labelColor=050507&color=22222a" alt="Engine">
  <img src="https://img.shields.io/badge/Cloud%20Sync-Cloudflare%20Workers%20%2B%20D1-111115?style=flat-square&labelColor=050507&color=22222a" alt="Cloudflare D1">
  <img src="https://img.shields.io/badge/Licen%C3%A7a-GPL--3.0-111115?style=flat-square&labelColor=050507&color=22222a" alt="GPL-3.0">
</p>

<p align="center">
  <a href="#instalacao-rapida-na-tv"><strong>Instalar na TV (Código: 6848700)</strong></a> ·
  <a href="#em-movimento"><strong>Vídeos</strong></a> ·
  <a href="#galeria-visual-completa"><strong>Galeria 1080p</strong></a> ·
  <a href="#diferenciais-do-cinepaulo"><strong>Diferenciais</strong></a> ·
  <a href="#arquitetura-zero-custo"><strong>Arquitetura</strong></a> ·
  <a href="#guia-completo-como-configurar-do-zero"><strong>Tutorial do Zero</strong></a> ·
  <a href="#compilacao-e-testes"><strong>Compilação</strong></a>
</p>

---

## Instalação Rápida na TV

O CinePaulo usa o pacote exclusivo `io.github.paulovitormartins.origin`, instalando **lado a lado** sem conflitar com o Stremio ou com o Origin original.

| Método | Código / Link | Descrição |
| :--- | :--- | :--- |
| **App Downloader (Android TV / Google TV / Fire TV)** | **`6848700`** | Abra o app **Downloader (AFTVnews)** na TV, digite **`6848700`** e clique em **Go** para baixar sempre o APK Universal (`arm64` + `armv7`) mais recente |
| **Download Direto Permanente** | https://origin-plus-sync.stardew-modpack-license-worker.workers.dev/tv | Redireciona automaticamente para o APK Universal da última release |
| **Releases no GitHub** | https://github.com/PauloVitorMartins/origin-tv/releases/latest | APKs assinados por arquitetura (`arm64`, `armv7`, `x86_64` e Universal) |

> **Auto-atualização integrada:** após instalar a primeira vez, basta abrir *Configurações › Sobre* dentro do CinePaulo na TV para baixar e instalar novas versões automaticamente.

---

## Em Movimento

Capturas reais gravadas diretamente na Android TV (`1920×1080`) rodando a build **`v4.22.0`**:

### 1. Nova Identidade Concêntrica `CP` & Abertura Cinematográfica em 4 Atos (60 fps)
Monograma circular concêntrico (**`C` quase completo envolvendo o `P` circular com prisma *play* `▶` no centro exato**), coreografia em 4 atos (ignição do prisma `▶` → rotação contrária das lentes `P` e `C` com ondas concêntricas de foco e feixe anamórfico → convergência tipográfica de *tracking* + varreduras duplas de luz → *lens push-through dissolve*).

<p align="center">
  <img src="docs/videos/01-intro-cinepaulo.gif" width="840" alt="Animação de abertura CinePaulo v4.22.0">
</p>
<p align="center">
  <sub><a href="docs/videos/01-intro-cinepaulo.mp4">Assistir / baixar vídeo original em 1080p (MP4)</a></sub>
</p>

### 2. Navegação Fluida pelas Abas (MCU Multiverso → Letterboxd → Histórico Trakt)
Carrossel superior fluido em 60 fps com transições suaves, capas em RGBA 32-bit sem compressão destrutiva e atualização dinâmica de planos de fundo em tempo real.

<p align="center">
  <img src="docs/videos/02-tour-navegacao.gif" width="840" alt="Tour de navegação pelas abas do CinePaulo">
</p>
<p align="center">
  <sub><a href="docs/videos/02-tour-navegacao.mp4">Assistir / baixar vídeo original em 1080p (MP4)</a></sub>
</p>

---

## Galeria Visual Completa

Todas as capturas abaixo foram tiradas em **Full HD (1920×1080)** com 100% dos pôsteres, fundos, metadados e avatares carregados:

### Identidade, Perfis Isolados & Onboarding Trakt
| Abertura Cinematográfica `CP` (v4.22.0) | Seleção de Perfis com Avatares Circulares & Dock Liquid Glass |
| :---: | :---: |
| ![Splash CinePaulo](docs/screenshots/01-splash-animacao.png) | ![Seleção de Perfis](docs/screenshots/02-perfis.png) |

| Editor de Perfil na TV (Cloud Sync + 3.360+ Avatares) | Conexão Trakt Obrigatória (QR 1-Toque & PKCE Zero-Bypass) |
| :---: | :---: |
| ![Editor de Perfil](docs/screenshots/03-editor-perfil.png) | ![Trakt QR Gate](docs/screenshots/19-trakt-qr-gate.png) |

### Início Editorial, Descoberta & Detalhes
| Início com Hero Billboard (`>= 73%`) & Barras Segmentadas | Minha Lista Trakt & Melhores Escolhas na Home |
| :---: | :---: |
| ![Home Billboard](docs/screenshots/04-home-billboard.png) | ![Home Minha Lista](docs/screenshots/05-home-minha-lista.png) |

| Aba Descobrir Personalizada (Mix Trakt + TMDB + Surpreenda-me) | Tela de Detalhes Completa (Elenco, Fontes, Trakt & Social) |
| :---: | :---: |
| ![Aba Descobrir](docs/screenshots/06-descobrir.png) | ![Detalhes do Filme](docs/screenshots/07-detalhes-filme.png) |

### Críticas, Universos Curados, Streamings & Novelas
| Notas Consolidadas (Trakt, TMDB, IMDb, RT, Metacritic) & Críticas | Aba Coleções (71 Sagas Auditadas, Terror, Clássicos & Busca TMDB) |
| :---: | :---: |
| ![Avaliações e Críticas](docs/screenshots/08-avaliacoes-criticas.png) | ![Aba Coleções](docs/screenshots/10-colecoes.png) |

| Coleção Prime: MCU & Multiverso (96 Títulos em Ordem Cronológica) | Streamings Integrados (Netflix, Apple TV+, Max, Prime, Disney+, Globoplay) |
| :---: | :---: |
| ![MCU Multiverso](docs/screenshots/14-mcu-multiverso.png) | ![Aba Streamings](docs/screenshots/11-streamings.png) |

| Aba Dedicada de Novelas Brasileiras (Clássicas & Atuais) | Histórico Completo Trakt (Continuar Assistindo + Juntar Episódios) |
| :---: | :---: |
| ![Aba Novelas](docs/screenshots/09-novelas.png) | ![Aba Histórico](docs/screenshots/12-historico.png) |

### Letterboxd, Social Familiar & Configurações Profissionais
| Hub Letterboxd (Carrosséis Apple tvOS + 4-Poster Strips) | Lista Letterboxd com Selos Trakt & Play Direto |
| :---: | :---: |
| ![Hub Letterboxd](docs/screenshots/13-letterboxd.png) | ![Lista Letterboxd](docs/screenshots/20-letterboxd-lista.png) |

| Menu de Perfil, Hub de Atividade & Mensagens Familiares | Áudio & Legendas Unificados com Prévia ao Vivo |
| :---: | :---: |
| ![Menu Social](docs/screenshots/15-menu-social.png) | ![Áudio e Legendas](docs/screenshots/16-config-audio-legendas.png) |

<p align="center">
  <img src="docs/screenshots/17-config-sobre.png" width="760" alt="Configurações Sobre com novo ícone obsidiana CP v4.21.0">
  <br><sub><strong>Configurações › Sobre:</strong> novo ícone obsidiana <code>CP</code> 1024×1024, auto-atualizador dedicado do CinePaulo e monitor independente do upstream.</sub>
</p>

---

## Diferenciais do CinePaulo

### 1. Identidade Visual `CP` & Engenharia Gráfica 60 fps
- **Novo Monograma Circular Concêntrico `CP` + Prisma `▶` (v4.22.0):** `C` quase fechado envolvendo um `P` 100% concêntrico com canal orbital uniforme e prisma *play* (`▶`) esculpido no centro exato, renderizado em tempo real por **4 texturas alfa 4× supersampled disjuntas** (`brand_play`, `brand_p`, `brand_c`, `splashicon`) com versão *box-filtered* dedicada para tamanhos compactos — zero emendas de alfa e nitidez absoluta de 24 px até 4K.
- **Animação de Entrada em 4 Atos (60 fps):** ignição do prisma `▶` dentro de um visor óptico → rotação contrária das lentes concêntricas `P` (`+32°→0°`) e `C` (`-46°→0°`) com ondas concêntricas de foco e feixe horizontal anamórfico → revelação tipográfica com convergência óptica de *tracking* (`Cine` Light 300 + `Paulo` Bold 800) e varreduras duplas de luz especular → *lens push-through dissolve*.
- **Arte sem Compressão Destrutiva (RGBA 32-bit):** desativação de compressão ETC1/ETC2 em pôsteres, fundos, prévias e avatares, suporte nativo a **PNG circular transparente com sombra radial pura** (sem caixas ou fundos falsos) e **decodificação nativa de GIF**.
- **Hero Billboard Cinematográfico:** bordas arredondadas `28px` sem vazamentos, modo *showcase* na abertura (rola automaticamente os destaques sem disparar trailer indesejado até você interagir), barras segmentadas estilo Netflix, selos Trakt e **curadoria editorial com filtro mínimo de aprovação `≥ 73%`** (priorizando `IMDb → Rotten Tomatoes → TMDB → Trakt` com normalização unificada).
- **Temas Sazonais Vetoriais em 60 fps:** *Dia dos Namorados*, *Halloween*, *Natal*, *Ano Novo* e *Automático por data* (com carrossel temático dedicado na Home e supressão automática na aba MCU para preservar a estética do Multiverso).

### 2. Perfis 100% Isolados + Cloud Sync + 3.360+ Avatares
- **Isolamento Total Local e na Nuvem (Cloudflare D1):** cada perfil da casa mantém completamente separados seu próprio **Trakt**, **Letterboxd**, **Histórico**, **Continuar Assistindo**, **Avaliações**, **Listas**, **Addons**, **PIN**, **idiomas de interface/áudio/legendas**, **aparência de legendas**, **autoplay**, **cor de destaque**, **tema sazonal** e **abas visíveis**.
- **Editor de Perfil & Galeria Integrada na TV:** `★ Meus Avatares` (carregado via CDN do seu repositório GitHub com cache no D1) + mais de **3.360 avatares da comunidade** (**Netflix**, **Disney+**, **Prime Video**, **Séries & Filmes**, **Paramount+**, **Crunchyroll**, **Xbox**, **PlayStation**, **Pop Culture** e **Steam** com 656 GIFs animados), com liberação inteligente de VRAM por aba.
- **Usabilidade Pensada para Sala de Estar:** reordenação local da ordem dos perfis na TV, clique em qualquer card sempre abrindo Detalhes (sem play acidental), menu **Segurar OK** unificado em todas as abas e busca, e **Voltar duplo** na Home levando primeiro para a troca de perfis antes de encerrar o app.

### 3. Ecossistema Social Familiar (Watch Party, Recomendações & Mensagens)
- **CinePaulo Watch Party Nativa (Cloudflare D1 + Código Curto `CP-XXXX`):** crie salas direto no player sem precisar de conta externa, convide perfis da família em 1 clique com notificação ao vivo na TV convidada (entrando sincronizado no minuto exato, preservando o áudio/legenda preferidos de cada pessoa), envie reações em tempo real e avalie juntos ao final do filme/episódio.
- **Recomendar para Perfis + Pop-ups Temáticos:** recomende filmes/séries para qualquer perfil com etiquetas rápidas (como ***Assistir Juntos***, que dispara um pop-up especial com corações na abertura do perfil convidado), navegação entre múltiplas recomendações (*Próxima* / *Ver todas*), carrossel dedicado logo abaixo de *Continuar Assistindo* com o nome de quem indicou e limpeza automática assim que o título é assistido.
- **Mensagens Rápidas & Hub de Atividade:** envie recados rápidos entre perfis com entrega imediata em pop-up discreto (tanto no menu quanto no player sem atrapalhar o filme), contador e caixa de **Mensagens Não Lidas** limpa automaticamente ao navegar e status de presença dos perfis no menu superior.

### 4. Trakt como Mestre Absoluto, Avaliações em Cascata & Histórico Cirúrgico
- **Onboarding Obrigatório sem Bypass:** perfis sem Trakt exibem a tela dedicada com **QR Code de 1 Toque** (autorize direto no celular sem senha nem token de admin, com verificação automática a cada 5s) e **Device Flow PKCE** na TV.
- **Sincronia Contínua e Reconciliação Estrita:** polling ultraleve em `/sync/last_activities`, proteção contra marcações duplicadas em menos de 30 dias, desconexão automática do Trakt herdado da conta Stremio para evitar mistura de perfis e botão **Sincronizar Trakt** que remove fantasmas locais.
- **Modal de Avaliação 5 Estrelas (Meia em Meia) + 3 Escopos:** animação fluida de 5 estrelas brancas com abas integradas para avaliar **Série**, **Temporada** ou **Episódio** (com seletores `‹ Temporada ›` e `‹ Episódio ›` no próprio modal, exibição da nota salva e botão de remover nota) + calendário *"Quando você assistiu?"* (*Agora*, *Data de lançamento* ou *Data personalizada*).
- **Avaliações em Cascata (3 Níveis) em Todo o App:** se a série não tiver nota própria, o app calcula e exibe automaticamente a **média das temporadas avaliadas**; se nenhuma temporada foi avaliada, exibe a **média dos episódios avaliados** (além do selo minimalista de estrela cortada no Histórico quando ainda sem nota).
- **Aba Histórico Profissional:** carrossel *Continuar Assistindo* editável no topo (zerar para `00:00` ou remover progresso) + grade completa com nota da série e nota individual do episódio (`Ep ★`), modos exclusivos **`Juntar episódios`** (agrupa episódios consecutivos da mesma série com modal para apagar o grupo inteiro ou escolher episódios específicos) e **`Remover repetidos`** (mantém apenas a última exibição), além de **`Editar histórico`** sem piscar nem perder a posição da rolagem.

### 5. Catálogos Curados, MCU Prime, Streamings, Novelas, Canais & Letterboxd
- **Coleção Prime — MCU & Multiverso (`MCU`):** sempre na última aba da barra superior, com **96 títulos Marvel pós-2000** (filmes e séries, sem os derivados mal avaliados da Sony) em ordem cronológica auditada, filtros *Multiverso Completo*, *Universo Principal (616)* e *Navegando o Multiverso*, filtro *Filmes / Séries*, barra de progresso da maratona e estética exclusiva do Multiverso.
- **Aba Coleções (`71 Sagas · 1.028 Títulos Auditados`) + Catálogo OTA:** atualização instantânea via JSON remoto sem precisar recompilar o APK, busca ao vivo no TMDB e categorias completas:
  - **Terror & Suspense (19 sagas):** *Residência Hill & Universo Mike Flanagan*, *Invocação do Mal*, *Pânico*, *Premonição*, *Jogos Mortais*, *Halloween*, *Sexta-Feira 13*, *Freddy Krueger*, *Chucky*, *Sobrenatural*, *Um Lugar Silencioso*, *Atividade Paranormal*, *Exorcista*, *Massacre da Serra Elétrica*, *Evil Dead*, *Stephen King*, *Terror Moderno A24/Blumhouse*, *Zumbis* e *Séries de Terror*.
  - **Infantil & Nostalgia:** *Clássicos TV Cultura, Futura & Discovery Kids (95 títulos)*, *Desenhos Clássicos de Baixo Estímulo (65 títulos)*, *Barbie Completo (48 obras)*, *Clássicos Disney (65)*, *Pixar (28)*, *DreamWorks (44)*, *Scooby-Doo (27)*, *Cartoon Network (37)*, *Hanna-Barbera (29)*, *Looney Tunes (21)*, *Tom & Jerry (13)*.
  - **Grandes Sagas:** *Terra-Média (Senhor dos Anéis & Hobbit, sem Anéis de Poder)*, *Harry Potter*, *Jogos Vorazes*, *Star Wars*, *007*, *Exterminador do Futuro*, *Alien & Predador*, *Planeta dos Macacos*, *DC Snyderverse*, *DCU*, *Animações DC (30)* e muito mais.
- **Streamings + Abas Diretas + Novelas Brasileiras + Canais IPTV:** hubs completos para **Netflix**, **Apple TV+**, **Max**, **Prime Video**, **Disney+**, **Globoplay** e **Paramount+** com filtro estrito de **Originais**, selo **`Em breve`** nos Detalhes, **rolamento infinito sustentável** (0% de carga no Cloudflare Worker), aba **Novelas** (clássicas e atuais como *Vale Tudo*, *A Viagem*, *O Cravo e a Rosa*, *Avenida Brasil*, *Roque Santeiro*) e suporte a até 3 listas **M3U + EPG XMLTV** na aba **Canais**.
- **Aba Letterboxd:** carrosséis Apple tvOS com cards de **4 pôsteres (*4-Poster Strips*)**, 16 rankings oficiais prontos (*Letterboxd Top 500*, *A24*, *Criterion*, *IMDb Top 250*, *Top 250 Terror/Sci-Fi/Animação*), sincronização do `@usuário` por perfil e importação em 1 clique de **qualquer lista pública de terceiros** pelo Painel Web ou na TV (`+ Adicionar lista`).

### 6. Player Profissional: Autoplay Full HD/HEVC, Áudio-VAD SubSync & Tradução IA
- **Seleção Automática Inteligente (`best.c`):** prioriza streams **Debrid/Direct em cache de alta qualidade (`10–22 GB` Full HD / 4K)**, aplica fator justo de `0,65×` para encodes **HEVC/x265** de qualidade e penaliza micro-rips supercomprimidos.
- **Motor Nativo de Sincronização de Legendas em 3 Camadas (`ffsubsync` em C via FFmpeg 7.1.1):**
  1. **Camada 1 — Referência MKV Embutida:** ignora trilhas *Forced/Signs*, analisa até 6 min à frente e faz ajuste fino de `25 ms`.
  2. **Camada 2 — Sincronia pelo Áudio Real (Audio-VAD):** decodifica 3 janelas de áudio via HTTP Range em segundo plano (`AAC/AC3/EAC3/Opus/DTS/FLAC`), enfatiza o **canal central (`1,65×`)** com filtro passa-banda vocal **`300–3400 Hz`** e aplica correlação cruzada de Pearson (`±120 s` + correção automática de drift `23.976 ↔ 25 fps`). Funciona mesmo com **HDMI Passthrough** ativo e sem legendas embutidas!
  3. **Camada 3 — Referência Externa & Fallback Inteligente.**
- **Idiomas de Áudio e Legendas (1º / 2º / 3º) + Modo Unificado + Cloud Sync:** configure até 3 idiomas prioritários de forma unificada (*"Mesmos idiomas para Áudio e Legendas"*) ou independente, com ordenação automática da lista de legendas segundo suas preferências, filtro estrito *"Meus idiomas preferidos"* e sincronização na nuvem por perfil.
- **Tradução Nativa de Legendas em Tempo Real:** traduz automaticamente legendas embutidas ou externas (ex.: Inglês → Português) preservando 100% dos *timecodes* e priorizando as falas ao redor do minuto atual em menos de `0,5 s`, sem pop-ups invasivos.
- **Prévia de Cenas ao Avançar/Voltar (`Seek Previews` via `libseekpreview.so`) + *Watch Next*:** miniaturas em tempo real ao avançar/retroceder, aviso de próximo episódio com avaliação rápida integrada e fileira *Continuar Assistindo* na tela inicial da Android TV.

---

## Arquitetura Zero-Custo

O CinePaulo foi arquitetado para rodar indefinidamente no **plano gratuito da Cloudflare**, mantendo o tráfego pesado fora do Worker:

| Camada | Responsabilidade | Custo |
| :--- | :--- | :--- |
| **App Nativo Android TV (C / GLES2 / Media3)** | Interface 60 fps, cache de imagens, reprodução 4K/HDR, Seek Previews, Audio-VAD SubSync e consumo direto de Cinemeta, TMDB, Trakt e Addons | **Gratuito** |
| **Cloudflare Worker + D1 + KV + Workers AI (`worker/`)** | Painel Web, pareamento em 6 dígitos, perfis/avatares, configurações sincronizadas, tokens Trakt protegidos, Watch Party, caixa social de mensagens/recomendações e cache permanente de links Letterboxd | **Gratuito** (Cloudflare Free Tier) |
| **Trakt API v2 (OAuth PKCE)** | Fonte da verdade para Histórico, Continuar Assistindo (`playback`), Avaliações (3 níveis), Watchlist e Listas pessoais de cada perfil | **Gratuito** |
| **TMDB API v3** | Metadados e buscas em PT-BR, Streamings com rolamento infinito, Novelas, Coleções ao vivo e recomendações *Para Você* | **Gratuito** |
| **Stremio + Addons + Debrid (opcional)** | Fontes de vídeo em alta velocidade (Real-Debrid, TorBox, AllDebrid ou P2P/HTTP) | Stremio gratuito · Debrid opcional |

---

## Guia Completo: Como Configurar do Zero

Qualquer pessoa pode subir sua própria instância 100% privada e independente do **CinePaulo** seguindo os 7 passos abaixo.

### O que você vai precisar
- Uma conta gratuita no **GitHub** (para compilar via Actions e hospedar avatares opcionais)
- Uma conta gratuita na **Cloudflare** (para o Cloud Sync, Painel Web, Watch Party e Mensagens)
- Uma conta gratuita no **Stremio** (+ um serviço **Debrid** como Real-Debrid ou TorBox, altamente recomendado para reprodução instantânea em Full HD/4K)
- Uma conta gratuita no **Trakt** para cada pessoa/perfil da casa (e 1 aplicativo OAuth gratuito criado uma única vez)
- Uma chave gratuita de API do **TMDB**
- *(Opcional)* Uma conta gratuita no **Letterboxd**

---

### Passo 1 — Criar sua conta Stremio e configurar os Addons
1. Crie uma conta gratuita em [stremio.com](https://www.stremio.com/) (pode ser uma conta principal para a casa — o CinePaulo isola os addons e o histórico de cada perfil automaticamente).
2. *(Recomendado)* Assine um serviço Debrid (ex.: [Real-Debrid](https://real-debrid.com/) ou [TorBox](https://torbox.app/)) e copie sua **API Key**.
3. Instale seus addons preferidos na conta Stremio (ex.: **Torrentio**, **MediaFusion**, **Comet** configurados com sua chave Debrid; e addons de legenda como **OpenSubtitles v3**, **SubDL**, **SubSource**).
   > **Dica:** no CinePaulo, ao criar novos perfis você escolhe se deseja herdar ou isolar os addons do primeiro perfil.

---

### Passo 2 — Criar o Aplicativo OAuth do Trakt (1 vez para toda a família)
1. Acesse [trakt.tv/oauth/applications](https://trakt.tv/oauth/applications) logado na sua conta Trakt e clique em **New Application**.
2. Preencha:
   - **Name:** `CinePaulo` (ou o nome que preferir)
   - **Redirect URI:** `https://<SEU-WORKER>.workers.dev/api/trakt/callback` *(você terá o endereço exato no Passo 4 — pode editar depois)*
   - **Permissions:** marque `/checkin` e `/scrobble`
3. Salve e anote o **Client ID** (e o **Client Secret**, se quiser ativar também a conexão direta pelo Painel Web).
4. Cada pessoa da família só precisa ter sua própria conta gratuita em [trakt.tv](https://trakt.tv/) — **um único Client ID atende todos os perfis**.

---

### Passo 3 — Gerar sua Chave Gratuita do TMDB
1. Crie uma conta gratuita em [themoviedb.org](https://www.themoviedb.org/).
2. Vá em **Configurações → API** ([themoviedb.org/settings/api](https://www.themoviedb.org/settings/api)) → **Solicitar chave de API → Developer**.
3. Copie a **Chave da API (v3 auth)** (32 caracteres hexadecimais). Ela ativa busca localizada em PT-BR, Streamings com rolamento infinito, Novelas e recomendações personalizadas.

---

### Passo 4 — Subir seu Próprio Backend na Cloudflare (100% Gratuito)
No computador (com **Node.js 20+** instalado):

```bash
# 1. Entre na pasta do Worker e instale as dependências
cd worker
npm install

# 2. Faça login na sua conta Cloudflare gratuita
npx wrangler login

# 3. Crie o banco D1 e o namespace KV
npx wrangler d1 create cinepaulo-sync-db
npx wrangler kv namespace create SYNC_KV
```

4. Abra [`worker/wrangler.jsonc`](worker/wrangler.jsonc) e substitua:
   - `database_id` pelo ID retornado no `d1 create`
   - `id` do `SYNC_KV` pelo ID retornado no `kv namespace create`
   - `AVATARS_GITHUB_REPO` pelo seu repositório de avatares (Passo 5) ou deixe o padrão
5. Defina sua senha de administrador do Painel Web (`ADMIN_TOKEN`) e faça o deploy:

```bash
npx wrangler secret put ADMIN_TOKEN
# Digite uma senha forte e pressione Enter

NODE_OPTIONS="--dns-result-order=ipv4first" npx wrangler deploy
```

6. Ao final, o Wrangler exibirá a URL do seu Painel Web (ex.: `https://origin-plus-sync.<seu-subdominio>.workers.dev`). Volte ao **Passo 2** no Trakt e confirme que a **Redirect URI** está apontando para `https://<SEU-DOMINIO>/api/trakt/callback`.

---

### Passo 5 — *(Opcional)* Criar sua Galeria Pessoal de Avatares no GitHub
1. Crie um repositório público no GitHub (ex.: `seu-usuario/meus-avatares`).
2. Suba suas imagens PNG/JPG/WebP/GIF (inclusive PNGs redondos com fundo transparente!) e adicione um arquivo `manifest.json` na raiz:

```json
{
  "avatars": [
    { "name": "Paulo", "file": "paulo.png" },
    { "name": "Bruna", "file": "bruna.png" }
  ]
}
```

3. Coloque `"AVATARS_GITHUB_REPO": "seu-usuario/meus-avatares"` em `worker/wrangler.jsonc` e rode `npx wrangler deploy`. Suas fotos aparecerão automaticamente na aba **`★ Meus Avatares`** dentro da TV e no Painel Web!

---

### Passo 6 — Configurar o Painel Web & Criar os Perfis
1. Acesse a URL do seu Worker no navegador e faça login com o `ADMIN_TOKEN` criado no Passo 4.
2. Em **Chaves & Integrações Globais**, salve:
   - **Trakt Client ID** (e **Client Secret** opcional)
   - **TMDB API Key (v3)**
   - *(Opcional)* Até 3 URLs de listas **IPTV M3U** + **EPG XMLTV** (há um botão de 1 clique para carregar a lista gratuita *IPTV-Org Brasil*).
3. Crie os perfis da família (nome, avatar, PIN opcional e `@usuário` do **Letterboxd** + listas públicas do Letterboxd que desejar fixar).
4. Clique em **Gerar Código de 6 Dígitos** para parear sua primeira TV.

---

### Passo 7 — Instalar na Android TV / Google TV / Fire TV e Parear
1. **Forma mais rápida (Downloader na TV):** abra o app **Downloader (by AFTVnews)** na sua TV, digite o código permanente **`6848700`** e clique em **Go** — ele baixa e abre automaticamente o instalador do APK Universal (`arm64` + `armv7`) mais recente.
   - Alternativamente, baixe o APK em [Releases](https://github.com/PauloVitorMartins/origin-tv/releases/latest) e instale via pendrive USB ou `adb install`:
     ```bash
     adb install -r io.github.paulovitormartins.origin_<versao>_android.apk
     ```
   > **Ative "Fontes desconhecidas"** nas configurações da TV para o app Downloader / gerenciador de arquivos.
2. Abra o **CinePaulo** na TV e faça login na sua conta **Stremio** (QR Code no celular ou e-mail/senha).
3. Na tela **"Quem está assistindo?"**, selecione **Sincronizar Perfis na Nuvem** e informe `URL_DO_SEU_WORKER#CODIGO6` (ou apenas o código de 6 dígitos caso o Worker padrão já esteja configurado).
4. Todos os perfis, avatares, chaves (TMDB/Trakt), preferências de idioma/legendas e listas descem automaticamente para a TV.
5. Ao abrir cada perfil pela primeira vez, aponte a câmera do celular para o **QR Code de 1 Toque** e toque em **Autorizar** no Trakt. Pronto — sua sala de cinema está 100% sincronizada!

---

## Compilação e Testes

### Executar toda a suíte de testes automatizados (C + Core + Worker)
```bash
bash tests/cinepaulo/run.sh
bash tests/recs/run.sh
```

### Compilar APK Android TV localmente
```bash
export ANDROID_HOME=~/Android/Sdk
SB_VERSION=4.22.0 ABIS=x86_64 bash tools/android/build-apk.sh
```
Para gerar e publicar releases assinadas multi-ABI (`arm64-v8a` + `armeabi-v7a` + `x86_64` + Universal), utilize a workflow GitHub Actions em [`.github/workflows/android-custom-release.yml`](.github/workflows/android-custom-release.yml).

---

## Créditos & Licença

- Baseado no projeto open-source [betterstremio/origin](https://github.com/betterstremio/origin) (**GPL-3.0**).
- Motor de vídeo Android: [AndroidX Media3 / ExoPlayer](https://github.com/androidx/media) (Apache-2.0) · Janela/Input: [SDL2](https://libsdl.org) (zlib) · Rede: [libcurl](https://curl.se) + [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) · Decodificação de prévias e áudio: [FFmpeg](https://ffmpeg.org) (LGPL-2.1).
- Metadados opcionais via [TMDB API](https://www.themoviedb.org/) *(este produto utiliza a API do TMDB, mas não é endossado nem certificado pelo TMDB)*, [Trakt API](https://trakt.tv/) e [Letterboxd](https://letterboxd.com/).
- Distribuído sob a licença **GNU General Public License v3.0** — veja [`LICENSE`](LICENSE).
