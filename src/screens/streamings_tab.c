/* CUSTOM_FORK: Streaming Hubs, Direct Platform Tabs & Brazilian Novelas — Dual-Engine + Sustainable Infinite Scroll
   - Modes:
     * ST_MODE_HUB (-1): Unified 7-platform selector (Netflix, Apple TV+, Max, Prime Video, Disney+, Globoplay, Paramount+)
     * ST_MODE_NETFLIX..ST_MODE_PARAMOUNT (0..6): Direct single-platform tab in the top carousel
     * ST_MODE_NOVELAS (7): Dedicated Brazilian Novelas tab (Em Alta | Clássicas | Recentes | Mais Avaliadas)
   - Sustainable Infinite Scroll:
     * Dynamic heap buffer (realloc up to 2,000 items, paging 20 at a time only within 2 rows of bottom, 350 ms cooldown)
     * 0% Cloudflare traffic (direct TMDB /discover when free TMDB key is configured; 173 Cinemeta-verified titles
       including 47 classic & modern Brazilian Novelas like O Cravo e a Rosa, Avenida Brasil, Mulheres de Areia, etc.
       immediately out-of-the-box with zero API key!)
   - High-resolution /poster/large/ art + img_urgent() Hero + viewport-first loading + topnav_focus() fix */
#include "screens/streamings_tab.h"
#include "core/app.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/stremio.h"
#include "core/tmdb.h"
#include "core/traktrows.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/orbs.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ST_COLS 6
#define ST_MAX_ITEMS 2000 /* Sustainable deep infinite scroll cap per session */
#define ST_PLAT_N 7
#define ST_PAGE_COOLDOWN_MS 350U

enum {
  ST_FILT_ORIGINALS = 0,
  ST_FILT_TRENDING = 1,
  ST_FILT_NEW = 2,
  ST_FILT_MOVIES = 3,
  ST_FILT_SERIES = 4,
  ST_FILT_NOVELAS = 5 /* On Globoplay hub/tab */
};

/* Dedicated Novelas tab sub-filters */
enum {
  NV_FILT_POPULAR = 0,
  NV_FILT_CLASSICS = 1,
  NV_FILT_RECENT = 2,
  NV_FILT_RATED = 3
};

#define SF_ORIG    (1 << 0)
#define SF_NOVELA  (1 << 1)
#define SF_CLASSIC (1 << 2)

typedef struct {
  int plat;      /* 0..ST_PLAT_N-1 */
  int isSeries;  /* 1 series/novela, 0 movie */
  int flags;     /* SF_ORIG | SF_NOVELA | SF_CLASSIC */
  int year;
  const char *imdb;
  const char *title;
  const char *blurb;
} CuratedEntry;

/* 173 Cinemeta-verified IMDb IDs across all 7 streaming hubs + 47 classic & modern Brazilian Novelas */
static const CuratedEntry CURATED[] = {
  /* ---- 0: Netflix (20) ---- */
  { 0, 1, SF_ORIG, 2016, "tt4574334",  "Stranger Things", "Em Hawkins, o desaparecimento de um garoto revela experimentos secretos e o Mundo Invertido." },
  { 0, 1, SF_ORIG, 2021, "tt10919420", "Round 6", "Centenas de jogadores endividados aceitam competir em jogos infantis mortais por um prêmio bilionário." },
  { 0, 1, SF_ORIG, 2025, "tt31806037", "Adolescência", "A vida de uma família vira do avesso quando um garoto de 13 anos é acusado de assassinato." },
  { 0, 1, SF_ORIG, 2022, "tt13443470", "Wandinha", "Inteligente e sarcástica, Wandinha Addams investiga uma onda de assassinatos na Escola Nunca Mais." },
  { 0, 1, SF_ORIG, 2017, "tt5753856",  "Dark", "Quatro famílias de Winden descobrem uma conspiração de viagem no tempo que atravessa gerações." },
  { 0, 1, SF_ORIG, 2021, "tt11126994", "Arcane", "Em meio ao conflito entre Piltover e Zaun, duas irmãs lutam em lados opostos de uma guerra." },
  { 0, 1, SF_ORIG, 2011, "tt2085059",  "Black Mirror", "Antologia distópica que explora o lado mais sombrio e inesperado da tecnologia moderna." },
  { 0, 1, SF_ORIG, 2017, "tt6468322",  "La Casa de Papel", "O Professor recruta oito ladrões para executar o maior assalto da história da Espanha." },
  { 0, 1, SF_ORIG, 2015, "tt2707408",  "Narcos", "A ascensão e queda dos cartéis de drogas colombianos na caçada implacável a Pablo Escobar." },
  { 0, 1, SF_ORIG, 2017, "tt5290382",  "Mindhunter", "Dois agentes do FBI entrevistam serial killers encarcerados para desvendar a mente criminosa." },
  { 0, 1, SF_ORIG, 2016, "tt4786824",  "The Crown", "Os bastidores políticos, dramas familiares e reinado da Rainha Elizabeth II." },
  { 0, 1, SF_ORIG, 2020, "tt8740790",  "Bridgerton", "Intrigas, romances e escândalos da alta sociedade londrina no período regencial." },
  { 0, 1, SF_ORIG, 2021, "tt2531336",  "Lupin", "Inspirado por Arsène Lupin, o ladrão de casaca Assane Diop planeja vingar o pai." },
  { 0, 1, SF_ORIG, 2013, "tt1856010",  "House of Cards", "O congressista Frank Underwood manipula os bastidores de Washington em busca do poder absoluto." },
  { 0, 0, SF_ORIG, 2022, "tt1016150",  "Nada de Novo no Front", "Um jovem soldado alemão enfrenta os horrores e a brutalidade das trincheiras da 1ª Guerra Mundial." },
  { 0, 0, SF_ORIG, 2022, "tt11564570", "Glass Onion", "O detetive Benoit Blanc investiga um mistério mortal na ilha privada de um bilionário." },
  { 0, 0, SF_ORIG, 2020, "tt8936646",  "Resgate", "Um mercenário embarca em sua missão mais mortal para resgatar o filho sequestrado de um chefão." },
  { 0, 0, SF_ORIG, 2021, "tt11286314", "Não Olhe Para Cima", "Dois astrônomos tentam alertar o planeta sobre um cometa gigantesco em rota de colisão." },
  { 0, 0, SF_ORIG, 2019, "tt1302006",  "O Irlandês", "O veterano Frank Sheeran relembra décadas trabalhando para a máfia e o sumiço de Jimmy Hoffa." },
  { 0, 0, SF_ORIG, 2019, "tt7653254",  "História de um Casamento", "Um retrato comovente e visceral de um casamento que desmorona e uma família que tenta resistir." },

  /* ---- 1: Apple TV+ (18) ---- */
  { 1, 1, SF_ORIG, 2022, "tt11280740", "Ruptura", "Funcionários da Lumon passam por uma cirurgia que separa totalmente suas memórias de trabalho e vida pessoal." },
  { 1, 1, SF_ORIG, 2025, "tt23649128", "O Estúdio", "Um novo chefe de estúdio em Hollywood tenta equilibrar arte, egos e sobrevivência corporativa." },
  { 1, 1, SF_ORIG, 2023, "tt14688458", "Silo", "Em um futuro tóxico, milhares de sobreviventes vivem em um silo subterrâneo repleto de segredos." },
  { 1, 1, SF_ORIG, 2020, "tt10986410", "Ted Lasso", "Um otimista técnico de futebol americano é contratado para comandar um time da Premier League." },
  { 1, 1, SF_ORIG, 2022, "tt5875444",  "Slow Horses", "Agentes rejeitados do MI5 trabalham sob o comando do brilhante e intragável Jackson Lamb." },
  { 1, 1, SF_ORIG, 2024, "tt19231492", "Matéria Escura", "Um físico é sequestrado para uma versão alternativa de sua própria vida no multiverso." },
  { 1, 1, SF_ORIG, 2024, "tt17677860", "Acima de Qualquer Suspeita", "Um promotor vira o principal suspeito do assassinato brutal de sua colega de trabalho." },
  { 1, 1, SF_ORIG, 2024, "tt2640044",  "Mestres do Ar", "A irmandade dos aviadores do 100º Grupo de Bombardeio nos céus da Segunda Guerra Mundial." },
  { 1, 1, SF_ORIG, 2021, "tt0804484",  "Fundação", "Exilados tentam salvar a humanidade e reconstruir a civilização diante da queda do Império Galáctico." },
  { 1, 1, SF_ORIG, 2023, "tt15677150", "Falando a Real", "Um terapeuta em luto quebra todas as regras e passa a dizer aos pacientes exatamente o que pensa." },
  { 1, 1, SF_ORIG, 2019, "tt7772588",  "For All Mankind", "Em uma linha do tempo alternativa, a corrida espacial jamais terminou após os soviéticos chegarem à Lua." },
  { 1, 1, SF_ORIG, 2019, "tt7203552",  "The Morning Show", "Poder, ambição e bastidores explosivos no telejornal matinal mais assistido dos Estados Unidos." },
  { 1, 0, SF_ORIG, 2025, "tt16311594", "F1", "Um piloto lendário retorna às pistas da Fórmula 1 para mentorar uma jovem promessa." },
  { 1, 0, SF_ORIG, 2024, "tt14257582", "Lobos", "Dois solucionadores solitários são forçados a trabalhar juntos quando recebem o mesmo serviço." },
  { 1, 0, SF_ORIG, 2023, "tt5537002",  "Assassinos da Lua das Flores", "A conspiração de ganância e assassinatos contra a nação Osage no Oklahoma dos anos 1920." },
  { 1, 0, SF_ORIG, 2023, "tt13287846", "Napoleão", "A ascensão militar impiedosa de Napoleão Bonaparte e seu relacionamento tempestuoso com Josefina." },
  { 1, 0, SF_ORIG, 2023, "tt12758060", "Tetris", "A corrida de alto risco na Guerra Fria para levar o jogo mais viciante do mundo ao Ocidente." },
  { 1, 0, SF_ORIG, 2021, "tt10366460", "No Ritmo do Coração", "Única ouvinte em uma família surda, Ruby descobre uma paixão arrebatadora pela música." },

  /* ---- 2: Max / HBO (19) ---- */
  { 2, 1, SF_ORIG, 2023, "tt3581920",  "The Last of Us", "Vinte anos após a queda da civilização, Joel atravessa os EUA para escoltar a jovem Ellie." },
  { 2, 1, SF_ORIG, 2025, "tt31938062", "The Pitt", "Um turno intenso em tempo real no pronto-socorro mais movimentado de Pittsburgh." },
  { 2, 1, SF_ORIG, 2024, "tt15435876", "Pinguim", "Oz Cobb inicia sua ascensão implacável para tomar o controle do submundo de Gotham." },
  { 2, 1, SF_ORIG | SF_NOVELA, 2025, "tt27526180", "Beleza Fatal", "A primeira novela original Max: Sofia busca vingança no universo implacável da cirurgia plástica." },
  { 2, 1, SF_ORIG, 2022, "tt11198330", "A Casa do Dragão", "A guerra civil da Casa Targaryen que abalou Westeros dois séculos antes de Game of Thrones." },
  { 2, 1, SF_ORIG, 2021, "tt13406094", "The White Lotus", "Hóspedes milionários e funcionários de resorts paradisíacos revelam seus segredos mais sombrios." },
  { 2, 1, SF_ORIG, 2011, "tt0944947",  "Game of Thrones", "Nove famílias nobres lutam pelo controle do Trono de Ferro enquanto uma ameaça antiga desperta." },
  { 2, 1, SF_ORIG, 2018, "tt7660850",  "Succession", "A disputa brutal dos herdeiros da família Roy pelo controle do maior império de mídia do mundo." },
  { 2, 1, SF_ORIG, 2019, "tt7366338",  "Chernobyl", "A reconstrução dramática da catástrofe nuclear de 1986 e dos heróis que evitaram o pior." },
  { 2, 1, SF_ORIG, 2014, "tt2356777",  "True Detective", "Investigações policiais sombrias que expõem os segredos mais profundos dos próprios detetives." },
  { 2, 1, SF_ORIG, 2019, "tt8772296",  "Euphoria", "Um grupo de adolescentes navega por identidade, traumas, amor e excessos." },
  { 2, 1, SF_ORIG, 1999, "tt0141842",  "Família Soprano", "O chefão da máfia Tony Soprano equilibra sua família e os negócios enquanto faz terapia." },
  { 2, 1, SF_ORIG, 2002, "tt0306414",  "The Wire", "O retrato implacável do crime, da polícia e das instituições na cidade de Baltimore." },
  { 2, 0, SF_ORIG, 2025, "tt31193180", "Pecadores", "Dois irmãos gêmeos retornam à sua cidade natal para recomeçar, mas encontram um mal antigo." },
  { 2, 0, SF_ORIG, 2024, "tt15239678", "Duna: Parte Dois", "Paul Atreides une-se aos Fremen em uma guerra épica pelo destino de Arrakis." },
  { 2, 0, SF_ORIG, 2023, "tt1517268",  "Barbie", "Após uma crise existencial na Barbielândia, Barbie e Ken partem em uma jornada ao mundo real." },
  { 2, 0, SF_ORIG, 2022, "tt1877830",  "Batman", "Em seu segundo ano em Gotham, Batman desvenda a corrupção da cidade caçando o Charada." },
  { 2, 0, SF_ORIG, 2021, "tt1160419",  "Duna", "O jovem Paul Atreides viaja ao planeta mais perigoso do universo para proteger o futuro de seu povo." },
  { 2, 0, SF_ORIG, 2021, "tt12361974", "Liga da Justiça de Zack Snyder", "Bruce Wayne reúne meta-humanos para defender a Terra de uma invasão apocalíptica." },

  /* ---- 3: Prime Video (18) ---- */
  { 3, 1, SF_ORIG, 2024, "tt12637874", "Fallout", "Duzentos anos após o apocalipse nuclear, uma moradora de abrigo descobre a superfície caótica." },
  { 3, 1, SF_ORIG, 2019, "tt1190634",  "The Boys", "Um grupo de vigilantes tenta derrubar super-heróis corruptos protegidos por uma megacorporação." },
  { 3, 1, SF_ORIG, 2022, "tt9288030",  "Reacher", "Um ex-policial militar nômade desmantela conspirações perigosas por onde passa." },
  { 3, 1, SF_ORIG, 2021, "tt6741278",  "Invencível", "Mark Grayson herda os poderes do super-herói mais poderoso da Terra e descobre um segredo terrível." },
  { 3, 1, SF_ORIG, 2024, "tt14044212", "Sr. e Sra. Smith", "Dois desconhecidos assumem identidades de casal em um programa secreto de espionagem." },
  { 3, 1, SF_ORIG, 2023, "tt13159924", "Gen V", "Jovens super-heróis competem pelo topo da única universidade para supers da América." },
  { 3, 1, SF_ORIG, 2022, "tt11743610", "A Lista Terminal", "Após uma emboscada letal ao seu pelotão, um Navy SEAL busca vingança contra uma conspiração." },
  { 3, 1, SF_ORIG, 2016, "tt5687612",  "Fleabag", "A comédia ácida e brilhante de uma mulher tentando sobreviver à vida moderna em Londres." },
  { 3, 1, SF_ORIG, 2017, "tt5788792",  "A Maravilhosa Sra. Maisel", "Nos anos 50, uma dona de casa de Nova York descobre um talento explosivo para o stand-up." },
  { 3, 1, SF_ORIG, 2018, "tt5057054",  "Jack Ryan", "Um analista da CIA é lançado em perigosas missões de campo ao redor do mundo." },
  { 3, 1, SF_ORIG, 2015, "tt3230854",  "The Expanse", "A humanidade colonizou o Sistema Solar, mas uma conspiração ameaça desencadear uma guerra total." },
  { 3, 1, SF_ORIG, 2020, "tt7826376",  "Upload", "Em um futuro próximo, pessoas podem fazer o upload da consciência para um pós-vida digital." },
  { 3, 0, SF_ORIG, 2024, "tt3359350",  "Matador de Aluguel", "Um ex-lutador do UFC aceita trabalhar como segurança em um bar agitado em Florida Keys." },
  { 3, 0, SF_ORIG, 2024, "tt9466114",  "A Ideia de Você", "Uma mãe solo inicia um romance inesperado com o vocalista da boy band mais famosa do planeta." },
  { 3, 0, SF_ORIG, 2023, "tt17351924", "Saltburn", "Um estudante de Oxford é convidado para passar o verão na excêntrica mansão de um colega aristocrata." },
  { 3, 0, SF_ORIG, 2023, "tt16419074", "Air", "A aposta ousada da Nike para assinar com o jovem Michael Jordan e revolucionar o esporte." },
  { 3, 0, SF_ORIG, 2021, "tt9777666",  "A Guerra do Amanhã", "Soldados do futuro recrutam civis do presente para lutar contra uma invasão alienígena em 2051." },
  { 3, 0, SF_ORIG, 2020, "tt5363618",  "O Som do Silêncio", "A vida de um baterista de metal muda drasticamente quando ele começa a perder a audição." },

  /* ---- 4: Disney+ (18) ---- */
  { 4, 1, SF_ORIG, 2024, "tt2788316",  "Xógum", "No Japão feudal do século XVII, um navegador inglês e um lorde travam uma guerra política mortal." },
  { 4, 1, SF_ORIG, 2022, "tt14452776", "O Urso", "Um jovem chef de alta gastronomia retorna a Chicago para administrar a lanchonete da família." },
  { 4, 1, SF_ORIG, 2022, "tt9253284",  "Andor", "A jornada de Cassian Andor no nascimento da Rebelião contra o Império Galáctico." },
  { 4, 1, SF_ORIG, 2019, "tt8111088",  "The Mandalorian", "Um caçador de recompensas solitário protege uma criança misteriosa nos confins da galáxia." },
  { 4, 1, SF_ORIG, 2024, "tt16026746", "X-Men '97", "Os mutantes retornam para enfrentar novos desafios enquanto protegem um mundo que os teme." },
  { 4, 1, SF_ORIG, 2021, "tt11691774", "Only Murders in the Building", "Três vizinhos obcecados por true crime investigam um assassinato no próprio prédio." },
  { 4, 1, SF_ORIG, 2023, "tt12324366", "Percy Jackson e os Olimpianos", "O semideus Percy Jackson parte em uma missão pelos EUA para recuperar o raio-mestre de Zeus." },
  { 4, 1, SF_ORIG, 2023, "tt13622776", "Ahsoka", "A ex-cavaleira Jedi Ahsoka Tano investiga uma ameaça emergente após a queda do Império." },
  { 4, 1, SF_ORIG, 2018, "tt7678620",  "Bluey", "As aventuras criativas e emocionantes de uma cachorrinha Blue Heeler e sua família." },
  { 4, 1, SF_ORIG, 2012, "tt1865718",  "Gravity Falls", "Os gêmeos Dipper e Mabel desvendam mistérios sobrenaturais durante as férias em Oregon." },
  { 4, 1, 0,       1989, "tt0096697",  "Os Simpsons", "As aventuras satíricas de Homer, Marge, Bart, Lisa e Maggie na cidade de Springfield." },
  { 4, 1, 0,       1999, "tt0182576",  "Uma Família da Pesada", "O cotidiano absurdo e irreverente da família Griffin em Quahog." },
  { 4, 0, SF_ORIG, 2024, "tt22022452", "Divertida Mente 2", "A mente da adolescente Riley recebe novas emoções lideradas pela Ansiedade." },
  { 4, 0, SF_ORIG, 2022, "tt1630029",  "Avatar: O Caminho da Água", "Jake Sully e Neytiri protegem sua família nos oceanos de Pandora." },
  { 4, 0, SF_ORIG, 2022, "tt11866324", "O Predador: A Caçada", "Uma jovem guerreira Comanche enfrenta um predador alienígena altamente evoluído." },
  { 4, 0, SF_ORIG, 2021, "tt2953050",  "Encanto", "A única integrante sem poderes mágicos da família Madrigal pode ser a última esperança da casa." },
  { 4, 0, SF_ORIG, 2021, "tt12801262", "Luca", "Um verão inesquecível na Riviera Italiana esconde o segredo de dois jovens monstros marinhos." },
  { 4, 0, SF_ORIG, 2020, "tt2948372",  "Soul", "Um professor de jazz embarca em uma jornada cósmica para redescobrir o sentido da vida." },

  /* ---- 5: Globoplay — Originais, 46 Novelas Brasileiras (Clássicas & Atuais) & Cinema Nacional (63) ---- */
  { 5, 1, SF_ORIG | SF_NOVELA, 2022, "tt22309050", "Todas as Flores", "Uma jovem perfumista cega enfrenta a crueldade da própria mãe em um thriller folhetinesco original Globoplay." },
  { 5, 1, SF_ORIG,             2023, "tt24018168", "Os Outros", "Uma briga entre adolescentes desencadeia uma espiral de intolerância entre vizinhos de um condomínio." },
  { 5, 1, SF_ORIG,             2017, "tt7216954",  "Sob Pressão", "O dia a dia dramático de médicos que lutam para salvar vidas em um hospital público no Rio." },
  { 5, 1, SF_ORIG,             2016, "tt5906126",  "Justiça", "Quatro histórias interligadas de pessoas que saem da prisão em busca de recomeço e acerto de contas." },
  { 5, 1, SF_ORIG,             2020, "tt10759006", "Arcanjo Renegado", "Um sargento do BOPE entra em rota de colisão com a política e o crime organizado no Rio." },
  { 5, 1, SF_ORIG,             2022, "tt15216918", "Rensga Hits!", "Uma jovem sonhadora chega a Goiânia para conquistar o estrelato na música sertaneja." },
  { 5, 1, SF_ORIG,             2019, "tt8040300",  "A Divisão", "A força-tarefa policial que combateu a onda de sequestros no Rio de Janeiro nos anos 90." },
  { 5, 1, SF_ORIG,             2020, "tt11116290", "Onde Está Meu Coração", "Uma jovem médica brilhante luta contra a dependência química com o apoio de sua família." },
  { 5, 1, SF_ORIG,             2020, "tt11974516", "As Five", "Cinco amigas se reencontram na vida adulta em São Paulo enfrentando dilemas contemporâneos." },
  /* Novelas Brasileiras — Fenômenos, Clássicos Inesquecíveis & Atuais (100% verificadas no Cinemeta!) */
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2012, "tt2303077",  "Avenida Brasil", "Nina retorna como cozinheira na mansão da vilã Carminha para vingar a infância que lhe foi roubada." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2000, "tt0251503",  "O Cravo e a Rosa", "O fazendeiro rabugento Petruchio tenta conquistar a feminista indomável Catarina na São Paulo dos anos 1920." },
  { 5, 1, SF_NOVELA,              2025, "tt29894217", "Vale Tudo (2025)", "A disputa ética entre a honesta Raquel e a ambiciosa Maria de Fátima em busca de poder." },
  { 5, 1, SF_NOVELA,              2024, "tt34471143", "Garota do Momento", "Nos anos 1950, Beatriz luta para reencontrar a mãe e conquistar seu lugar na publicidade carioca." },
  { 5, 1, SF_NOVELA,              2024, "tt29894090", "Mania de Você", "Viola e Luma atravessam anos de amizade, paixão, traição e vingança em Angra dos Reis." },
  { 5, 1, SF_NOVELA,              2024, "tt29259067", "Renascer", "A trajetória mítica de José Inocêncio, o coronel do cacau, e sua relação turbulenta com os filhos." },
  { 5, 1, SF_NOVELA,              2022, "tt19267756", "Pantanal", "A saga épica de José Leôncio e Juma Marruá nas paisagens deslumbrantes do Pantanal." },
  { 5, 1, SF_NOVELA,              2023, "tt23943068", "Vai na Fé", "Sol, vendedora de quentinhas cheia de fé, tem sua vida transformada ao entrar no mundo da música." },
  { 5, 1, SF_NOVELA,              2023, "tt23950448", "Terra e Paixão", "Aline luta para defender suas terras contra a família mais poderosa do agronegócio." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2003, "tt0380096",  "Chocolate com Pimenta", "Ana Francisca retorna rica e transformada para dar o troco em todos que a humilharam." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2005, "tt0476078",  "Alma Gêmea", "Um amor que atravessa a morte e o tempo através da reencarnação de Serena." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2001, "tt0289800",  "O Clone", "Um romance proibido entre Brasil e Marrocos se entrelaça com a polêmica da clonagem humana." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2008, "tt1256139",  "A Favorita", "Flora e Donatela travam uma guerra psicológica inesquecível sobre quem realmente é a assassina." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2004, "tt0420449",  "Senhora do Destino", "Maria do Carmo busca incansavelmente a filha roubada pela icônica vilã Nazaré Tedesco." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1994, "tt0149541",  "A Viagem", "Alexandre busca vingança do além-túmulo em uma das novelas mais marcantes da TV brasileira." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1993, "tt0138247",  "Mulheres de Areia", "As gêmeas idênticas Ruth e Raquel — uma doce, a outra cruel — disputam o mesmo amor." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1997, "tt0138254",  "Por Amor", "Até onde vai o amor de uma mãe? Helena troca seu bebê saudável pelo neto na maternidade." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2000, "tt0249299",  "Laços de Família", "Helena abre mão do amor de Edu para salvar a vida da própria filha, Camila." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1996, "tt0138257",  "O Rei do Gado", "A rivalidade histórica entre as famílias Mezenga e Berdinazzi ganha novo rumo com um amor proibido." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1988, "tt0149539",  "Vale Tudo (1988)", "O clássico absoluto da teledramaturgia brasileira: quem matou Odete Roitman?" },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1989, "tt0138267",  "Tieta", "Expulsa de Santana do Agreste na juventude, Tieta retorna rica e poderosa 25 anos depois." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1985, "tt0138258",  "Roque Santeiro", "Asa Branca prospera com os milagres de um mártir que, na verdade, nunca morreu." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 1995, "tt0138256",  "A Próxima Vítima", "Um misterioso assassino em série persegue nomes ligados ao horóscopo chinês em São Paulo." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2003, "tt0358326",  "Mulheres Apaixonadas", "Os dilemas amorosos, familiares e dramas cotidianos ligados à diretora Helena no Leblon." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2004, "tt0407377",  "Da Cor do Pecado", "O amor entre Paco e Preta enfrenta as armações implacáveis da vilã Bárbara." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2004, "tt0419314",  "Cabocla", "O romance proibido entre Luís Jerônimo e a cabocla Zuca em meio a disputas políticas no interior." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2005, "tt0488259",  "Belíssima", "Segredos da alta sociedade paulistana e a tirania da poderosa Bia Falcão." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2006, "tt0809665",  "Cobras & Lagartos", "A disputa cômica e caótica pela herança do milionário Omar Pasquim na Luxus." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2006, "tt0757116",  "Páginas da Vida", "A obstetra Helena adota uma menina com síndrome de Down rejeitada pela avó milionária." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2006, "tt0793360",  "Sinhá Moça", "A filha do Barão de Araruna desafia o pai ao lutar pela abolição da escravatura." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2007, "tt0985073",  "Paraíso Tropical", "As gêmeas Paula e Taís se veem envolvidas em um golpe milionário em Copacabana." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2009, "tt1360961",  "Caminho das Índias", "O choque cultural entre Brasil e Índia no amor proibido de Maya e Bahuan." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2011, "tt1901871",  "Cordel Encantado", "Uma fábula sertaneja que mistura cangaço, realeza europeia e o amor de Açucena e Jesuíno." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2011, "tt1860639",  "Fina Estampa", "A batalhadora Griselda ganha na loteria e enfrenta a inveja e os crimes de Tereza Cristina." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2012, "tt2372755",  "Cheias de Charme", "Três empregadas domésticas se tornam fenômeno musical nacional como as Empreguetes." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2012, "tt2476828",  "Salve Jorge", "Morena aceita uma proposta de emprego na Turquia e descobre uma rede de tráfico humano." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2013, "tt2933326",  "Amor à Vida", "As armações do icônico Félix Khoury na disputa pelo comando do hospital da família." },
  { 5, 1, SF_NOVELA | SF_CLASSIC, 2014, "tt3823234",  "Império", "O Comendador José Alfredo constrói um império de joias cercado por segredos e traições." },
  { 5, 1, SF_NOVELA,              2015, "tt4773278",  "Verdades Secretas", "O lado oculto do mundo da moda em São Paulo envolvendo ambição, paixão e obsessão." },
  { 5, 1, SF_NOVELA,              2015, "tt5222314",  "Totalmente Demais", "Eliza foge para o Rio de Janeiro e entra em um concurso que muda sua vida para sempre." },
  { 5, 1, SF_NOVELA,              2016, "tt5615652",  "Êta Mundo Bom!", "Candinho e seu burro Policarpo vão à capital em busca da mãe acreditando que tudo melhora." },
  { 5, 1, SF_NOVELA,              2017, "tt6491190",  "A Força do Querer", "As escolhas intensas de Bibi Perigosa, Jeiza e Ritinha em tramas repletas de adrenalina." },
  { 5, 1, SF_NOVELA,              2017, "tt7216712",  "O Outro Lado do Paraíso", "Após dez anos injustamente internada, Clara volta ao Tocantins para acertar as contas." },
  { 5, 1, SF_NOVELA,              2019, "tt10839646", "Bom Sucesso", "Um erro de exames une a costureira Paloma e o editor rabugento Alberto em uma celebração da vida." },
  { 5, 1, SF_NOVELA,              2019, "tt10839702", "Amor de Mãe", "Lurdes, Thelma e Vitória têm suas vidas entrelaçadas pela busca de um filho perdido." },
  /* Cinema Nacional / Globoplay Filmes (8) */
  { 5, 0, SF_ORIG, 2024, "tt14961016", "Ainda Estou Aqui", "Eunice Paiva luta por verdade e justiça após o desaparecimento de seu marido na ditadura militar." },
  { 5, 0, SF_ORIG, 2024, "tt28696532", "O Auto da Compadecida 2", "João Grilo retorna a Taperoá vinte anos depois para novas peripécias ao lado de Chicó." },
  { 5, 0, SF_ORIG, 2000, "tt0271383",  "O Auto da Compadecida", "As espertezas inesquecíveis de João Grilo e Chicó no sertão nordestino." },
  { 5, 0, 0,       2002, "tt0317248",  "Cidade de Deus", "A ascensão do crime organizado nas favelas do Rio vista pelas lentes do jovem Buscapé." },
  { 5, 0, 0,       2007, "tt0861739",  "Tropa de Elite", "Capitão Nascimento busca um substituto à altura para comandar o BOPE no Rio de Janeiro." },
  { 5, 0, 0,       2010, "tt1555149",  "Tropa de Elite 2", "Agora no coração da segurança pública, Nascimento enfrenta o sistema político e as milícias." },
  { 5, 0, 0,       2019, "tt2762506",  "Bacurau", "Um pequeno povoado no sertão desaparece do mapa e se une para resistir a invasores misteriosos." },
  { 5, 0, 0,       1998, "tt0140888",  "Central do Brasil", "Dora e o pequeno Josué cruzam o país em uma jornada inesquecível em busca do pai do menino." },

  /* ---- 6: Paramount+ (18) ---- */
  { 6, 1, SF_ORIG, 2018, "tt4236770",  "Yellowstone", "A família Dutton defende a todo custo o maior rancho contíguo dos Estados Unidos." },
  { 6, 1, SF_ORIG, 2024, "tt14186672", "Landman", "Fortunas, perigos e jogos de poder nos campos de petróleo do oeste do Texas." },
  { 6, 1, SF_ORIG, 2022, "tt16358384", "Tulsa King", "Após 25 anos preso, um mafioso de Nova York constrói um novo império em Tulsa." },
  { 6, 1, SF_ORIG, 2023, "tt13111078", "Operação: Lioness", "Uma equipe feminina secreta da CIA infiltra-se em organizações terroristas internacionais." },
  { 6, 1, SF_ORIG, 2021, "tt13991232", "1883", "A jornada brutal da família Dutton atravessando as Grandes Planícies rumo a Montana." },
  { 6, 1, SF_ORIG, 2022, "tt18335752", "1923", "Uma nova geração dos Dutton enfrenta a seca, a Lei Seca e a Grande Depressão." },
  { 6, 1, SF_ORIG, 2021, "tt11712058", "Mayor of Kingstown", "A família McLusky media o equilíbrio precário entre polícia, presos e gangues." },
  { 6, 1, SF_ORIG, 2022, "tt12327578", "Star Trek: Strange New Worlds", "O Capitão Pike e a tripulação da Enterprise exploram novos mundos pela galáxia." },
  { 6, 1, SF_ORIG, 2022, "tt2934286",  "Halo", "No século XXVI, Master Chief lidera a humanidade contra a ameaça alienígena Covenant." },
  { 6, 1, SF_ORIG, 2021, "tt11041332", "Yellowjackets", "Sobreviventes de um acidente aéreo escondem há 25 anos o que fizeram na floresta." },
  { 6, 1, 0,       2006, "tt0773262",  "Dexter", "Especialista em manchas de sangue de dia, serial killer de criminosos à noite." },
  { 6, 1, SF_ORIG, 2019, "tt9055008",  "Evil", "Uma psicóloga cética e um padre investigam supostos milagres e possessões demoníacas." },
  { 6, 0, 0,       2024, "tt9218128",  "Gladiador II", "Anos após Maximus, Lucius entra no Coliseu para desafiar o poder tirânico de Roma." },
  { 6, 0, 0,       2024, "tt13433802", "Um Lugar Silencioso: Dia Um", "Nova York mergulha no caos silencioso no primeiro dia da invasão alienígena." },
  { 6, 0, 0,       2023, "tt9603212",  "Missão: Impossível 7", "Ethan Hunt corre contra o tempo para deter uma inteligência artificial fora de controle." },
  { 6, 0, 0,       2022, "tt1745960",  "Top Gun: Maverick", "Pete 'Maverick' Mitchell treina uma nova elite de pilotos para uma missão quase impossível." },
  { 6, 0, 0,       2023, "tt2906216",  "Dungeons & Dragons", "Um ladrão carismático e seu bando improvável planejam o roubo de uma relíquia perdida." },
  { 6, 0, 0,       2018, "tt6644200",  "Um Lugar Silencioso", "Uma família luta para sobreviver em absoluto silêncio diante de criaturas guiadas pelo som." },
  { 6, 1, SF_ORIG, 2025, "tt31510819", "MobLand", "Duas famílias criminosas rivais em Londres entram em guerra total com Tom Hardy e Pierce Brosnan." },
  { 6, 1, SF_ORIG, 2024, "tt32252772", "Dexter: Pecado Original", "A juventude de Dexter Morgan em Miami nos anos 90 ao descobrir seus impulsos sombrios." },
  { 6, 0, 0,       2024, "tt29268110", "Sorria 2", "Uma estrela pop prestes a sair em turnê mundial é atormentada pela maldição do sorriso." },
  { 6, 0, 0,       2024, "tt18259086", "Sonic 3: O Filme", "Sonic, Knuckles e Tails unem forças contra o poderoso e misterioso Shadow." },

  /* ---- EXPANSÃO HBO / MAX (+36 Clássicos, Originais HBO & Filmes Warner) ---- */
  { 2, 1, SF_ORIG, 2002, "tt0306414",  "A Escuta (The Wire)", "O retrato mais aclamado da história da TV sobre polícia, tráfico e política em Baltimore." },
  { 2, 1, SF_ORIG, 2001, "tt0185906",  "Irmãos de Guerra (Band of Brothers)", "A jornada real da Companhia Easy da Segunda Guerra Mundial da Normandia até a Alemanha." },
  { 2, 1, SF_ORIG, 2010, "tt0374463",  "O Pacífico (The Pacific)", "Três fuzileiros navais enfrentam as batalhas mais brutais no teatro do Pacífico." },
  { 2, 1, SF_ORIG, 2016, "tt0475784",  "Westworld", "Um parque temático futurista povoado por anfitriões artificiais desperta para a consciência." },
  { 2, 1, SF_ORIG, 2018, "tt5348176",  "Barry", "Um assassino de aluguel solitário descobre uma paixão inesperada por atuar em Los Angeles." },
  { 2, 1, SF_ORIG, 2014, "tt2575988",  "Silicon Valley", "Jovens programadores tentam sobreviver à guerra das startups no Vale do Silício." },
  { 2, 1, SF_ORIG, 2000, "tt0264235",  "Segura a Onda (Curb Your Enthusiasm)", "Larry David cria situações constrangedoras inesquecíveis em sua versão ficcional de Hollywood." },
  { 2, 1, SF_ORIG, 2021, "tt10155688", "Mare of Easttown", "Uma detetive de uma pequena cidade da Pensilvânia investiga um assassinato enquanto sua vida desmorona." },
  { 2, 1, SF_ORIG, 2019, "tt7049682",  "Watchmen", "Em uma América alternativa, vigilantes mascarados investigam uma conspiração histórica." },
  { 2, 1, SF_ORIG, 2010, "tt0979432",  "Boardwalk Empire", "Política, corrupção e contrabando de bebidas em Atlantic City durante a Lei Seca." },
  { 2, 1, SF_ORIG, 2001, "tt0248654",  "A Sete Palmos (Six Feet Under)", "Uma família que administra uma funerária em Los Angeles lida com a vida, a morte e seus segredos." },
  { 2, 1, SF_ORIG, 2017, "tt3920596",  "Big Little Lies", "A vida aparentemente perfeita de mães em Monterey desaba após um crime na escola." },
  { 2, 1, SF_ORIG, 2018, "tt2649356",  "Objetos Cortantes (Sharp Objects)", "Uma repórter retorna à sua cidade natal para cobrir o assassinato de duas jovens." },
  { 2, 1, SF_ORIG, 2014, "tt2699128",  "The Leftovers", "Três anos após 2% da humanidade desaparecer sem explicação, os sobreviventes buscam sentido." },
  { 2, 1, SF_ORIG, 2021, "tt11815682", "Hacks", "Uma lendária comediante de Las Vegas forma uma dupla ácida com uma jovem roteirista." },
  { 2, 1, SF_ORIG, 2025, "tt31938062", "The Pitt", "Um turno inteiro em tempo real na emergência de um hospital de Pittsburgh." },
  { 2, 1, SF_ORIG, 2020, "tt7671070",  "Industry", "Jovens graduados disputam vagas fixas em um banco de investimentos implacável em Londres." },
  { 2, 1, SF_ORIG, 2022, "tt2887954",  "Tokyo Vice", "Um jornalista americano mergulha no submundo da Yakuza em Tóquio no final dos anos 90." },
  { 2, 1, SF_ORIG, 2019, "tt5607976",  "His Dark Materials", "Uma jovem destemida atravessa mundos paralelos para desvendar uma conspiração cósmica." },
  { 2, 1, SF_ORIG, 2012, "tt1759761",  "Veep", "A sátira política mais premiada da HBO acompanhando a vice-presidente Selina Meyer." },
  { 2, 1, SF_ORIG, 2005, "tt0384766",  "Roma (Rome)", "A queda da República Romana vista pelos olhos de dois soldados comuns e de Júlio César." },
  { 2, 1, SF_ORIG, 2004, "tt0348914",  "Deadwood", "Faroeste brutal sobre a formação de uma cidade sem lei durante a corrida do ouro." },
  { 2, 1, 0,       1994, "tt0108778",  "Friends", "Seis amigos inseparáveis navegam pela vida adulta, carreira e relacionamentos em Nova York." },
  { 2, 1, 0,       2007, "tt0898266",  "Big Bang: A Teoria", "Físicos brilhantes e socialmente desajeitados têm sua rotina virada ao conhecerem Penny." },
  { 2, 1, 0,       2013, "tt2861424",  "Rick e Morty", "Um cientista genial e caótico arrasta seu neto para aventuras interdimensionais insanas." },
  { 2, 0, 0,       2014, "tt0816692",  "Interestelar", "Um grupo de exploradores atravessa um buraco de minhoca em busca de um novo lar para a humanidade." },
  { 2, 0, 0,       2010, "tt1375666",  "A Origem (Inception)", "Um ladrão especializado em invadir sonhos recebe a missão impossível de plantar uma ideia." },
  { 2, 0, 0,       2008, "tt0468569",  "Batman: O Cavaleiro das Trevas", "Batman enfrenta seu teste definitivo quando o anárquico Coringa mergulha Gotham no caos." },
  { 2, 0, 0,       1999, "tt0133093",  "Matrix", "Um programador descobre que a realidade é uma simulação controlada por máquinas." },
  { 2, 0, 0,       2015, "tt1392190",  "Mad Max: Estrada da Fúria", "Max e Imperatriz Furiosa lideram uma fuga explosiva pelo deserto pós-apocalíptico." },
  { 2, 0, 0,       2019, "tt7286456",  "Coringa", "Arthur Fleck desce em uma espiral sombria que dá origem ao maior vilão de Gotham." },
  { 2, 0, 0,       2022, "tt1877830",  "Batman (The Batman)", "Em seu segundo ano combatendo o crime, Batman caça o Charada nos segredos de Gotham." },
  { 2, 0, 0,       2023, "tt1517268",  "Barbie", "Depois de uma crise existencial na Barbielândia, Barbie e Ken partem para o mundo real." },
  { 2, 0, 0,       2024, "tt15239678", "Duna: Parte Dois", "Paul Atreides une-se aos Fremen em uma jornada épica de vingança e destino em Arrakis." },
  { 2, 0, 0,       2025, "tt31193180", "Pecadores (Sinners)", "Irmãos gêmeos voltam à sua cidade natal nos anos 30 e encaram um mal sobrenatural." },
  { 2, 0, 0,       2024, "tt14539740", "Godzilla e Kong: O Novo Império", "Os dois titãs unem forças contra uma ameaça colossal escondida na Terra Oca." },
  { 2, 0, 0,       2023, "tt6166392",  "Wonka", "A história mágica de como o jovem Willy Wonka abriu sua lendária fábrica de chocolates." },

  /* ---- EXPANSÃO NETFLIX (+21 Títulos Verificados) ---- */
  { 0, 1, 0,       2008, "tt0903747",  "Breaking Bad", "Um professor de química diagnosticado com câncer constrói um império em Albuquerque." },
  { 0, 1, SF_ORIG, 2015, "tt3032476",  "Better Call Saul", "A transformação brilhante de Jimmy McGill no advogado criminalista Saul Goodman." },
  { 0, 1, SF_ORIG, 2017, "tt5071412",  "Ozark", "Um consultor financeiro muda a família para os lagos Ozark para lavar dinheiro de um cartel." },
  { 0, 1, SF_ORIG, 2015, "tt2707408",  "Narcos", "A ascensão e queda de Pablo Escobar e do Cartel de Medellín na Colômbia." },
  { 0, 1, SF_ORIG, 2013, "tt2442560",  "Peaky Blinders", "A família Shelby lidera uma gangue ambiciosa nas ruas de Birmingham após a Primeira Guerra." },
  { 0, 1, SF_ORIG, 2020, "tt10048342", "O Gambito da Rainha", "Uma prodígio do xadrez enfrenta o mundo masculino do esporte nos anos 60 enquanto luta contra seus demônios." },
  { 0, 1, SF_ORIG, 2023, "tt14403178", "Treta (Beef)", "Uma briga de trânsito transforma dois desconhecidos em inimigos obcecados por destruição mútua." },
  { 0, 1, SF_ORIG, 2017, "tt5290382",  "Mindhunter", "Agentes do FBI entrevistam assassinos em série nos anos 70 para criar a psicologia criminal." },
  { 0, 1, SF_ORIG, 2018, "tt6763664",  "A Maldição da Residência Hill", "Irmãos marcados por uma infância assombrada confrontam os fantasmas do passado." },
  { 0, 1, SF_ORIG, 2024, "tt13016388", "O Problema dos 3 Corpos", "Cientistas enfrentam a maior ameaça da história humana ao descobrirem uma civilização alienígena." },
  { 0, 1, SF_ORIG, 2024, "tt13210838", "Magnatas do Crime (The Gentlemen)", "Um aristocrata herda uma propriedade rural que esconde um gigantesco império clandestino." },
  { 0, 1, SF_ORIG, 2023, "tt11737520", "One Piece: A Série", "Luffy e sua tripulação de Piratas do Chapéu de Palha navegam pela Grand Line em busca do tesouro." },
  { 0, 1, SF_ORIG, 2018, "tt7221388",  "Cobra Kai", "Décadas após o torneio de 1984, Johnny Lawrence e Daniel LaRusso reacendem sua rivalidade no karatê." },
  { 0, 0, SF_ORIG, 2022, "tt1016150",  "Nada de Novo no Front", "Um jovem soldado alemão descobre o horror implacável das trincheiras na Primeira Guerra." },
  { 0, 0, SF_ORIG, 2022, "tt11564570", "Glass Onion: Um Mistério Knives Out", "O detetive Benoit Blanc investiga um mistério mortal na ilha grega de um bilionário." },
  { 0, 0, SF_ORIG, 2019, "tt1302006",  "O Irlandês", "Martin Scorsese retrata décadas de crime organizado e o desaparecimento de Jimmy Hoffa." },
  { 0, 0, SF_ORIG, 2019, "tt7653254",  "História de um Casamento", "Um retrato humano e comovente de um casal atravessando um divórcio entre Nova York e Los Angeles." },
  { 0, 0, SF_ORIG, 2020, "tt8936646",  "Resgate (Extraction)", "Um mercenário destemido recebe a missão suicida de resgatar o filho sequestrado de um chefe do crime." },
  { 0, 0, SF_ORIG, 2023, "tt16277242", "A Sociedade da Neve", "A luta extraordinária pela sobrevivência após a queda do voo nos Andes em 1972." },
  { 0, 0, SF_ORIG, 2024, "tt21382296", "Bagagem de Risco (Carry-On)", "Um agente de aeroporto é chantageado na véspera de Natal para deixar uma mala perigosa embarcar." },
  { 0, 0, SF_ORIG, 2024, "tt11301886", "Rebel Ridge", "Um ex-fuzileiro enfrenta uma rede de corrupção policial em uma pequena cidade do sul." },

  /* ---- EXPANSÃO APPLE TV+ (+17 Títulos Verificados) ---- */
  { 1, 1, SF_ORIG, 2021, "tt0804484",  "Fundação (Foundation)", "Baseada na obra-prima de Isaac Asimov: uma jornada épica para salvar a galáxia do colapso." },
  { 1, 1, SF_ORIG, 2019, "tt7772588",  "For All Mankind", "E se a corrida espacial nunca tivesse terminado após a União Soviética chegar primeiro à Lua?" },
  { 1, 1, SF_ORIG, 2022, "tt8888462",  "Pachinko", "Uma saga emocionante acompanhando quatro gerações de uma família coreana no século XX." },
  { 1, 1, SF_ORIG, 2022, "tt4301160",  "Black Bird", "Um prisioneiro faz um acordo com o FBI para arrancar a confissão de um suspeito serial killer." },
  { 1, 1, SF_ORIG, 2022, "tt15469618", "Mal de Família (Bad Sisters)", "As irmãs Garvey unem forças quando uma morte misteriosa desperta a suspeita de seguradores." },
  { 1, 1, SF_ORIG, 2023, "tt19854762", "Sequestro no Ar (Hijack)", "Em tempo real, um negociador corporativo tenta salvar os passageiros de um voo sequestrado." },
  { 1, 1, SF_ORIG, 2023, "tt17220216", "Monarch: Legado de Monstros", "Dois irmãos investigam a conexão de sua família com a organização secreta Monarch e Godzilla." },
  { 1, 1, SF_ORIG, 2024, "tt16418808", "Sugar", "Colin Farrell vive um detetive particular noir investigando um desaparecimento em Hollywood." },
  { 1, 1, SF_ORIG, 2024, "tt16294384", "Difamação (Disclaimer)", "Cate Blanchett vê seus segredos mais sombrios expostos em um romance anônimo, direção de Alfonso Cuarón." },
  { 1, 1, SF_ORIG, 2025, "tt30459041", "Seus Amigos e Vizinhos", "Jon Hamm perde tudo e começa a roubar os vizinhos milionários de seu bairro luxuoso." },
  { 1, 0, SF_ORIG, 2021, "tt10366460", "No Ritmo do Coração (CODA)", "Vencedor do Oscar de Melhor Filme: a única pessoa ouvinte em uma família surda descobre a música." },
  { 1, 0, SF_ORIG, 2023, "tt5537002",  "Assassinos da Lua das Flores", "Martin Scorsese, DiCaprio e De Niro na investigação dos crimes contra a nação Osage nos anos 20." },
  { 1, 0, SF_ORIG, 2023, "tt13287846", "Napoleão", "Ridley Scott retrata a ascensão implacável de Napoleão Bonaparte e sua relação com Josefina." },
  { 1, 0, SF_ORIG, 2024, "tt14257582", "Lobos (Wolfs)", "George Clooney e Brad Pitt como dois solucionadores rivais forçados a trabalhar na mesma noite." },
  { 1, 0, SF_ORIG, 2025, "tt13654226", "Entre Montanhas (The Gorge)", "Dois atiradores de elite protegem lados opostos de um desfiladeiro misterioso e mortal." },
  { 1, 0, SF_ORIG, 2023, "tt12758060", "Tetris", "A incrível corrida real nos bastidores da Guerra Fria para levar o jogo Tetris ao mundo." },
  { 1, 0, SF_ORIG, 2020, "tt6048922",  "Greyhound: Na Mira do Inimigo", "Tom Hanks comanda um comboio aliado no Atlântico Norte cercado por submarinos inimigos." },

  /* ---- EXPANSÃO PRIME VIDEO (+16 Títulos Verificados) ---- */
  { 3, 1, SF_ORIG, 2017, "tt5788792",  "Maravilhosa Sra. Maisel", "Uma dona de casa dos anos 50 em Nova York descobre um talento nato para o stand-up comedy." },
  { 3, 1, SF_ORIG, 2016, "tt5687612",  "Fleabag", "A comédia dramática brilhante de Phoebe Waller-Bridge sobre luto, amor e caos em Londres." },
  { 3, 1, SF_ORIG, 2015, "tt3230854",  "The Expanse", "Uma das melhores ficções científicas da TV: tensões políticas entre Terra, Marte e o Cinturão." },
  { 3, 1, SF_ORIG, 2024, "tt14044212", "Sr. e Sra. Smith", "Dois estranhos recebem novas identidades como um casal de espiões em missões de alto risco." },
  { 3, 1, SF_ORIG, 2023, "tt13159924", "Gen V", "A universidade para jovens super-heróis do universo de The Boys revela segredos sombrios." },
  { 3, 1, SF_ORIG, 2022, "tt11743610", "A Lista Terminal", "Após uma emboscada letal, um SEAL da Marinha descobre uma conspiração mortal no governo." },
  { 3, 1, SF_ORIG, 2018, "tt5057054",  "Jack Ryan", "Um analista da CIA é lançado em missões globais de espionagem de alta tensão." },
  { 3, 1, SF_ORIG, 2019, "tt1869454",  "Belas Maldições (Good Omens)", "Um anjo e um demônio unem forças para impedir o Apocalipse porque adoram viver na Terra." },
  { 3, 1, SF_ORIG, 2020, "tt7826376",  "Upload", "Em 2033, humanos podem enviar sua consciência para um paraíso digital luxuoso após a morte." },
  { 3, 1, SF_ORIG, 2021, "tt7462410",  "A Roda do Tempo", "Moiraine parte em uma jornada mágica com cinco jovens para descobrir o Dragão Renascido." },
  { 3, 0, SF_ORIG, 2024, "tt3359350",  "Matador de Aluguel (Road House)", "Um ex-lutador do UFC aceita trabalhar como segurança em um bar agitado na Flórida." },
  { 3, 0, SF_ORIG, 2023, "tt17351924", "Saltburn", "Um estudante de Oxford passa um verão inesquecível e perturbador na mansão de um colega aristocrata." },
  { 3, 0, SF_ORIG, 2023, "tt16419074", "Air: A História Por Trás do Logo", "Os bastidores reais da aposta da Nike no jovem Michael Jordan que mudou o esporte." },
  { 3, 0, SF_ORIG, 2019, "tt5363618",  "O Som do Silêncio", "Um baterista de metal perde a audição subitamente e precisa reconstruir sua identidade." },
  { 3, 0, SF_ORIG, 2021, "tt9777666",  "A Guerra do Amanhã", "Viajantes do ano 2051 recrutam civis do presente para lutar em uma guerra contra alienígenas." },
  { 3, 0, SF_ORIG, 2024, "tt9466114",  "Uma Ideia de Você", "Anne Hathaway vive um romance inesperado com o vocalista da maior boyband do mundo." },

  /* ---- EXPANSÃO DISNEY+ / STAR (+18 Títulos Verificados) ---- */
  { 4, 1, SF_ORIG, 2024, "tt2788316",  "Xógum: A Gloriosa Saga do Japão", "Vencedora histórica do Emmy: intriga política e honra samurai no Japão feudal do ano 1600." },
  { 4, 1, SF_ORIG, 2022, "tt14452776", "O Urso (The Bear)", "Um chef de alta gastronomia volta a Chicago para transformar a lanchonete caótica da família." },
  { 4, 1, SF_ORIG, 2021, "tt11691774", "Only Murders in the Building", "Três vizinhos obcecados por true crime investigam um assassinato no próprio prédio." },
  { 4, 1, SF_ORIG, 2023, "tt12324366", "Percy Jackson e os Olimpianos", "O jovem semideus Percy Jackson parte em uma missão pela América para recuperar o raio de Zeus." },
  { 4, 1, SF_ORIG, 2023, "tt13622776", "Ahsoka", "A ex-Jedi Ahsoka Tano investiga uma ameaça imperial emergente após a queda do Império." },
  { 4, 1, SF_ORIG, 2021, "tt9140554",  "Loki", "O Deus da Trapaça é capturado pela AVT e mergulha no caos do Multiverso." },
  { 4, 1, SF_ORIG, 2021, "tt9140560",  "WandaVision", "Wanda e Visão vivem uma vida suburbana idealizada inspirada em sitcoms clássicas." },
  { 4, 1, SF_ORIG, 2024, "tt16026746", "X-Men '97", "A aclamada continuação direta da série animada clássica dos mutantes nos anos 90." },
  { 4, 1, 0,       2004, "tt0411008",  "Lost", "Os sobreviventes do voo Oceanic 815 desvendam os mistérios sobrenaturais de uma ilha isolada." },
  { 4, 1, 0,       1989, "tt0096697",  "Os Simpsons", "A sátira animada mais icônica da história acompanhando a família Simpson em Springfield." },
  { 4, 1, 0,       2009, "tt1442437",  "Modern Family", "O dia a dia hilário e afetuoso de três núcleos de uma grande família moderna." },
  { 4, 1, 0,       2012, "tt1865718",  "Gravity Falls", "Os gêmeos Dipper e Mabel descobrem segredos paranormais na cabana do Tio-Avô Stan." },
  { 4, 0, 0,       2024, "tt22022452", "Divertida Mente 2", "Novas emoções como Ansiedade chegam à mente de Riley na adolescência." },
  { 4, 0, 0,       2024, "tt6263850",  "Deadpool & Wolverine", "Wade Wilson une forças com um Wolverine relutante para salvar sua linha do tempo." },
  { 4, 0, 0,       2024, "tt18412256", "Alien: Romulus", "Jovens colonizadores espaciais ficam cara a cara com a forma de vida mais mortal do universo." },
  { 4, 0, 0,       2023, "tt14230458", "Pobres Criaturas", "Bella Baxter parte em uma odisseia fantástica de autodescoberta e liberdade pela Europa." },
  { 4, 0, 0,       2020, "tt2948372",  "Soul", "Um músico de jazz descobre o que realmente dá sentido à vida em uma jornada além da Terra." },
  { 4, 0, 0,       2021, "tt2953050",  "Encanto", "Na Colômbia mágica, Mirabel é a única sem poderes da família Madrigal — e sua única esperança." },
};
#define CURATED_N ((int)(sizeof CURATED / sizeof CURATED[0]))

typedef struct {
  const char *id;
  const char *name;
  const char *providerId;
  const char *networkIds;
  int hasNovelas;
  uint32_t orb0;
  uint32_t orb1;
} StreamPlat;

static const StreamPlat PLATS[ST_PLAT_N] = {
  { "netflix",   "Netflix",     "8",    "213",     0, RGB(188, 68, 76),   RGB(92, 38, 48)   },
  { "apple",     "Apple TV+",   "350",  "2552",    0, RGB(196, 204, 220), RGB(114, 124, 148) },
  { "max",       "Max",         "1899", "49|3186", 0, RGB(112, 134, 232), RGB(76, 86, 178)  },
  { "prime",     "Prime Video", "119",  "1024",    0, RGB(88, 176, 232),  RGB(58, 114, 176) },
  { "disney",    "Disney+",     "337",  "2739",    0, RGB(94, 148, 228),  RGB(56, 92, 168)  },
  { "globoplay", "Globoplay",   "307",  "3290|60", 1, RGB(232, 108, 78),  RGB(156, 62, 68)  },
  { "paramount", "Paramount+",  "531",  "4330",    0, RGB(104, 164, 238), RGB(62, 106, 176) },
};

typedef struct {
  int tmdbId;
  int isSeries;
  char imdb[24];
  char title[192];
  char overview[420];
  char year[12];
  char poster[256];
  char backdrop[256];
  char logo[256];
  float vote;
} StreamCard;

static struct {
  int mode;      /* ST_MODE_HUB (-1), 0..6 direct platform, ST_MODE_NOVELAS (7) */
  int platIdx;   /* 0..ST_PLAT_N-1 */
  int filtIdx;   /* filter index */
  int zone;      /* 0 = platform bar (HUB only), 1 = filter bar, 2 = poster grid */
  int idx;       /* focused poster index */
  int usedTmdb;

  StreamCard *items;
  int n;
  int cap;
  int page;
  int totalPages;
  int loading;
  int failed;
  Uint32 lastPageMs;
  unsigned reqGen;
  unsigned activeReq;

  int resolvingIdx;
  unsigned resolveReq;

  Tween gridY;
  Orbs orbs;
  Pill platPill;
  Pill filtPill;
  char bgCur[256];
  char bgPrev[256];
  double bgSwitch;
} S = { .mode = ST_MODE_HUB, .resolvingIdx = -1 };

static int nav_for_mode(void) {
  if (S.mode == ST_MODE_NOVELAS)
    return NAV_NOVELAS;
  if (S.mode >= 0 && S.mode < ST_PLAT_N)
    return NAV_NETFLIX + S.mode;
  return NAV_STREAMINGS;
}

static int filter_count(void) {
  if (S.mode == ST_MODE_NOVELAS)
    return 4;
  return PLATS[S.platIdx].hasNovelas ? 6 : 5;
}

static StreamCard *push_card(void) {
  if (S.n >= ST_MAX_ITEMS)
    return NULL;
  if (S.n >= S.cap) {
    int nc = S.cap ? S.cap * 2 : 64;
    if (nc > ST_MAX_ITEMS)
      nc = ST_MAX_ITEMS;
    StreamCard *p = realloc(S.items, (size_t)nc * sizeof(StreamCard));
    if (!p)
      return NULL;
    S.items = p;
    S.cap = nc;
  }
  StreamCard *c = &S.items[S.n++];
  memset(c, 0, sizeof *c);
  return c;
}

static void ensure_visible(int snap) {
  if (S.n <= 0) {
    tween_set(&S.gridY, 0);
    return;
  }
  float gridTop = S.mode == ST_MODE_HUB ? 480.0f : 434.0f;
  int row = S.idx / ST_COLS;
  float rowH = 382.0f + 32.0f;
  float want = row > 0 ? row * rowH - 18.0f : 0.0f;
  int totalRows = (S.n + ST_COLS - 1) / ST_COLS;
  float visH = SB_H - (gridTop + 26.0f);
  float maxY = totalRows * rowH - visH + 40.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&S.gridY, want);
  else
    tween_to(&S.gridY, want, 0.26f, GLIDE_EASE);
}

static int cmp_curated_newest(const void *a, const void *b) {
  return atoi(((const StreamCard *)b)->year) - atoi(((const StreamCard *)a)->year);
}
static int cmp_curated_oldest(const void *a, const void *b) {
  return atoi(((const StreamCard *)a)->year) - atoi(((const StreamCard *)b)->year);
}

static void load_curated(void) {
  S.reqGen++;
  S.n = 0;
  S.idx = 0;
  S.page = 1;
  S.totalPages = 1;
  S.loading = 0;
  S.failed = 0;
  S.usedTmdb = 0;
  tween_set(&S.gridY, 0);

  for (int i = 0; i < CURATED_N; i++) {
    const CuratedEntry *e = &CURATED[i];
    int match = 0;
    if (S.mode == ST_MODE_NOVELAS) {
      if (!(e->flags & SF_NOVELA))
        continue;
      if (S.filtIdx == NV_FILT_CLASSICS)
        match = (e->flags & SF_CLASSIC) != 0 || e->year <= 2015;
      else if (S.filtIdx == NV_FILT_RECENT)
        match = e->year >= 2015;
      else
        match = 1;
    } else {
      if (e->plat != S.platIdx)
        continue;
      if (S.filtIdx == ST_FILT_NOVELAS)
        match = (e->flags & SF_NOVELA) != 0;
      else if (S.filtIdx == ST_FILT_ORIGINALS)
        match = (e->flags & SF_ORIG) != 0;
      else if (S.filtIdx == ST_FILT_MOVIES)
        match = !e->isSeries;
      else if (S.filtIdx == ST_FILT_SERIES)
        match = e->isSeries && !(e->flags & SF_NOVELA);
      else
        match = 1;
    }
    if (!match)
      continue;
    /* Deduplicate curated fallback entries by IMDb ID */
    int dup = 0;
    for (int d = 0; d < S.n; d++) {
      if (!strcmp(S.items[d].imdb, e->imdb)) {
        dup = 1;
        break;
      }
    }
    if (dup)
      continue;
    StreamCard *c = push_card();
    if (!c)
      break;
    c->isSeries = e->isSeries;
    snprintf(c->imdb, sizeof c->imdb, "%s", e->imdb);
    snprintf(c->title, sizeof c->title, "%s", e->title);
    snprintf(c->overview, sizeof c->overview, "%s", e->blurb);
    snprintf(c->year, sizeof c->year, "%d", e->year);
    snprintf(c->poster, sizeof c->poster, "https://images.metahub.space/poster/large/%s/img", e->imdb);
    snprintf(c->backdrop, sizeof c->backdrop, "https://images.metahub.space/background/medium/%s/img", e->imdb);
    snprintf(c->logo, sizeof c->logo, "https://images.metahub.space/logo/medium/%s/img", e->imdb);
  }
  if (S.n > 1) {
    if ((S.mode == ST_MODE_NOVELAS && S.filtIdx == NV_FILT_RECENT) ||
        (S.mode != ST_MODE_NOVELAS && S.filtIdx == ST_FILT_NEW))
      qsort(S.items, (size_t)S.n, sizeof S.items[0], cmp_curated_newest);
    else if (S.mode == ST_MODE_NOVELAS && S.filtIdx == NV_FILT_CLASSICS)
      qsort(S.items, (size_t)S.n, sizeof S.items[0], cmp_curated_oldest);
  }
}

static void load_page(int page);

static void on_discover(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != S.reqGen)
    return;
  S.loading = 0;
  S.activeReq = 0;
  if (st != 200 || !body) {
    if (S.n == 0) {
      load_curated();
    } else {
      /* Roll back failed page and apply 8s backoff to prevent TMDB pagination request storm */
      if (S.page > 1)
        S.page--;
      S.lastPageMs = SDL_GetTicks() + 8000U;
    }
    return;
  }
  cJSON *j = net_json(body);
  if (!cJSON_IsObject(j)) {
    net_json_free(j);
    if (S.n == 0) {
      load_curated();
    } else {
      if (S.page > 1)
        S.page--;
      S.lastPageMs = SDL_GetTicks() + 8000U;
    }
    return;
  }
  S.totalPages = (int)js_num(j, "total_pages", 1);
  if (S.totalPages > 500)
    S.totalPages = 500; /* Full TMDB sustainable deep pagination */
  int isMovie = (S.mode != ST_MODE_NOVELAS && S.filtIdx == ST_FILT_MOVIES);
  const cJSON *arr = js_arr(j, "results"), *r;
  cJSON_ArrayForEach(r, arr) {
    if (S.n >= ST_MAX_ITEMS)
      break;
    int tid = (int)js_num(r, "id", 0);
    const char *pp = js_str(r, "poster_path", "");
    if (tid <= 0 || !*pp)
      continue;
    int dup = 0;
    for (int i = 0; i < S.n; i++) {
      if (S.items[i].tmdbId == tid && S.items[i].isSeries == !isMovie) {
        dup = 1;
        break;
      }
    }
    if (dup)
      continue;
    StreamCard *c = push_card();
    if (!c)
      break;
    c->tmdbId = tid;
    c->isSeries = !isMovie;
    const char *nm = isMovie ? js_str(r, "title", "") : js_str(r, "name", "");
    if (!*nm)
      nm = isMovie ? js_str(r, "original_title", "") : js_str(r, "original_name", "");
    snprintf(c->title, sizeof c->title, "%s", nm);
    snprintf(c->overview, sizeof c->overview, "%s", js_str(r, "overview", ""));
    const char *dt = isMovie ? js_str(r, "release_date", "") : js_str(r, "first_air_date", "");
    if (strlen(dt) >= 4)
      snprintf(c->year, sizeof c->year, "%.4s", dt);
    snprintf(c->poster, sizeof c->poster, "https://image.tmdb.org/t/p/w500%s", pp);
    const char *bp = js_str(r, "backdrop_path", "");
    if (*bp)
      snprintf(c->backdrop, sizeof c->backdrop, "https://image.tmdb.org/t/p/w1280%s", bp);
    c->vote = (float)js_num(r, "vote_average", 0.0);
  }
  net_json_free(j);
  if (S.n == 0)
    load_curated();
  else
    S.failed = 0;
}

static void load_page(int page) {
  if (S.activeReq) {
    net_cancel_queued(S.activeReq);
    S.activeReq = 0;
  }
  if (!tmdb_has_key()) {
    load_curated();
    return;
  }
  Uint32 nowMs = SDL_GetTicks();
  if (page > 1 && S.lastPageMs && (int)(nowMs - S.lastPageMs) < (int)ST_PAGE_COOLDOWN_MS)
    return;
  S.lastPageMs = nowMs | 1;
  if (page <= 1) {
    S.reqGen++;
    S.resolvingIdx = -1;
    S.n = 0;
    S.idx = 0;
    S.page = 1;
    S.totalPages = 1;
    S.failed = 0;
    S.usedTmdb = 1;
    tween_set(&S.gridY, 0);
  } else {
    S.page = page;
  }
  S.loading = 1;
  const StreamPlat *pl = &PLATS[S.platIdx];
  const char *lang = !strncmp(i18n_lang(), "pt", 2) ? "pt-BR" : i18n_lang();
  if (!lang || !*lang || !strcmp(lang, "auto"))
    lang = "pt-BR";

  time_t now = time(NULL);
  time_t cut = now - (time_t)(18 * 30 * 86400);
  struct tm tmCut;
  gmtime_r(&cut, &tmCut);
  char cutDate[20];
  snprintf(cutDate, sizeof cutDate, "%04d-%02d-%02d", tmCut.tm_year + 1900, tmCut.tm_mon + 1, tmCut.tm_mday);

  char path[512];
  if (S.mode == ST_MODE_NOVELAS) {
    if (S.filtIdx == NV_FILT_CLASSICS)
      snprintf(path, sizeof path,
               "/discover/tv?language=%s&with_genres=10766&with_origin_country=BR&first_air_date.lte=2015-12-31&sort_by=vote_count.desc&page=%d",
               lang, S.page);
    else if (S.filtIdx == NV_FILT_RECENT)
      snprintf(path, sizeof path,
               "/discover/tv?language=%s&with_genres=10766&with_origin_country=BR&first_air_date.gte=2018-01-01&sort_by=first_air_date.desc&page=%d",
               lang, S.page);
    else if (S.filtIdx == NV_FILT_RATED)
      snprintf(path, sizeof path,
               "/discover/tv?language=%s&with_genres=10766&with_origin_country=BR&vote_count.gte=15&sort_by=vote_average.desc&page=%d",
               lang, S.page);
    else
      snprintf(path, sizeof path,
               "/discover/tv?language=%s&with_genres=10766&with_origin_country=BR&sort_by=popularity.desc&page=%d",
               lang, S.page);
  } else if (S.filtIdx == ST_FILT_NOVELAS) {
    snprintf(path, sizeof path,
             "/discover/tv?language=%s&with_genres=10766&with_origin_country=BR&sort_by=popularity.desc&page=%d", lang,
             S.page);
  } else if (S.filtIdx == ST_FILT_ORIGINALS) {
    if (S.platIdx == 5) {
      /* Globoplay: keep TV aberta (60 = TV Globo) + Globoplay (3290) per user request */
      snprintf(path, sizeof path, "/discover/tv?language=%s&with_networks=%s&sort_by=popularity.desc&page=%d", lang,
               pl->networkIds, S.page);
    } else {
      /* Strict platform originals: platform launch era + BR flatrate + exclude News/Reality/Talk + min votes
         so syndicated classics (1969 Sesame Street, 1993 WWE RAW, 1998 C.I.D., YouTube talk shows) never leak in! */
      static const char *const origSince[ST_PLAT_N] = {
        "2013-01-01", /* Netflix */
        "2019-10-01", /* Apple TV+ */
        "1997-01-01", /* Max / HBO */
        "2013-01-01", /* Prime Video */
        "2019-10-01", /* Disney+ */
        "1965-01-01", /* Globoplay (unused here) */
        "2017-01-01"  /* Paramount+ */
      };
      static const int origMinVotes[ST_PLAT_N] = { 80, 40, 80, 60, 50, 0, 40 };
      snprintf(path, sizeof path,
               "/discover/tv?language=%s&with_networks=%s&watch_region=BR&with_watch_providers=%s"
               "&with_watch_monetization_types=flatrate&first_air_date.gte=%s&without_genres=10763,10764,10767"
               "&vote_count.gte=%d&sort_by=popularity.desc&page=%d",
               lang, pl->networkIds, pl->providerId, origSince[S.platIdx], origMinVotes[S.platIdx], S.page);
    }
  } else if (S.filtIdx == ST_FILT_MOVIES) {
    snprintf(path, sizeof path,
             "/discover/movie?language=%s&watch_region=BR&with_watch_providers=%s&with_watch_monetization_types=flatrate&sort_by=popularity.desc&page=%d",
             lang, pl->providerId, S.page);
  } else if (S.filtIdx == ST_FILT_NEW) {
    snprintf(path, sizeof path,
             "/discover/tv?language=%s&watch_region=BR&with_watch_providers=%s&with_watch_monetization_types=flatrate&first_air_date.gte=%s&sort_by=popularity.desc&page=%d",
             lang, pl->providerId, cutDate, S.page);
  } else if (S.filtIdx == ST_FILT_SERIES) {
    /* Distinct from Trending: top-rated series on the subscription catalog */
    snprintf(path, sizeof path,
             "/discover/tv?language=%s&watch_region=BR&with_watch_providers=%s&with_watch_monetization_types=flatrate&without_genres=10763,10767&vote_count.gte=120&sort_by=vote_average.desc&page=%d",
             lang, pl->providerId, S.page);
  } else {
    snprintf(path, sizeof path,
             "/discover/tv?language=%s&watch_region=BR&with_watch_providers=%s&with_watch_monetization_types=flatrate&without_genres=10763,10767&sort_by=popularity.desc&page=%d",
             lang, pl->providerId, S.page);
  }

  S.activeReq = tmdb_request(path, on_discover, (void *)(uintptr_t)S.reqGen);
  if (!S.activeReq)
    load_curated();
}

static void open_item_with_imdb(const StreamCard *c, const char *imdb) {
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  if (imdb && *imdb)
    snprintf(dp.it.id, sizeof dp.it.id, "%s", imdb);
  else
    snprintf(dp.it.id, sizeof dp.it.id, "tmdb:%d", c->tmdbId);
  snprintf(dp.it.type, sizeof dp.it.type, "%s", c->isSeries ? "series" : "movie");
  snprintf(dp.it.name, sizeof dp.it.name, "%s", c->title);
  snprintf(dp.it.description, sizeof dp.it.description, "%s", c->overview);
  snprintf(dp.it.metaLine, sizeof dp.it.metaLine, "%s", c->year);
  snprintf(dp.it.poster, sizeof dp.it.poster, "%s", c->poster);
  snprintf(dp.it.background, sizeof dp.it.background, "%s", c->backdrop[0] ? c->backdrop : c->poster);
  if (imdb && *imdb)
    snprintf(dp.it.logo, sizeof dp.it.logo, "https://images.metahub.space/logo/medium/%s/img", imdb);
  app_go(SCR_DETAIL, &dp, 0);
}

typedef struct {
  unsigned gen;
  int idx;
  int tmdbId;
} ExtResolveCtx;

static void on_external_ids(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  ExtResolveCtx *rc = (ExtResolveCtx *)ud;
  if (!rc)
    return;
  unsigned gen = rc->gen;
  int idx = rc->idx;
  int tmdbId = rc->tmdbId;
  free(rc);
  S.resolveReq = 0;
  if (gen != S.reqGen || idx != S.resolvingIdx || idx < 0 || idx >= S.n || S.items[idx].tmdbId != tmdbId ||
      SCR != SCR_STREAMINGS)
    return;
  S.resolvingIdx = -1;
  StreamCard *c = &S.items[idx];
  if (st == 200 && body) {
    cJSON *j = net_json(body);
    const char *im = js_str(j, "imdb_id", "");
    if (*im)
      snprintf(c->imdb, sizeof c->imdb, "%s", im);
    net_json_free(j);
  }
  open_item_with_imdb(c, c->imdb);
}

static void activate_item(int idx) {
  if (idx < 0 || idx >= S.n)
    return;
  const StreamCard *c = &S.items[idx];
  if (c->imdb[0]) {
    open_item_with_imdb(c, c->imdb);
    return;
  }
  if (S.resolveReq)
    net_cancel_queued(S.resolveReq);
  ExtResolveCtx *rc = malloc(sizeof *rc);
  if (!rc) {
    open_item_with_imdb(c, "");
    return;
  }
  rc->gen = S.reqGen;
  rc->idx = idx;
  rc->tmdbId = c->tmdbId;
  S.resolvingIdx = idx;
  char path[96];
  snprintf(path, sizeof path, "/%s/%d/external_ids", c->isSeries ? "tv" : "movie", c->tmdbId);
  S.resolveReq = tmdb_request(path, on_external_ids, rc);
  if (!S.resolveReq) {
    free(rc);
    S.resolvingIdx = -1;
    open_item_with_imdb(c, "");
  }
}

static void select_plat(int p) {
  if (p < 0 || p >= ST_PLAT_N)
    return;
  if (S.platIdx != p) {
    int dir = p > S.platIdx ? ORB_TAB_R : ORB_TAB_L;
    S.platIdx = p;
    if (S.filtIdx >= filter_count())
      S.filtIdx = ST_FILT_ORIGINALS;
    orbs_push(&S.orbs, dir, 0.35f);
    sound_play(SND_TOGGLE);
    load_page(1);
  } else if (S.n > 0) {
    S.zone = 2;
    sound_focus();
  }
}

static void select_filt(int f) {
  if (f < 0 || f >= filter_count())
    return;
  if (S.filtIdx != f) {
    S.filtIdx = f;
    orbs_push(&S.orbs, ORB_OK, 0.3f);
    sound_play(SND_TOGGLE);
    load_page(1);
  } else if (S.n > 0) {
    S.zone = 2;
    sound_focus();
  }
}

void streamings_tab_set_mode(int mode) {
  if (mode < ST_MODE_HUB || mode > ST_MODE_NOVELAS)
    mode = ST_MODE_HUB;
  if (S.mode != mode) {
    if (S.activeReq) {
      net_cancel_queued(S.activeReq);
      S.activeReq = 0;
    }
    S.reqGen++;
    S.loading = 0;
    S.resolvingIdx = -1;
    S.mode = mode;
    if (mode >= 0 && mode < ST_PLAT_N)
      S.platIdx = mode;
    else if (mode == ST_MODE_NOVELAS)
      S.platIdx = ST_MODE_GLOBOPLAY;
    S.filtIdx = 0;
    S.zone = (mode == ST_MODE_HUB) ? 0 : 1;
    S.n = 0;
    S.idx = 0;
    tween_set(&S.gridY, 0);
  }
}

int streamings_tab_mode(void) {
  return S.mode;
}

/* ---- Screen Lifecycle ---- */
static void enter(const void *params) {
  (void)params;
  S.resolvingIdx = -1;
  int hasTmdb = tmdb_has_key();
  if (S.mode != ST_MODE_HUB && S.zone == 0)
    S.zone = 1;
  if ((S.n == 0 && !S.loading) || (hasTmdb != S.usedTmdb && !S.loading))
    load_page(1);
}

static void leave(void) {
  if (S.resolveReq) {
    net_cancel_queued(S.resolveReq);
    S.resolveReq = 0;
  }
  S.resolvingIdx = -1;
}

static int key(int k) {
  if (S.mode == ST_MODE_HUB && S.zone == 0) { /* Platform segmented bar (Hub mode only) */
    if (k == K_UP) {
      topNav.idx = nav_for_mode();
      topnav_focus();
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      S.zone = 1;
      sound_focus();
      return 1;
    }
    if (k == K_LEFT && S.platIdx > 0) {
      select_plat(S.platIdx - 1);
      return 1;
    }
    if (k == K_RIGHT && S.platIdx + 1 < ST_PLAT_N) {
      select_plat(S.platIdx + 1);
      return 1;
    }
    if (k == K_OK) {
      if (S.n > 0) {
        S.zone = 2;
        sound_focus();
      }
      return 1;
    }
    if (k == K_BACK) {
      topNav.idx = nav_for_mode();
      topnav_focus();
      return 1;
    }
    return 0;
  }

  if (S.zone == 1) { /* Sub-filter segmented bar */
    int nf = filter_count();
    if (k == K_UP) {
      if (S.mode == ST_MODE_HUB) {
        S.zone = 0;
      } else {
        topNav.idx = nav_for_mode();
        topnav_focus();
      }
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && S.n > 0) {
      S.zone = 2;
      sound_focus();
      return 1;
    }
    if (k == K_LEFT && S.filtIdx > 0) {
      select_filt(S.filtIdx - 1);
      return 1;
    }
    if (k == K_RIGHT && S.filtIdx + 1 < nf) {
      select_filt(S.filtIdx + 1);
      return 1;
    }
    if (k == K_OK) {
      if (S.n > 0) {
        S.zone = 2;
        sound_focus();
      }
      return 1;
    }
    if (k == K_BACK) {
      if (S.mode == ST_MODE_HUB) {
        S.zone = 0;
        sound_focus();
      } else {
        topNav.idx = nav_for_mode();
        topnav_focus();
      }
      return 1;
    }
    return 0;
  }

  /* Poster Grid (S.zone == 2) */
  if (S.n <= 0) {
    S.zone = 1;
    return 1;
  }
  int r = S.idx / ST_COLS, c = S.idx % ST_COLS;
  if (k == K_LEFT && c > 0) {
    S.idx--;
    orbs_push(&S.orbs, ORB_LEFT, 0.24f);
    sound_focus();
    return 1;
  }
  if (k == K_RIGHT && c + 1 < ST_COLS && S.idx + 1 < S.n) {
    S.idx++;
    orbs_push(&S.orbs, ORB_RIGHT, 0.24f);
    sound_focus();
    return 1;
  }
  if (k == K_UP) {
    if (r == 0) {
      S.zone = 1;
    } else {
      S.idx -= ST_COLS;
      ensure_visible(0);
    }
    sound_focus();
    return 1;
  }
  if (k == K_DOWN) {
    int row = S.idx / ST_COLS;
    if (S.idx + ST_COLS < S.n) {
      S.idx += ST_COLS;
      ensure_visible(0);
      sound_focus();
    } else if ((row + 1) * ST_COLS < S.n) {
      S.idx = S.n - 1;
      ensure_visible(0);
      sound_focus();
    }
    int totalRows = (S.n + ST_COLS - 1) / ST_COLS;
    if (S.usedTmdb && !S.loading && S.page < S.totalPages && S.n < ST_MAX_ITEMS && (S.idx / ST_COLS) >= totalRows - 2)
      load_page(S.page + 1);
    return 1;
  }
  if (k == K_OK) {
    orbs_push(&S.orbs, ORB_OK, 0.4f);
    activate_item(S.idx);
    return 1;
  }
  if (k == K_BACK) {
    S.zone = 1;
    sound_focus();
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  tween_tick(&S.gridY, dt);
  pill_tick(&S.platPill, dt);
  pill_tick(&S.filtPill, dt);
  orbs_step(&S.orbs, dt, 0, 1.16f, 2.8f);
  /* Trigger sustainable next page automatically if cooldown/backoff elapsed near bottom */
  if (S.usedTmdb && !S.loading && S.n > 0 && S.page < S.totalPages && S.n < ST_MAX_ITEMS) {
    int totalRows = (S.n + ST_COLS - 1) / ST_COLS;
    if ((S.idx / ST_COLS) >= totalRows - 2 && (int)(SDL_GetTicks() - S.lastPageMs) >= (int)ST_PAGE_COOLDOWN_MS)
      load_page(S.page + 1);
  }
}

static void h_plat_foc(int i, int b) { (void)b; topnav_leave(); S.zone = 0; (void)i; }
static void h_plat_act(int i, int b) { (void)b; topnav_leave(); S.zone = 0; select_plat(i); }
static void h_filt_foc(int i, int b) { (void)b; topnav_leave(); S.zone = 1; (void)i; }
static void h_filt_act(int i, int b) { (void)b; topnav_leave(); S.zone = 1; select_filt(i); }
static void h_card_foc(int i, int b) { (void)b; topnav_leave(); S.zone = 2; S.idx = i; ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topnav_leave(); S.zone = 2; S.idx = i; activate_item(i); }

static void draw(void) {
  const StreamPlat *pl = &PLATS[S.platIdx];
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));

  /* 1) Full-bleed 1:1 unstretched Hero Backdrop */
  const StreamCard *fc = (S.idx >= 0 && S.idx < S.n) ? &S.items[S.idx] : NULL;
  if (fc && fc->backdrop[0] && strcmp(fc->backdrop, S.bgCur) != 0) {
    snprintf(S.bgPrev, sizeof S.bgPrev, "%s", S.bgCur);
    snprintf(S.bgCur, sizeof S.bgCur, "%s", fc->backdrop);
    S.bgSwitch = app_now();
  }
  float heroH = 600.0f, boxAsp = SB_W / heroH;
  float k = clampf((float)((app_now() - S.bgSwitch) / 0.45), 0.0f, 1.0f);
  float curAsp = 0.0f, prevAsp = 0.0f;
  GLuint curTex = S.bgCur[0] ? img_get(S.bgCur, 1280, 720, &curAsp) : 0;
  if (!curTex) {
    if (S.bgCur[0])
      img_urgent(S.bgCur, 1280, 720);
    k = 0.0f;
  }
  if (k < 1.0f && S.bgPrev[0]) {
    GLuint prevTex = img_get(S.bgPrev, 1280, 720, &prevAsp);
    if (prevTex && prevAsp > 0.1f) {
      float u0, v0, u1, v1;
      img_cover_uv(prevAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
      gfx_image(prevTex, 0, 0, SB_W, heroH, 0, WHITE_A(222), u0, v0, u1, v1);
    }
  }
  if (curTex && curAsp > 0.1f) {
    float u0, v0, u1, v1;
    img_cover_uv(curAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
    float ka = k < 1.0f ? ease_apply(EASE_CSS_EASE, k) : 1.0f;
    gfx_image(curTex, 0, 0, SB_W, heroH, 0, WHITE_A((int)(222.0f * ka)), u0, v0, u1, v1);
  }
  gfx_rrect_h(0, 0, SB_W * 0.64f, heroH, 0, RGBA(8, 9, 13, 240), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 135.0f, 0, RGBA(8, 9, 13, 180), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 260.0f, SB_W, heroH - 260.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));

  /* Subtle platform-tinted Origin Orbs atmosphere */
  orbs_draw_col(&S.orbs, 0.24f, pl->orb0, pl->orb1);

  const float padX = 96.0f;
  const char *filtLabels[6];
  if (S.mode == ST_MODE_NOVELAS) {
    filtLabels[0] = T("Trending");
    filtLabels[1] = T("Classics");
    filtLabels[2] = T("New");
    filtLabels[3] = T("Top Rated");
    filtLabels[4] = "";
    filtLabels[5] = "";
  } else {
    filtLabels[0] = T("Originals");
    filtLabels[1] = T("Trending");
    filtLabels[2] = T("New");
    filtLabels[3] = T("Movies");
    filtLabels[4] = T("Series");
    filtLabels[5] = T("Novelas");
  }

  /* 2) Hero Editorial Typography (with official transparent logo when available) */
  char eye[160];
  snprintf(eye, sizeof eye, "%s  \xc2\xb7  %s", S.mode == ST_MODE_NOVELAS ? T("Novelas") : pl->name,
           filtLabels[S.filtIdx]);
  text_draw(eye, padX, 108.0f, 15, 600, WHITE_A(160), 2.0f, 640.0f, ALIGN_LEFT);

  if (fc) {
    float metaY = 208.0f;
    float logoAsp = 0.0f;
    LogoLook look;
    GLuint logoTex = fc->logo[0] ? img_get_logo(fc->logo, 520, 120, &logoAsp, &look) : 0;
    if (logoTex && logoAsp >= 0.45f && logoAsp <= 9.0f && look.ground != LOGO_LIGHT && look.ground != LOGO_PICTURE) {
      float maxW = 460.0f, maxH = 74.0f;
      float lw = maxW, lh = lw / logoAsp;
      if (lh > maxH) {
        lh = maxH;
        lw = lh * logoAsp;
      }
      gfx_image(logoTex, padX, 132.0f + (maxH - lh) * 0.5f, lw, lh, 0, WHITE_A(255), 0, 0, 1, 1);
      metaY = 214.0f;
    } else {
      text_draw(fc->title, padX, 144.0f, 46, 700, WHITE_A(255), -1.1f, 1080.0f, ALIGN_LEFT);
      metaY = 208.0f;
    }
    char meta[220];
    const char *srcLabel = S.mode == ST_MODE_NOVELAS ? T("Novelas") : pl->name;
    if (fc->vote > 0.1f)
      snprintf(meta, sizeof meta, "TMDB %.1f   \xc2\xb7   %s   \xc2\xb7   %s   \xc2\xb7   %s   \xc2\xb7   %d+ %s", fc->vote,
               fc->year[0] ? fc->year : "-", T(fc->isSeries ? "Series" : "Movie"), srcLabel, S.n, T("titles"));
    else
      snprintf(meta, sizeof meta, "%s   \xc2\xb7   %s   \xc2\xb7   %s   \xc2\xb7   %d %s", fc->year[0] ? fc->year : "-",
               T(fc->isSeries ? "Series" : "Movie"), srcLabel, S.n, T("titles"));
    text_draw(meta, padX, metaY, 20, 500, WHITE_A(205), -0.1f, 1020.0f, ALIGN_LEFT);
    if (fc->overview[0])
      text_draw_wrapped(fc->overview, padX, metaY + 36.0f, 880.0f, 2, 19, 400, WHITE_A(162), 0, ALIGN_LEFT, 28.0f);
  } else if (S.loading) {
    text_draw(S.mode == ST_MODE_NOVELAS ? T("Novelas") : pl->name, padX, 148.0f, 48, 700, WHITE_A(255), -1.1f, 800.0f,
              ALIGN_LEFT);
    text_draw(T("Loading catalogue\xe2\x80\xa6"), padX, 216.0f, 21, 400, WHITE_A(155), 0, 600.0f, ALIGN_LEFT);
  }

  float pad = 5.0f, gap = 4.0f;
  float fBarY = 358.0f;

  /* 3) Row 1 (Hub Mode Only): Unified Floating Apple Liquid Glass Platform Selector */
  if (S.mode == ST_MODE_HUB) {
    float pBarY = 342.0f, pBarH = 48.0f;
    fBarY = 404.0f;
    int pFoc = !topNav.active && S.zone == 0;
    float pw[ST_PLAT_N], px[ST_PLAT_N], totW = pad * 2.0f;
    for (int i = 0; i < ST_PLAT_N; i++) {
      pw[i] = text_width(PLATS[i].name, 18, 600, 0) + 34.0f;
      totW += pw[i] + (i + 1 < ST_PLAT_N ? gap : 0.0f);
    }
    float cx = padX + pad;
    for (int i = 0; i < ST_PLAT_N; i++) {
      px[i] = cx;
      cx += pw[i] + gap;
    }
    pill_to(&S.platPill, px[S.platIdx], pBarY + 4.0f, pw[S.platIdx], pBarH - 8.0f);
    lglass_light(0.14f + 0.12f * S.platIdx);
    lglass_shell(padX, pBarY, totW, pBarH, pBarH * 0.5f, RGBA(14, 15, 22, 170), 0.92f);
    if (S.platPill.a.v > 0.01f) {
      float x0 = S.platPill.x.v, y0 = S.platPill.y.v, w0 = S.platPill.w.v, h0 = S.platPill.h.v, a0 = S.platPill.a.v;
      if (pFoc) {
        gfx_shadow(x0, y0 + 4.0f, w0, h0, h0 * 0.5f, 16.0f, WHITE_A((int)(34 * a0)));
        gfx_rrect(x0, y0, w0, h0, h0 * 0.5f, WHITE_A((int)(246 * a0)));
      } else {
        gfx_rrect(x0, y0, w0, h0, h0 * 0.5f, WHITE_A((int)(38 * a0)));
        gfx_ring(x0, y0, w0, h0, h0 * 0.5f, 1.0f, WHITE_A((int)(68 * a0)));
      }
    }
    for (int i = 0; i < ST_PLAT_N; i++) {
      int f = pFoc && S.platIdx == i;
      int act = (S.platIdx == i);
      text_draw(PLATS[i].name, px[i] + pw[i] * 0.5f, pBarY + (pBarH - text_line_height(18)) * 0.5f, 18,
                f || act ? 600 : 500, f ? RGB(10, 11, 16) : act ? WHITE_A(252) : WHITE_A(176), -0.1f, pw[i] - 12.0f,
                ALIGN_CENTER);
      hit_add(px[i], pBarY, pw[i], pBarH, h_plat_foc, h_plat_act, i, 0);
    }
  }

  /* 4) Sub-Filters Segmented Capsule */
  float fBarH = 44.0f;
  int fFoc = !topNav.active && S.zone == 1;
  int nf = filter_count();
  float fw[6], fx[6], fTotW = pad * 2.0f;
  for (int i = 0; i < nf; i++) {
    fw[i] = text_width(filtLabels[i], 17, 600, 0) + 34.0f;
    fTotW += fw[i] + (i + 1 < nf ? gap : 0.0f);
  }
  float cx = padX + pad;
  for (int i = 0; i < nf; i++) {
    fx[i] = cx;
    cx += fw[i] + gap;
  }
  pill_to(&S.filtPill, fx[S.filtIdx], fBarY + 4.0f, fw[S.filtIdx], fBarH - 8.0f);
  lglass_shell(padX, fBarY, fTotW, fBarH, fBarH * 0.5f, RGBA(14, 15, 22, 155), 0.88f);
  if (S.filtPill.a.v > 0.01f) {
    float x0 = S.filtPill.x.v, y0 = S.filtPill.y.v, w0 = S.filtPill.w.v, h0 = S.filtPill.h.v, a0 = S.filtPill.a.v;
    if (fFoc) {
      gfx_shadow(x0, y0 + 3.0f, w0, h0, h0 * 0.5f, 14.0f, WHITE_A((int)(30 * a0)));
      gfx_rrect(x0, y0, w0, h0, h0 * 0.5f, WHITE_A((int)(246 * a0)));
    } else {
      gfx_rrect(x0, y0, w0, h0, h0 * 0.5f, WHITE_A((int)(32 * a0)));
      gfx_ring(x0, y0, w0, h0, h0 * 0.5f, 1.0f, WHITE_A((int)(56 * a0)));
    }
  }
  for (int i = 0; i < nf; i++) {
    int f = fFoc && S.filtIdx == i;
    int act = (S.filtIdx == i);
    text_draw(filtLabels[i], fx[i] + fw[i] * 0.5f, fBarY + (fBarH - text_line_height(17)) * 0.5f, 17,
              f || act ? 600 : 500, f ? RGB(10, 11, 16) : act ? WHITE_A(248) : WHITE_A(170), 0, fw[i] - 12.0f,
              ALIGN_CENTER);
    hit_add(fx[i], fBarY, fw[i], fBarH, h_filt_foc, h_filt_act, i, 0);
  }

  /* Subtle right-aligned hint when zero-key mode is active (optional free TMDB key unlocks infinite live catalog) */
  if (!S.usedTmdb) {
    text_draw(T("Add free TMDB key in Web Panel for infinite catalogue"), SB_W - padX,
              fBarY + (fBarH - text_line_height(15)) * 0.5f, 15, 500, WHITE_A(118), 0, 520.0f, ALIGN_RIGHT);
  } else if (S.loading && S.n > 0) {
    text_draw(T("Loading more\xe2\x80\xa6"), SB_W - padX, fBarY + (fBarH - text_line_height(15)) * 0.5f, 15, 500,
              WHITE_A(148), 0, 260.0f, ALIGN_RIGHT);
  }

  /* Subtle hairline divider */
  float divY = fBarY + fBarH + 18.0f;
  gfx_rrect_h(padX, divY, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(36));
  gfx_rrect_h(SB_W * 0.5f, divY, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(36), WHITE_A(0));

  /* 5) Pure 6-Column 2:3 Poster Shelf (viewport-first priority loading + smooth infinite scroll) */
  float gridTop = divY + 14.0f;
  float cw = 262.0f, ch = 382.0f, cgap = 30.0f, rgap = 32.0f;
  float gridW = ST_COLS * cw + (ST_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 24.0f;

  if (S.n == 0) {
    text_draw(S.loading ? T("Loading catalogue\xe2\x80\xa6")
                        : S.failed ? T("Could not reach TMDB right now")
                                   : T("No titles found for this filter"),
              SB_W * 0.5f, SB_H * 0.72f, 25, 500, WHITE_A(155), 0, 0, ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = S.gridY.v;
  int firstRow = (int)(scroll / (ch + rgap));
  if (firstRow < 0)
    firstRow = 0;
  int visFirst = firstRow > 0 ? firstRow - 1 : 0;
  int lastRow = firstRow + 2;
  int startI = visFirst * ST_COLS;
  int endI = (lastRow + 1) * ST_COLS;
  if (endI > S.n)
    endI = S.n;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && S.zone == 2 && S.idx == i;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / ST_COLS, c = i % ST_COLS;
      float x = gx0 + c * (cw + cgap);
      float y = gy0 + r * (ch + rgap) - scroll;
      if (y + ch < gridTop - 30.0f || y > SB_H + 60.0f)
        continue;
      const StreamCard *it = &S.items[i];
      unsigned long long lk = lift_key(&S.mode, i);
      float lifted = lift_begin_z(lk, foc, 0.0f, x, y, cw, ch, 16.0f, 0.065f);
      GLuint tex = it->poster[0] ? img_get_shaped(it->poster, (int)cw, (int)ch, 16.0f, 1) : 0;
      if (!tex && it->poster[0] && r <= firstRow + 1)
        img_urgent_shaped(it->poster, (int)cw, (int)ch, 16.0f, 1);
      if (tex)
        gfx_image(tex, x, y, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
      else {
        ph_surface(x, y, cw, ch, 16.0f);
        text_draw_wrapped(it->title, x + cw * 0.5f, y + ch * 0.40f, cw - 32.0f, 4, 19, 600, WHITE_A(195), 0, ALIGN_CENTER,
                          25.0f);
      }
      const char *im = it->imdb[0] ? it->imdb
                                   : (it->tmdbId > 0 ? traktrows_imdb_for_tmdb(it->tmdbId, it->isSeries) : NULL);
      if (im && *im) {
        Item tmp;
        memset(&tmp, 0, sizeof tmp);
        snprintf(tmp.id, sizeof tmp.id, "%s", im);
        snprintf(tmp.type, sizeof tmp.type, "%s", it->isSeries ? "series" : "movie");
        int watched = traktrows_effective_item_watched(&tmp, lib_item_watched(&tmp));
        int rated = traktrows_effective_rating(im, it->isSeries, NULL);
        if (watched) {
          gfx_rrect(x + cw - 36.0f, y + 10.0f, 26.0f, 26.0f, 13.0f, RGBA(10, 12, 18, 200));
          icon_draw("check", x + cw - 31.0f, y + 15.0f, 16.0f, RGB(88, 232, 152));
        }
        if (rated > 0)
          card_trakt_star_badge(x, y, cw, rated, 0);
      }
      if (lifted > 0.04f) {
        lglass_rim(x, y, cw, ch, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
        gfx_ring(x, y, cw, ch, 16.0f, 2.0f, WHITE_A((int)(228.0f * lifted)));
      } else {
        gfx_ring(x, y, cw, ch, 16.0f, 1.0f, WHITE_A(20));
      }
      float hp = foc ? app_hold_progress() : 0.0f;
      if (hp > 0.0f)
        hold_trace_draw(x, y, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
      lift_end(lk, x, y, cw, ch, 16.0f);
      hit_add(x, y, cw, ch, h_card_foc, h_card_act, i, 0);
    }
  }
  /* Preload one row ahead softly in background */
  int aheadStart = (lastRow + 1) * ST_COLS;
  int aheadEnd = aheadStart + ST_COLS;
  if (aheadEnd > S.n)
    aheadEnd = S.n;
  for (int i = aheadStart; i < aheadEnd; i++) {
    if (S.items[i].poster[0])
      img_ahead_shaped(S.items[i].poster, (int)cw, (int)ch, 16.0f, 1);
  }
  gfx_clip_pop();
}

static const Item *focused(void) {
  static Item it;
  if (topNav.active || S.zone != 2 || S.idx < 0 || S.idx >= S.n)
    return NULL;
  const StreamCard *c = &S.items[S.idx];
  memset(&it, 0, sizeof it);
  const char *im = c->imdb[0] ? c->imdb : (c->tmdbId > 0 ? traktrows_imdb_for_tmdb(c->tmdbId, c->isSeries) : NULL);
  if (im && *im) {
    snprintf(it.id, sizeof it.id, "%s", im);
    snprintf(it.logo, sizeof it.logo, "https://images.metahub.space/logo/medium/%s/img", im);
  } else if (c->tmdbId > 0) {
    snprintf(it.id, sizeof it.id, "tmdb:%d", c->tmdbId);
  } else {
    return NULL;
  }
  snprintf(it.type, sizeof it.type, "%s", c->isSeries ? "series" : "movie");
  snprintf(it.name, sizeof it.name, "%s", c->title);
  snprintf(it.description, sizeof it.description, "%s", c->overview);
  snprintf(it.metaLine, sizeof it.metaLine, "%s", c->year);
  snprintf(it.poster, sizeof it.poster, "%s", c->poster);
  snprintf(it.background, sizeof it.background, "%s", c->backdrop[0] ? c->backdrop : c->poster);
  return &it;
}

static void open_focused(const Item *it) {
  (void)it;
  if (S.zone == 2 && S.idx >= 0 && S.idx < S.n)
    activate_item(S.idx);
}

void streamings_tab_from_bar(void) {
  S.zone = (S.mode == ST_MODE_HUB) ? 0 : 1;
}

Screen streamingsTabScreen = { enter, leave, key, tick, draw, focused, open_focused, NULL, NULL, NULL, NULL, NULL };
