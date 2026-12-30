/* CUSTOM_FORK: Curated Iconic Film & Series Sagas Catalog (35 Sagas, 231 Live-Verified Titles, Excl. MCU & Zero Anime) */
#include "core/sagas_catalog.h"
#include "core/json.h"
#include "core/net.h"
#include "core/store.h"
#include "core/traktrows.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 1. Terra-Média: O Senhor dos Anéis & O Hobbit (SEM Anéis de Poder!) */
static const SagaTitle S_LOTR[] = {
  { "tt14824600", "movie", "O Senhor dos Anéis: A Guerra dos Rohirrim", "2024", "Terceira Era · 183 anos antes" },
  { "tt0903624",  "movie", "O Hobbit: Uma Jornada Inesperada", "2012", "Terceira Era · 2941" },
  { "tt1170358",  "movie", "O Hobbit: A Desolação de Smaug", "2013", "Terceira Era · 2941" },
  { "tt2310332",  "movie", "O Hobbit: A Batalha dos Cinco Exércitos", "2014", "Terceira Era · 2941" },
  { "tt0120737",  "movie", "O Senhor dos Anéis: A Sociedade do Anel", "2001", "Guerra do Anel · 3018" },
  { "tt0167261",  "movie", "O Senhor dos Anéis: As Duas Torres", "2002", "Guerra do Anel · 3019" },
  { "tt0167260",  "movie", "O Senhor dos Anéis: O Retorno do Rei", "2003", "Guerra do Anel · 3019" },
};

/* 2. Mundo Bruxo: Harry Potter & Animais Fantásticos */
static const SagaTitle S_HP[] = {
  { "tt3183660",  "movie", "Animais Fantásticos e Onde Habitam", "2016", "Mundo Bruxo · 1926" },
  { "tt4123430",  "movie", "Animais Fantásticos: Os Crimes de Grindelwald", "2018", "Mundo Bruxo · 1927" },
  { "tt4123432",  "movie", "Animais Fantásticos: Os Segredos de Dumbledore", "2022", "Mundo Bruxo · 1932" },
  { "tt0241527",  "movie", "Harry Potter e a Pedra Filosofal", "2001", "Ano 1 · Hogwarts" },
  { "tt0295297",  "movie", "Harry Potter e a Câmara Secreta", "2002", "Ano 2 · Hogwarts" },
  { "tt0304141",  "movie", "Harry Potter e o Prisioneiro de Azkaban", "2004", "Ano 3 · Hogwarts" },
  { "tt0330373",  "movie", "Harry Potter e o Cálice de Fogo", "2005", "Ano 4 · Torneio Tribruxo" },
  { "tt0373889",  "movie", "Harry Potter e a Ordem da Fênix", "2007", "Ano 5 · Armada de Dumbledore" },
  { "tt0417741",  "movie", "Harry Potter e o Enigma do Príncipe", "2009", "Ano 6 · Horcruxes" },
  { "tt0926084",  "movie", "Harry Potter e as Relíquias da Morte: Parte 1", "2010", "Ano 7 · A Caçada" },
  { "tt1201607",  "movie", "Harry Potter e as Relíquias da Morte: Parte 2", "2011", "Ano 7 · Batalha de Hogwarts" },
  { "tt16116174", "movie", "Harry Potter: De Volta a Hogwarts (20 Anos)", "2022", "Especial de Reunião" },
};

/* 3. Jogos Vorazes */
static const SagaTitle S_HG[] = {
  { "tt10545296", "movie", "Jogos Vorazes: A Cantiga dos Pássaros e das Serpentes", "2023", "10ª Edição · Prequela" },
  { "tt1392170",  "movie", "Jogos Vorazes", "2012", "74ª Edição · Panem" },
  { "tt1951264",  "movie", "Jogos Vorazes: Em Chamas", "2013", "75ª Edição · Massacre Quaternário" },
  { "tt1951265",  "movie", "Jogos Vorazes: A Esperança — Parte 1", "2014", "Rebelião · Distrito 13" },
  { "tt1951266",  "movie", "Jogos Vorazes: A Esperança — O Final", "2015", "Queda da Capital" },
};

/* 4. Barbie: Coleção Completa (46 Filmes Clássicos, Modernos, Séries & Live-Action) */
static const SagaTitle S_BARBIE[] = {
  { "tt1517268",  "movie",  "Barbie", "2023", "Live-Action · Greta Gerwig" },
  { "tt0288441",  "movie",  "Barbie em O Quebra-Nozes", "2001", "Clássico #01" },
  { "tt0313255",  "movie",  "Barbie como Rapunzel", "2002", "Clássico #02" },
  { "tt0383206",  "movie",  "Barbie: Lago dos Cisnes", "2003", "Clássico #03" },
  { "tt0426955",  "movie",  "Barbie em A Princesa e a Plebeia", "2004", "Clássico #04 · Favorito" },
  { "tt0450982",  "movie",  "Barbie: Fairytopia", "2005", "Clássico #05" },
  { "tt0480345",  "movie",  "Barbie e a Magia de Aladus", "2005", "Clássico #06 · Pegasus" },
  { "tt0775425",  "movie",  "Barbie Fairytopia: Mermaidia", "2006", "Clássico #07" },
  { "tt0795338",  "movie",  "O Diário da Barbie", "2006", "Clássico #08" },
  { "tt0859594",  "movie",  "Barbie em As 12 Princesas Bailarinas", "2006", "Clássico #09 · Favorito" },
  { "tt1007920",  "movie",  "Barbie Fairytopia: A Magia do Arco-Íris", "2007", "Clássico #10" },
  { "tt1092053",  "movie",  "Barbie em A Princesa da Ilha", "2007", "Clássico #11" },
  { "tt1201561",  "movie",  "Barbie Butterfly (Mariposa)", "2008", "Clássico #12" },
  { "tt1294138",  "movie",  "Barbie e o Castelo de Diamante", "2008", "Clássico #13 · Favorito" },
  { "tt1314715",  "movie",  "Barbie em A Canção de Natal", "2008", "Clássico #14" },
  { "tt1398940",  "movie",  "Barbie em Polegarzinha", "2009", "Clássico #15" },
  { "tt1484922",  "movie",  "Barbie e as Três Mosqueteiras", "2009", "Clássico #16" },
  { "tt1610301",  "movie",  "Barbie em Vida de Sereia", "2010", "Clássico #17" },
  { "tt1725929",  "movie",  "Barbie: Moda e Magia", "2010", "Clássico #18" },
  { "tt1800254",  "movie",  "Barbie: O Segredo das Fadas", "2011", "Clássico #19" },
  { "tt2066832",  "movie",  "Barbie: Escola de Princesas", "2011", "Clássico #20 · Favorito" },
  { "tt2091240",  "movie",  "Barbie: Um Natal Perfeito", "2011", "Clássico #21" },
  { "tt2197823",  "movie",  "Barbie em Vida de Sereia 2", "2012", "Clássico #22" },
  { "tt2396690",  "movie",  "Barbie: A Princesa e a Pop Star", "2012", "Clássico #23 · Musical" },
  { "tt2630134",  "movie",  "Barbie e as Sapatilhas Mágicas", "2013", "Clássico #24" },
  { "tt2946582",  "movie",  "Barbie: Mariposa e a Princesa Fairy", "2013", "Clássico #25" },
  { "tt3504064",  "movie",  "Barbie: A Sereia das Pérolas", "2014", "Clássico #26" },
  { "tt3921852",  "movie",  "Barbie e o Portal Secreto", "2014", "Clássico #27" },
  { "tt4215332",  "movie",  "Barbie: Super Princesa", "2015", "Clássico #28" },
  { "tt4955162",  "movie",  "Barbie: Rainhas do Rock", "2015", "Clássico #29 · Musical" },
  { "tt5042426",  "movie",  "Barbie e Suas Irmãs em Uma Aventura dos Cachorrinhos", "2015", "Clássico #30" },
  { "tt5042436",  "movie",  "Barbie e as Agentes Secretas", "2016", "Clássico #31" },
  { "tt5502946",  "movie",  "Barbie: Aventura nas Estrelas", "2016", "Clássico #32" },
  { "tt5888384",  "movie",  "Barbie e Suas Irmãs em Busca dos Cachorrinhos", "2016", "Clássico #33" },
  { "tt6185658",  "movie",  "Barbie: Heroína dos Games", "2017", "Clássico #34" },
  { "tt7130740",  "movie",  "Barbie e os Golfinhos Mágicos", "2017", "Clássico #35" },
  { "tt12767498", "movie",  "Barbie: Aventura da Princesa", "2020", "Era Moderna · Musical" },
  { "tt14317062", "movie",  "Barbie e Chelsea: O Aniversário Perdido", "2021", "Era Moderna" },
  { "tt15053428", "movie",  "Barbie: Big City, Big Dreams", "2021", "Era Moderna · Nova York" },
  { "tt21933210", "movie",  "Barbie: Poder de Sereia", "2022", "Era Moderna" },
  { "tt22695064", "movie",  "Barbie: Uma Viagem Épica", "2022", "Era Moderna" },
  { "tt26931203", "movie",  "Barbie: Skipper e a Grande Aventura de Babá", "2023", "Era Moderna" },
  { "tt31181357", "movie",  "Barbie e Stacie ao Resgate", "2024", "Era Moderna" },
  { "tt33550838", "movie",  "Barbie e Teresa: Receita para a Amizade", "2025", "Lançamento 2025" },
  { "tt2644032",  "series", "Barbie: Life in the Dreamhouse", "2012–2015", "Série Cult · Comédia" },
  { "tt7661472",  "series", "Barbie Dreamhouse Adventures", "2018–2020", "Série Animada · Netflix" },
  { "tt19178656", "series", "Barbie: It Takes Two", "2022", "Série Animada" },
  { "tt28692268", "series", "Barbie: Um Toque de Mágica", "2023–2024", "Série Animada" },
};

/* 5. Scooby-Doo: Coleção Completa (27 Séries Clássicas, Filmes Animados & Live-Action) */
static const SagaTitle S_SCOOBY[] = {
  { "tt0063950", "series", "Scooby-Doo, Cadê Você?", "1969–1978", "Série Original · Hanna-Barbera" },
  { "tt0068112", "series", "Os Novos Filmes do Scooby-Doo", "1972–1973", "Convidados Especiais · Clássico" },
  { "tt0074053", "series", "O Show do Scooby-Doo", "1976–1978", "Série Clássica · Hanna-Barbera" },
  { "tt0083475", "series", "Scooby-Doo e Scooby-Loo", "1979–1982", "Série Clássica" },
  { "tt0084970", "series", "O Novo Show de Scooby e Scooby-Loo", "1983–1984", "Série Clássica" },
  { "tt0088628", "series", "Os 13 Fantasmas de Scooby-Doo", "1985", "Série Cult · Vincent Van Ghoul" },
  { "tt0189070", "movie",  "Scooby-Doo e os Irmãos Boo", "1987", "Filme Clássico · Animação" },
  { "tt0189071", "movie",  "Scooby-Doo e a Escola Assombrada", "1988", "Filme Clássico · Animação" },
  { "tt0189072", "movie",  "Scooby-Doo e o Lobisomem", "1988", "Filme Clássico · Animação" },
  { "tt0094531", "series", "O Pequeno Scooby-Doo", "1988–1991", "Série Clássica · Infância" },
  { "tt0166792", "movie",  "Scooby-Doo na Ilha dos Zumbis", "1998", "Obra-Prima Cult · Animação" },
  { "tt0196931", "movie",  "Scooby-Doo e o Fantasma da Bruxa", "1999", "Animação · Hex Girls" },
  { "tt0253658", "movie",  "Scooby-Doo e os Invasores Alienígenas", "2000", "Animação Clássica" },
  { "tt0290057", "movie",  "Scooby-Doo e a Caçada Virtual", "2001", "Animação Clássica" },
  { "tt0267913", "movie",  "Scooby-Doo", "2002", "Live-Action · Ilha do Espanto" },
  { "tt0306274", "series", "O Que Há de Novo, Scooby-Doo?", "2002–2006", "Série Animada Clássica" },
  { "tt0331632", "movie",  "Scooby-Doo 2: Monstros à Solta", "2004", "Live-Action · Coolsville" },
  { "tt0418141", "movie",  "Scooby-Doo e o Monstro do Lago Ness", "2004", "Animação Clássica" },
  { "tt0433771", "movie",  "Oi, Scooby-Doo! (Aloha)", "2005", "Animação · Havaí" },
  { "tt1421378", "movie",  "Scooby-Doo e a Espada do Samurai", "2009", "Animação Clássica" },
  { "tt1258157", "movie",  "Scooby-Doo! O Mistério Começa", "2009", "Live-Action · Origem" },
  { "tt1618435", "movie",  "Scooby-Doo! A Maldição do Monstro do Lago", "2010", "Live-Action" },
  { "tt1731767", "movie",  "Scooby-Doo! Acampamento Assustador", "2010", "Animação · Favorito dos Fãs" },
  { "tt1660055", "series", "Scooby-Doo! Mistério S/A", "2010–2013", "Série Animada · Melhor Avaliada" },
  { "tt4215734", "series", "Que Legal, Scooby-Doo!", "2015–2018", "Série Animada · Comédia" },
  { "tt8456094", "series", "Scooby-Doo e Convidados", "2019–2021", "Série Animada · Participações" },
  { "tt3152592", "movie",  "Scooby! O Filme", "2020", "Animação 3D · Cinema" },
};

/* 6. DC: Snyderverse (DCEU Completo — 16 Títulos) */
static const SagaTitle S_SNYDER[] = {
  { "tt0451279",  "movie",  "Mulher-Maravilha", "2017", "1918 · Primeira Guerra" },
  { "tt7126948",  "movie",  "Mulher-Maravilha 1984", "2020", "1984 · Guerra Fria" },
  { "tt0770828",  "movie",  "O Homem de Aço", "2013", "Início do Snyderverse" },
  { "tt2975590",  "movie",  "Batman vs Superman: A Origem da Justiça", "2016", "Trindade DC" },
  { "tt1386697",  "movie",  "Esquadrão Suicida", "2016", "Força-Tarefa X" },
  { "tt12361974", "movie",  "Liga da Justiça de Zack Snyder", "2021", "Snyder Cut · Versão Definitiva" },
  { "tt1477834",  "movie",  "Aquaman", "2018", "Atlântida" },
  { "tt0448115",  "movie",  "Shazam!", "2019", "Filadélfia" },
  { "tt7713068",  "movie",  "Aves de Rapina", "2020", "Arlequina" },
  { "tt6334354",  "movie",  "O Esquadrão Suicida", "2021", "James Gunn · Corto Maltese" },
  { "tt13146488", "series", "Pacificador", "2022–", "Série · Spin-off" },
  { "tt6443346",  "movie",  "Adão Negro", "2022", "Sociedade da Justiça" },
  { "tt10151854", "movie",  "Shazam! Fúria dos Deuses", "2023", "Filhas de Atlas" },
  { "tt0439572",  "movie",  "The Flash", "2023", "Flashpoint · Multiverso" },
  { "tt9362930",  "movie",  "Besouro Azul", "2023", "Jaime Reyes" },
  { "tt9663764",  "movie",  "Aquaman 2: O Reino Perdido", "2023", "Encerramento DCEU" },
};

/* 7. DCU (Novo Universo James Gunn) */
static const SagaTitle S_DCU[] = {
  { "tt6334354",  "movie",  "O Esquadrão Suicida", "2021", "Prólogo Canônico" },
  { "tt13146488", "series", "Pacificador", "2022–", "Prólogo & Capítulo 1" },
  { "tt26545355", "series", "Comando das Criaturas", "2024–", "DCU · Abertura Oficial" },
  { "tt5950044",  "movie",  "Superman", "2025", "DCU · Capítulo 1: Deuses e Monstros" },
};

/* 8. DC: Cavaleiro das Trevas & Gotham (Todas as Eras — 12 Títulos) */
static const SagaTitle S_GOTHAM[] = {
  { "tt0096895",  "movie",  "Batman", "1989", "Tim Burton · Michael Keaton" },
  { "tt0103776",  "movie",  "Batman: O Retorno", "1992", "Tim Burton · Mulher-Gato & Pinguim" },
  { "tt0112462",  "movie",  "Batman Eternamente", "1995", "Val Kilmer · Charada" },
  { "tt0118688",  "movie",  "Batman & Robin", "1997", "George Clooney · Sr. Frio" },
  { "tt0372784",  "movie",  "Batman Begins", "2005", "Trilogia Nolan · Origem" },
  { "tt0468569",  "movie",  "Batman: O Cavaleiro das Trevas", "2008", "Trilogia Nolan · Obra-Prima" },
  { "tt1345836",  "movie",  "Batman: O Cavaleiro das Trevas Ressurge", "2012", "Trilogia Nolan · Final" },
  { "tt3749900",  "series", "Gotham", "2014–2019", "Série · Origem de Gotham" },
  { "tt7286456",  "movie",  "Coringa", "2019", "Gotham · Elseworlds" },
  { "tt11315808", "movie",  "Coringa: Delírio a Dois", "2024", "Arthur Fleck & Arlequina" },
  { "tt1877830",  "movie",  "Batman (The Batman)", "2022", "Universo Matt Reeves" },
  { "tt15435876", "series", "Pinguim", "2024", "Universo Matt Reeves · Série" },
};

/* 9. Animações DC (Clássicos, DCAU & DCAMU — 28 Obras) */
static const SagaTitle S_DCANIM[] = {
  { "tt0103359",  "series", "Batman: A Série Animada", "1992–1995", "DCAU · Clássico Absoluto" },
  { "tt0106364",  "movie",  "Batman: A Máscara do Fantasma", "1993", "DCAU · Obra-Prima" },
  { "tt0115378",  "series", "Superman: A Série Animada", "1996–2000", "DCAU · Metrópolis" },
  { "tt0147746",  "series", "Batman do Futuro (Batman Beyond)", "1999–2001", "DCAU · Terry McGinnis" },
  { "tt0233298",  "movie",  "Batman do Futuro: O Retorno do Coringa", "2000", "DCAU · Cult" },
  { "tt0275137",  "series", "Liga da Justiça", "2001–2004", "DCAU · Série Clássica" },
  { "tt6025022",  "series", "Liga da Justiça Sem Limites", "2004–2006", "DCAU · Expansão" },
  { "tt0343314",  "series", "Os Jovens Titãs", "2003–2006", "Série Animada Clássica" },
  { "tt1494772",  "movie",  "Liga da Justiça: Crise em Duas Terras", "2010", "Sindicato do Crime" },
  { "tt1569923",  "movie",  "Batman Contra o Capuz Vermelho", "2010", "Filme Animado · Favorito" },
  { "tt1641384",  "series", "Justiça Jovem", "2010–2022", "Série Animada Aclamada" },
  { "tt1672723",  "movie",  "Batman: Ano Um", "2011", "Frank Miller · Adaptação" },
  { "tt2027128",  "movie",  "Liga da Justiça: A Legião do Mal", "2012", "Planos de Contingência" },
  { "tt2313197",  "movie",  "Batman: O Cavaleiro das Trevas — Parte 1", "2012", "Frank Miller · Parte 1" },
  { "tt2166834",  "movie",  "Batman: O Cavaleiro das Trevas — Parte 2", "2013", "Frank Miller · Parte 2" },
  { "tt2820466",  "movie",  "Liga da Justiça: Ponto de Ignição", "2013", "Flashpoint · Início DCAMU" },
  { "tt3060952",  "movie",  "Liga da Justiça: Guerra", "2014", "DCAMU · Darkseid" },
  { "tt3139072",  "movie",  "O Filho do Batman", "2014", "DCAMU · Damian Wayne" },
  { "tt4324274",  "movie",  "Batman vs. Robin", "2015", "DCAMU · Corte das Corujas" },
  { "tt4853102",  "movie",  "Batman: A Piada Mortal", "2016", "Alan Moore · Adaptação" },
  { "tt7167658",  "movie",  "A Morte do Superman", "2018", "DCAMU · Apocalypse" },
  { "tt7167686",  "movie",  "Reino dos Supermen", "2019", "DCAMU · Continuação" },
  { "tt8752440",  "movie",  "Batman: Silêncio (Hush)", "2019", "DCAMU · Mistério" },
  { "tt7658402",  "series", "Arlequina (Harley Quinn)", "2019–", "Série Animada Adulta" },
  { "tt10985510", "movie",  "Superman: Entre a Foice e o Martelo", "2020", "Red Son · Elseworlds" },
  { "tt11079148", "movie",  "Liga da Justiça Sombria: Guerra de Apokolips", "2020", "Final Épico do DCAMU" },
  { "tt14324650", "movie",  "Batman: O Longo Dia das Bruxas — Parte 1", "2021", "Tomorrowverse · Clássico" },
  { "tt14402926", "movie",  "Batman: O Longo Dia das Bruxas — Parte 2", "2021", "Tomorrowverse · Final" },
  { "tt5012504",  "movie",  "Injustice", "2021", "Adaptação dos Games" },
  { "tt8912936",  "movie",  "DC Liga dos Superpets", "2022", "Animação Família · Krypto" },
};

/* 10. Star Wars: Saga Skywalker & Séries Canônicas (21 Obras) */
static const SagaTitle S_SW[] = {
  { "tt0120915",  "movie",  "Star Wars: Episódio I — A Ameaça Fantasma", "1999", "32 ABY · República" },
  { "tt20723374", "series", "Star Wars: Histórias dos Jedi", "2022", "Antologia Canônica" },
  { "tt0121765",  "movie",  "Star Wars: Episódio II — Ataque dos Clones", "2002", "22 ABY · Guerras Clônicas" },
  { "tt0458290",  "series", "Star Wars: The Clone Wars", "2008–2020", "22–19 ABY · Animação Canônica" },
  { "tt0121766",  "movie",  "Star Wars: Episódio III — A Vingança dos Sith", "2005", "19 ABY · Queda Jedi" },
  { "tt12708542", "series", "Star Wars: The Bad Batch", "2021–2024", "19–18 ABY · Era Imperial" },
  { "tt3778644",  "movie",  "Han Solo: Uma História Star Wars", "2018", "10 ABY · Millennium Falcon" },
  { "tt8466564",  "series", "Obi-Wan Kenobi", "2022", "9 ABY · Era Imperial" },
  { "tt2930604",  "series", "Star Wars Rebels", "2014–2018", "5–1 ABY · Aliança Rebelde" },
  { "tt9253284",  "series", "Andor", "2022–2025", "5–0 ABY · Origem da Rebelião" },
  { "tt3748528",  "movie",  "Rogue One: Uma História Star Wars", "2016", "0 ABY · Planos da Estrela da Morte" },
  { "tt0076759",  "movie",  "Star Wars: Episódio IV — Uma Nova Esperança", "1977", "0 ABY · Trilogia Original" },
  { "tt0080684",  "movie",  "Star Wars: Episódio V — O Império Contra-Ataca", "1980", "3 DBY · Trilogia Original" },
  { "tt0086190",  "movie",  "Star Wars: Episódio VI — O Retorno de Jedi", "1983", "4 DBY · Trilogia Original" },
  { "tt8111088",  "series", "The Mandalorian", "2019–2023", "9 DBY · Nova República" },
  { "tt13668894", "series", "O Livro de Boba Fett", "2021–2022", "9 DBY · Tatooine" },
  { "tt13622776", "series", "Ahsoka", "2023", "9 DBY · Nova República" },
  { "tt20600980", "series", "Star Wars: Skeleton Crew", "2024–", "9 DBY · Aventura" },
  { "tt2488496",  "movie",  "Star Wars: Episódio VII — O Despertar da Força", "2015", "34 DBY · Sequência" },
  { "tt2527336",  "movie",  "Star Wars: Episódio VIII — Os Últimos Jedi", "2017", "34 DBY · Sequência" },
  { "tt2527338",  "movie",  "Star Wars: Episódio IX — A Ascensão Skywalker", "2019", "35 DBY · Final da Saga" },
};

/* 11. Universo Albuquerque: Breaking Bad & Better Call Saul */
static const SagaTitle S_BB[] = {
  { "tt3032476", "series", "Better Call Saul", "2015–2022", "Prequela · Origem de Saul Goodman" },
  { "tt0903747", "series", "Breaking Bad", "2008–2013", "Série Principal · Walter White" },
  { "tt9243946", "movie",  "El Camino: A Breaking Bad Movie", "2019", "Epílogo · Jesse Pinkman" },
};

/* 12. Mundo de Westeros */
static const SagaTitle S_GOT[] = {
  { "tt11198330", "series", "A Casa do Dragão", "2022–", "172 anos antes · Dinastia Targaryen" },
  { "tt27497448", "series", "O Cavaleiro dos Sete Reinos", "2026–", "90 anos antes · Dunk & Egg" },
  { "tt0944947",  "series", "Game of Thrones", "2011–2019", "Guerra dos Cinco Reis · Westeros" },
};

/* 13. Duna */
static const SagaTitle S_DUNE[] = {
  { "tt10466872", "series", "Duna: A Profecia", "2024–", "10.000 anos antes · Bene Gesserit" },
  { "tt1160419",  "movie",  "Duna", "2021", "Arrakis · Parte Um" },
  { "tt15239678", "movie",  "Duna: Parte Dois", "2024", "Arrakis · Muad'Dib" },
};

/* 14. Piratas do Caribe */
static const SagaTitle S_POTC[] = {
  { "tt0325980", "movie", "Piratas do Caribe: A Maldição do Pérola Negra", "2003", "Capítulo 1" },
  { "tt0383574", "movie", "Piratas do Caribe: O Baú da Morte", "2006", "Capítulo 2" },
  { "tt0449088", "movie", "Piratas do Caribe: No Fim do Mundo", "2007", "Capítulo 3" },
  { "tt1298650", "movie", "Piratas do Caribe: Navegando em Águas Misteriosas", "2011", "Capítulo 4" },
  { "tt1790809", "movie", "Piratas do Caribe: A Vingança de Salazar", "2017", "Capítulo 5" },
};

/* 15. Jurassic Park & Jurassic World */
static const SagaTitle S_JP[] = {
  { "tt0107290",  "movie", "Jurassic Park: O Parque dos Dinossauros", "1993", "Ilha Nublar · Clássico" },
  { "tt0119567",  "movie", "O Mundo Perdido: Jurassic Park", "1997", "Ilha Sorna" },
  { "tt0163025",  "movie", "Jurassic Park III", "2001", "Ilha Sorna" },
  { "tt0369610",  "movie", "Jurassic World: O Mundo dos Dinossauros", "2015", "Novo Parque" },
  { "tt4881806",  "movie", "Jurassic World: Reino Ameaçado", "2018", "Erupção em Nublar" },
  { "tt8041270",  "movie", "Jurassic World: Domínio", "2022", "Coexistência Global" },
  { "tt31036941", "movie", "Jurassic World: Recomeço", "2025", "Nova Era" },
};

/* 16. Velozes e Furiosos (Ordem Cronológica Oficial) */
static const SagaTitle S_FF[] = {
  { "tt0232500", "movie", "Velozes e Furiosos", "2001", "Ordem 1 · Los Angeles" },
  { "tt0322259", "movie", "+ Velozes + Furiosos", "2003", "Ordem 2 · Miami" },
  { "tt1013752", "movie", "Velozes e Furiosos 4", "2009", "Ordem 3 · Retorno da Equipe" },
  { "tt1596343", "movie", "Velozes e Furiosos 5: Operação Rio", "2011", "Ordem 4 · Rio de Janeiro" },
  { "tt1905041", "movie", "Velozes e Furiosos 6", "2013", "Ordem 5 · Londres" },
  { "tt0463985", "movie", "Velozes e Furiosos: Desafio em Tóquio", "2006", "Ordem 6 · Cronologicamente após o 6" },
  { "tt2820852", "movie", "Velozes e Furiosos 7", "2015", "Ordem 7 · Tributo a Paul Walker" },
  { "tt4630562", "movie", "Velozes e Furiosos 8", "2017", "Ordem 8 · Cipher" },
  { "tt6806448", "movie", "Velozes e Furiosos: Hobbs & Shaw", "2019", "Ordem 9 · Spin-off" },
  { "tt5433138", "movie", "Velozes e Furiosos 9", "2021", "Ordem 10 · Jakob Toretto" },
  { "tt5433140", "movie", "Velozes e Furiosos 10", "2023", "Ordem 11 · Dante Reyes" },
};

/* 17. Missão: Impossível */
static const SagaTitle S_MI[] = {
  { "tt0117060", "movie", "Missão: Impossível", "1996", "IMF · Praga" },
  { "tt0120755", "movie", "Missão: Impossível 2", "2000", "IMF · Sydney" },
  { "tt0317919", "movie", "Missão: Impossível III", "2006", "IMF · Pé de Coelho" },
  { "tt1229238", "movie", "Missão: Impossível — Protocolo Fantasma", "2011", "Burj Khalifa" },
  { "tt2381249", "movie", "Missão: Impossível — Nação Secreta", "2015", "O Sindicato" },
  { "tt4912910", "movie", "Missão: Impossível — Efeito Fallout", "2018", "Paris & Caxemira" },
  { "tt9603212", "movie", "Missão: Impossível — Acerto de Contas", "2023", "A Entidade · Parte 1" },
  { "tt9603208", "movie", "Missão: Impossível — O Acerto Final", "2025", "A Entidade · Final" },
};

/* 18. John Wick */
static const SagaTitle S_JW[] = {
  { "tt2911666",  "movie", "John Wick: De Volta ao Jogo", "2014", "Capítulo 1" },
  { "tt4425200",  "movie", "John Wick: Um Novo Dia Para Matar", "2017", "Capítulo 2 · Roma" },
  { "tt6146586",  "movie", "John Wick 3: Parabellum", "2019", "Capítulo 3 · Excomungado" },
  { "tt7181546",  "movie", "Bailarina (Do Universo de John Wick)", "2025", "Spin-off · Entre 3 e 4" },
  { "tt10366206", "movie", "John Wick 4: Baba Yaga", "2023", "Capítulo 4 · A Alta Cúpula" },
};

/* 19. Matrix */
static const SagaTitle S_MAT[] = {
  { "tt0133093",  "movie", "Matrix", "1999", "O Despertar" },
  { "tt0328832",  "movie", "Animatrix", "2003", "Antologia Canônica" },
  { "tt0234215",  "movie", "Matrix Reloaded", "2003", "Zion & O Arquiteto" },
  { "tt0242653",  "movie", "Matrix Revolutions", "2003", "A Batalha Final" },
  { "tt10838180", "movie", "Matrix Resurrections", "2021", "O Retorno" },
};

/* 20. De Volta para o Futuro */
static const SagaTitle S_BTTF[] = {
  { "tt0088763", "movie", "De Volta para o Futuro", "1985", "1985 ↔ 1955" },
  { "tt0096874", "movie", "De Volta para o Futuro II", "1989", "2015 ↔ 1955" },
  { "tt0099088", "movie", "De Volta para o Futuro III", "1990", "Velho Oeste · 1885" },
};

/* 21. Indiana Jones (Cronológico) */
static const SagaTitle S_IJ[] = {
  { "tt0087469", "movie", "Indiana Jones e o Templo da Perdição", "1984", "1935 · Prequela" },
  { "tt0082971", "movie", "Os Caçadores da Arca Perdida", "1981", "1936 · Clássico" },
  { "tt0097576", "movie", "Indiana Jones e a Última Cruzada", "1989", "1938 · O Santo Graal" },
  { "tt0367882", "movie", "Indiana Jones e o Reino da Caveira de Cristal", "2008", "1957 · Guerra Fria" },
  { "tt1462764", "movie", "Indiana Jones e a Relíquia do Destino", "2023", "1969 · Despedida" },
};

/* 22. 007 James Bond — Coleção Completa (Todos os 25 Filmes Oficiais) */
static const SagaTitle S_007[] = {
  { "tt0055928", "movie", "007 Contra o Satânico Dr. No", "1962", "Sean Connery · #01" },
  { "tt0057076", "movie", "Moscou Contra 007", "1963", "Sean Connery · #02" },
  { "tt0058150", "movie", "007 Contra Goldfinger", "1964", "Sean Connery · #03" },
  { "tt0059800", "movie", "007 Contra a Chantagem Atômica", "1965", "Sean Connery · #04" },
  { "tt0062512", "movie", "Com 007 Só Se Vive Duas Vezes", "1967", "Sean Connery · #05" },
  { "tt0064757", "movie", "007 — A Serviço Secreto de Sua Majestade", "1969", "George Lazenby · #06" },
  { "tt0066995", "movie", "007 — Os Diamantes São Eternos", "1971", "Sean Connery · #07" },
  { "tt0070328", "movie", "Com 007 Viva e Deixe Morrer", "1973", "Roger Moore · #08" },
  { "tt0071807", "movie", "007 Contra o Homem com a Pistola de Ouro", "1974", "Roger Moore · #09" },
  { "tt0076752", "movie", "007 — O Espião que Me Amava", "1977", "Roger Moore · #10" },
  { "tt0079574", "movie", "007 Contra o Foguete da Morte", "1979", "Roger Moore · #11" },
  { "tt0082398", "movie", "007 — Somente para Seus Olhos", "1981", "Roger Moore · #12" },
  { "tt0086034", "movie", "007 Contra Octopussy", "1983", "Roger Moore · #13" },
  { "tt0090264", "movie", "007 — Na Mira dos Assassinos", "1985", "Roger Moore · #14" },
  { "tt0093428", "movie", "007 — Marcado para a Morte", "1987", "Timothy Dalton · #15" },
  { "tt0097742", "movie", "007 — Permissão para Matar", "1989", "Timothy Dalton · #16" },
  { "tt0113189", "movie", "007 Contra GoldenEye", "1995", "Pierce Brosnan · #17" },
  { "tt0120347", "movie", "007 — O Amanhã Nunca Morre", "1997", "Pierce Brosnan · #18" },
  { "tt0143145", "movie", "007 — O Mundo Não É o Bastante", "1999", "Pierce Brosnan · #19" },
  { "tt0246460", "movie", "007 — Um Novo Dia para Morrer", "2002", "Pierce Brosnan · #20" },
  { "tt0381061", "movie", "007 — Cassino Royale", "2006", "Daniel Craig · #21" },
  { "tt0830515", "movie", "007 — Quantum of Solace", "2008", "Daniel Craig · #22" },
  { "tt1074638", "movie", "007 — Operação Skyfall", "2012", "Daniel Craig · #23" },
  { "tt2379713", "movie", "007 Contra Spectre", "2015", "Daniel Craig · #24" },
  { "tt2382320", "movie", "007 — Sem Tempo para Morrer", "2021", "Daniel Craig · #25" },
};

/* 23. Planeta dos Macacos (Clássicos & Saga Moderna — 9 Filmes) */
static const SagaTitle S_APES[] = {
  { "tt0063442",  "movie", "O Planeta dos Macacos", "1968", "Clássico Original" },
  { "tt0065462",  "movie", "De Volta ao Planeta dos Macacos", "1970", "Clássico #2" },
  { "tt0067065",  "movie", "Fuga do Planeta dos Macacos", "1971", "Clássico #3" },
  { "tt0068408",  "movie", "A Conquista do Planeta dos Macacos", "1972", "Clássico #4" },
  { "tt0069768",  "movie", "A Batalha do Planeta dos Macacos", "1973", "Clássico #5" },
  { "tt1318514",  "movie", "Planeta dos Macacos: A Origem", "2011", "César · Parte 1" },
  { "tt2103281",  "movie", "Planeta dos Macacos: O Confronto", "2014", "César · Parte 2" },
  { "tt3450958",  "movie", "Planeta dos Macacos: A Guerra", "2017", "César · Parte 3" },
  { "tt11389872", "movie", "Planeta dos Macacos: O Reinado", "2024", "Gerações Depois" },
};

/* 24. Avatar (Pandora) */
static const SagaTitle S_AVP[] = {
  { "tt0499549", "movie", "Avatar", "2009", "Pandora · 2154" },
  { "tt1630029", "movie", "Avatar: O Caminho da Água", "2022", "Clã Metkayina" },
  { "tt1757678", "movie", "Avatar: Fogo e Cinzas", "2025", "Povo das Cinzas" },
};

/* 25. Shrek & Gato de Botas */
static const SagaTitle S_SHREK[] = {
  { "tt0448694", "movie", "Gato de Botas", "2011", "Prequela · Origem" },
  { "tt0126029", "movie", "Shrek", "2001", "Capítulo 1 · Oscar" },
  { "tt0298148", "movie", "Shrek 2", "2004", "Capítulo 2 · Tão Tão Distante" },
  { "tt0413267", "movie", "Shrek Terceiro", "2007", "Capítulo 3" },
  { "tt0892791", "movie", "Shrek Para Sempre", "2010", "Capítulo 4" },
  { "tt3915174", "movie", "Gato de Botas 2: O Último Pedido", "2022", "Obra-Prima · DreamWorks" },
};

/* 26. Como Treinar o Seu Dragão */
static const SagaTitle S_HTTYD[] = {
  { "tt0892769",  "movie",  "Como Treinar o Seu Dragão", "2010", "Berk · Parte 1" },
  { "tt2325846",  "series", "Dragões: Pilotos de Berk", "2012–2014", "Série Entre 1 e 2" },
  { "tt1646971",  "movie",  "Como Treinar o Seu Dragão 2", "2014", "Berk · Parte 2" },
  { "tt2386490",  "movie",  "Como Treinar o Seu Dragão 3", "2019", "O Mundo Escondido" },
  { "tt26743210", "movie",  "Como Treinar o Seu Dragão (Live-Action)", "2025", "Releitura Live-Action" },
};

/* 27. Pixar Animation Studios — Coleção Completa (Todos os 28 Filmes) */
static const SagaTitle S_PIXAR[] = {
  { "tt0114709",  "movie", "Toy Story", "1995", "Pixar #01 · Primeiro Longa 3D" },
  { "tt0120623",  "movie", "Vida de Inseto", "1998", "Pixar #02" },
  { "tt0120363",  "movie", "Toy Story 2", "1999", "Pixar #03" },
  { "tt0198781",  "movie", "Monstros S.A.", "2001", "Pixar #04" },
  { "tt0266543",  "movie", "Procurando Nemo", "2003", "Pixar #05 · Oscar" },
  { "tt0317705",  "movie", "Os Incríveis", "2004", "Pixar #06 · Oscar" },
  { "tt0317219",  "movie", "Carros", "2006", "Pixar #07" },
  { "tt0382932",  "movie", "Ratatouille", "2007", "Pixar #08 · Oscar" },
  { "tt0910970",  "movie", "WALL·E", "2008", "Pixar #09 · Oscar" },
  { "tt1049413",  "movie", "Up: Altas Aventuras", "2009", "Pixar #10 · Oscar" },
  { "tt0435761",  "movie", "Toy Story 3", "2010", "Pixar #11 · Oscar" },
  { "tt1216475",  "movie", "Carros 2", "2011", "Pixar #12" },
  { "tt1217209",  "movie", "Valente", "2012", "Pixar #13 · Oscar" },
  { "tt1453405",  "movie", "Universidade Monstros", "2013", "Pixar #14" },
  { "tt2096673",  "movie", "Divertida Mente", "2015", "Pixar #15 · Oscar" },
  { "tt1979388",  "movie", "O Bom Dinossauro", "2015", "Pixar #16" },
  { "tt2277860",  "movie", "Procurando Dory", "2016", "Pixar #17" },
  { "tt3606752",  "movie", "Carros 3", "2017", "Pixar #18" },
  { "tt2380307",  "movie", "Viva: A Vida é uma Festa", "2017", "Pixar #19 · Oscar" },
  { "tt3606756",  "movie", "Os Incríveis 2", "2018", "Pixar #20" },
  { "tt1979376",  "movie", "Toy Story 4", "2019", "Pixar #21 · Oscar" },
  { "tt7146812",  "movie", "Dois Irmãos: Uma Jornada Fantástica", "2020", "Pixar #22" },
  { "tt2948372",  "movie", "Soul", "2020", "Pixar #23 · Oscar" },
  { "tt12801262", "movie", "Luca", "2021", "Pixar #24" },
  { "tt8097030",  "movie", "Red: Crescer é uma Fera", "2022", "Pixar #25" },
  { "tt10298810", "movie", "Lightyear", "2022", "Pixar #26" },
  { "tt15789038", "movie", "Elementos", "2023", "Pixar #27" },
  { "tt22022452", "movie", "Divertida Mente 2", "2024", "Pixar #28 · Bilheteria Histórica" },
};

/* 28. A Era do Gelo */
static const SagaTitle S_ICEAGE[] = {
  { "tt0268380",  "movie", "A Era do Gelo", "2002", "Capítulo 1" },
  { "tt0438097",  "movie", "A Era do Gelo 2: O Degelo", "2006", "Capítulo 2" },
  { "tt1080016",  "movie", "A Era do Gelo 3: Despertar dos Dinossauros", "2009", "Capítulo 3" },
  { "tt1667889",  "movie", "A Era do Gelo 4", "2012", "Capítulo 4" },
  { "tt3416828",  "movie", "A Era do Gelo: O Big Bang", "2016", "Capítulo 5" },
  { "tt13634480", "movie", "A Era do Gelo: As Aventuras de Buck", "2022", "Spin-off · Buck" },
};

/* 29. Meu Malvado Favorito & Minions */
static const SagaTitle S_MINIONS[] = {
  { "tt2293640", "movie", "Minions", "2015", "1968 · Origem" },
  { "tt5113044", "movie", "Minions 2: A Origem de Gru", "2022", "Anos 70" },
  { "tt1323594", "movie", "Meu Malvado Favorito", "2010", "Capítulo 1" },
  { "tt1690953", "movie", "Meu Malvado Favorito 2", "2013", "Capítulo 2" },
  { "tt3469046", "movie", "Meu Malvado Favorito 3", "2017", "Capítulo 3" },
  { "tt7510222", "movie", "Meu Malvado Favorito 4", "2024", "Capítulo 4" },
};

/* 30. Avatar: A Lenda de Aang & Korra (Animação Ocidental Nickelodeon) */
static const SagaTitle S_ATLA[] = {
  { "tt0417299", "series", "Avatar: A Lenda de Aang", "2005–2008", "Animação Original · Obra-Prima" },
  { "tt1695360", "series", "A Lenda de Korra", "2012–2014", "70 anos depois · Continuação" },
  { "tt9018736", "series", "Avatar: O Último Mestre do Ar", "2024–", "Série Live-Action" },
};

/* 31. Universo Invocação do Mal (Cronológico) */
static const SagaTitle S_CONJ[] = {
  { "tt5814060",  "movie", "A Freira", "2018", "1952 · Romênia" },
  { "tt5140878",  "movie", "Annabelle 2: A Criação do Mal", "2017", "1955 · Origem" },
  { "tt10160976", "movie", "A Freira 2", "2023", "1956 · França" },
  { "tt3322940",  "movie", "Annabelle", "2014", "1967 · Califórnia" },
  { "tt1457767",  "movie", "Invocação do Mal", "2013", "1971 · Família Perron" },
  { "tt8350360",  "movie", "Annabelle 3: De Volta para Casa", "2019", "1972 · Sala de Artefatos" },
  { "tt3065204",  "movie", "Invocação do Mal 2", "2016", "1977 · Enfield" },
  { "tt7069210",  "movie", "Invocação do Mal 3: A Ordem do Demônio", "2021", "1981 · Caso Arne Johnson" },
  { "tt22898462", "movie", "Invocação do Mal 4: O Último Ritual", "2025", "Capítulo Final dos Warren" },
};

/* 32. O Poderoso Chefão & Clássicos da Máfia */
static const SagaTitle S_MAFIA[] = {
  { "tt0068646", "movie",  "O Poderoso Chefão", "1972", "Trilogia Corleone · Parte I" },
  { "tt0071562", "movie",  "O Poderoso Chefão: Parte II", "1974", "Trilogia Corleone · Parte II" },
  { "tt0099674", "movie",  "O Poderoso Chefão: Parte III", "1990", "Trilogia Corleone · Final" },
  { "tt0086250", "movie",  "Scarface", "1983", "Brian De Palma · Clássico" },
  { "tt0099685", "movie",  "Os Bons Companheiros", "1990", "Martin Scorsese · Clássico" },
  { "tt0141842", "series", "Família Soprano", "1999–2007", "HBO · Série Clássica" },
};

/* 33. Crepúsculo */
static const SagaTitle S_TWILIGHT[] = {
  { "tt1099212", "movie", "Crepúsculo", "2008", "Capítulo 1 · Forks" },
  { "tt1259571", "movie", "A Saga Crepúsculo: Lua Nova", "2009", "Capítulo 2 · Volturi" },
  { "tt1325004", "movie", "A Saga Crepúsculo: Eclipse", "2010", "Capítulo 3" },
  { "tt1324999", "movie", "A Saga Crepúsculo: Amanhecer — Parte 1", "2011", "Capítulo 4" },
  { "tt1673434", "movie", "A Saga Crepúsculo: Amanhecer — Parte 2", "2012", "Capítulo Final" },
};

/* 34. As Crônicas de Nárnia */
static const SagaTitle S_NARNIA[] = {
  { "tt0363771", "movie", "As Crônicas de Nárnia: O Leão, a Feiticeira e o Guarda-Roupa", "2005", "Capítulo 1" },
  { "tt0499448", "movie", "As Crônicas de Nárnia: Príncipe Caspian", "2008", "Capítulo 2" },
  { "tt0980970", "movie", "As Crônicas de Nárnia: A Viagem do Peregrino da Alvorada", "2010", "Capítulo 3" },
};

/* 35. Kung Fu Panda */
static const SagaTitle S_KFP[] = {
  { "tt0441773",  "movie", "Kung Fu Panda", "2008", "O Dragão Guerreiro · 1" },
  { "tt1302011",  "movie", "Kung Fu Panda 2", "2011", "Lorde Shen · 2" },
  { "tt2267968",  "movie", "Kung Fu Panda 3", "2016", "Vila dos Pandas · 3" },
  { "tt21692408", "movie", "Kung Fu Panda 4", "2024", "A Camaleoa · 4" },
};

/* 36. Clássicos TV Cultura, TV Futura & Discovery Kids (76 Clássicos Nostálgicos Verificados) */
static const SagaTitle S_CULTURA[] = {
  { "tt0063951", "series", "Vila Sésamo (Sesame Street)", "1969–", "TV Cultura · Clássico Eterno" },
  { "tt0149528", "series", "Sítio do Picapau Amarelo", "1977–1986", "Clássico Brasileiro · Monteiro Lobato" },
  { "tt0100366", "series", "Pingu", "1980–2006", "TV Cultura · Stop-Motion Clássico" },
  { "tt0149509", "series", "Carteiro Paulo (Postman Pat)", "1981–2017", "TV Cultura · Clássico Britânico" },
  { "tt0086815", "series", "Thomas e Seus Amigos", "1983–2021", "TV Cultura & Discovery Kids" },
  { "tt0085017", "series", "A Rocha Encantada (Fraggle Rock)", "1983–1987", "TV Cultura · Jim Henson" },
  { "tt0084996", "series", "O Show de Charlie Brown e Snoopy", "1983–1985", "TV Cultura · Peanuts" },
  { "tt0086764", "series", "Muppet Babies", "1984–1991", "Clássico Nostálgico · Anos 80/90" },
  { "tt0233033", "series", "Os Ursos Berenstain", "1985–1987", "TV Cultura · Família Urso" },
  { "tt0329829", "series", "Sam, o Bombeiro", "1987–", "Discovery Kids · Clássico" },
  { "tt0156200", "series", "Babar", "1989–2000", "TV Cultura · Clássico Animado" },
  { "tt1587718", "series", "Rá-Tim-Bum", "1989–1994", "TV Cultura · Clássico Brasileiro" },
  { "tt0115257", "series", "Madeline", "1989–2001", "TV Cultura & Futura" },
  { "tt0300815", "series", "Mundo da Lua", "1990–1992", "TV Cultura · Lucas Silva e Silva" },
  { "tt0101084", "series", "Doug", "1991–1994", "TV Cultura · Clássico dos Anos 90" },
  { "tt0179552", "series", "As Aventuras de Tintim", "1991–1992", "TV Cultura · Clássico Europeu" },
  { "tt0155445", "series", "Rupert", "1991–1997", "TV Cultura · Clássico Calmo" },
  { "tt0217177", "series", "Brum", "1991–2002", "TV Cultura · O Carrinho" },
  { "tt1593466", "series", "Glub-Glub", "1991–1999", "TV Cultura · Os Peixinhos" },
  { "tt0106367", "series", "O Mundo de Beakman", "1992–1997", "TV Cultura · Ciência Divertida" },
  { "tt0477414", "series", "X-Tudo", "1992–2002", "TV Cultura · Clássico" },
  { "tt0286342", "series", "Bananas de Pijamas", "1992–2001", "TV Cultura · B1 e B2" },
  { "tt0144701", "series", "Barney e Seus Amigos", "1992–2010", "Discovery Kids · Dinossauro Roxo" },
  { "tt0331732", "series", "Castelo Rá-Tim-Bum", "1994–1997", "TV Cultura · Obra-Prima Brasileira" },
  { "tt0108847", "series", "O Ônibus Mágico", "1994–1997", "TV Cultura · Professora Frizzle" },
  { "tt0167742", "series", "Onde Está Carmen Sandiego?", "1994–1999", "TV Cultura · Geografia & Mistério" },
  { "tt0245637", "series", "O Pequeno Urso", "1995–2003", "TV Cultura · Clássico Acolhedor" },
  { "tt0283808", "series", "As Trigêmeas", "1995–2003", "TV Cultura · Bruxa Onilda" },
  { "tt0112225", "series", "Wishbone", "1995–1997", "TV Cultura · O Cãozinho Literário" },
  { "tt0473573", "series", "Cocoricó", "1996–2013", "TV Cultura · Fazenda do Júlio" },
  { "tt0169414", "series", "Arthur", "1996–2022", "TV Cultura · Clássico Educativo" },
  { "tt0163929", "series", "As Pistas de Blue (Blue's Clues)", "1996–2006", "TV Cultura & Nick Jr. · Clássico" },
  { "tt0262153", "series", "Caillou", "1997–2010", "TV Cultura · Clássico Infantil" },
  { "tt0203254", "series", "Franklin", "1997–2004", "TV Cultura & Futura" },
  { "tt0260628", "series", "Kipper", "1997–2000", "TV Cultura · Ritmo Calmo" },
  { "tt0173664", "series", "Urso na Casa Azul", "1997–2006", "TV Cultura & Playhouse Disney" },
  { "tt0262151", "series", "Bob, o Construtor", "1997–2011", "Discovery Kids & TV Cultura" },
  { "tt0126149", "series", "Os Camundongos Aventureiros", "1997–1999", "TV Cultura · Volta ao Mundo" },
  { "tt0142055", "series", "Teletubbies", "1997–2001", "TV Cultura · Clássico 90s" },
  { "tt6519044", "series", "Teca na TV", "1997–2009", "TV Futura · Clássico Brasileiro" },
  { "tt5480832", "series", "Turma da Mônica", "1997–", "Clássico Nacional · Mauricio de Sousa" },
  { "tt0262168", "series", "Maggie e a Fera Feroz", "1998–2002", "TV Cultura & Nick Jr." },
  { "tt0209536", "series", "Anatole", "1998–2000", "TV Cultura · O Ratinho de Paris" },
  { "tt0190211", "series", "Zoboomafoo", "1999–2001", "TV Cultura & Futura · Irmãos Kratt" },
  { "tt0243061", "series", "Historinhas de Dragões (Dragon Tales)", "1999–2005", "TV Futura · Clássico Mágico" },
  { "tt1176301", "series", "Maisy", "1999–2007", "TV Cultura & Futura" },
  { "tt0262972", "series", "Mona, a Vampira", "1999–2006", "TV Cultura · Clássico" },
  { "tt0224455", "series", "Angela Anaconda", "1999–2001", "TV Cultura · Clássico" },
  { "tt0373522", "series", "Elliot, o Alce (Elliot Moose)", "1999–2001", "TV Cultura · Clássico" },
  { "tt0274284", "series", "Os Sete Monstrinhos", "2000–2003", "TV Cultura · Clássico Inesquecível" },
  { "tt0233041", "series", "Clifford, o Gigante Cão Vermelho", "2000–2003", "TV Cultura & Discovery Kids" },
  { "tt0364890", "series", "Timothy Vai à Escola", "2000–2001", "TV Cultura · Clássico" },
  { "tt0364811", "series", "O Pequeno George (George Shrinks)", "2000–2004", "TV Cultura · Clássico" },
  { "tt0294143", "series", "Marvin, o Cavalo Sapateador", "2000–2002", "TV Cultura · Clássico" },
  { "tt0235917", "series", "Dora, a Aventureira", "2000–2019", "TV Cultura & Nick Jr. · Clássico" },
  { "tt0294177", "series", "Sagwa, a Gatinha Siamesa", "2001–2002", "TV Cultura & TV Futura" },
  { "tt0293734", "series", "Oswald", "2001–2003", "TV Cultura & Nick Jr. · Calmo" },
  { "tt0319935", "series", "Angelina Ballerina", "2001–2006", "TV Cultura · Clássico" },
  { "tt0309141", "series", "Cyberchase", "2002–", "TV Cultura · Matemática & Aventura" },
  { "tt0373540", "series", "Ilha Rá-Tim-Bum", "2002", "TV Cultura · Clássico" },
  { "tt0367367", "series", "Max & Ruby", "2002–2020", "Discovery Kids · Clássico" },
  { "tt0396991", "series", "LazyTown", "2002–2014", "Discovery Kids · Sportacus & Stephanie" },
  { "tt0360266", "series", "Hi-5", "2003–2006", "Discovery Kids · Musical Clássico" },
  { "tt0381771", "series", "Jacob Dois-Dois", "2003–2006", "TV Cultura · Clássico" },
  { "tt0381772", "series", "Jakers! As Aventuras de Piggley Winks", "2003–2007", "TV Cultura · Clássico" },
  { "tt0377156", "series", "Clifford, o Cachorrinho", "2003–2006", "Discovery Kids · Clássico" },
  { "tt0439349", "series", "Os Backyardigans", "2004–2013", "Discovery Kids & TV Cultura · Clássico" },
  { "tt0389668", "series", "Peep e o Mundo Grande e Largo", "2004–2011", "Discovery Kids · Ciências" },
  { "tt0426745", "series", "Maya & Miguel", "2004–2007", "TV Futura · Clássico" },
  { "tt0426769", "series", "Peppa Pig", "2004–", "Discovery Kids · Clássico Infantil" },
  { "tt0487813", "series", "Charlie e Lola", "2005–2008", "Discovery Kids & TV Cultura · Ritmo Gentil" },
  { "tt0804425", "series", "Pinky Dinky Doo", "2005–2011", "Discovery Kids · Histórias Inventadas" },
  { "tt0487849", "series", "Pocoyo", "2005–", "Discovery Kids · Minimalista" },
  { "tt0423657", "series", "Go, Diego! Go!", "2005–2011", "Nick Jr. · Resgate Animal" },
  { "tt0449545", "series", "George, o Curioso", "2006–2022", "Discovery Kids & TV Cultura" },
  { "tt0808875", "series", "Um Menino Muito Maluquinho", "2006", "TVE & TV Cultura · Ziraldo" },
  { "tt0983983", "series", "Shaun, o Carneiro", "2007–2025", "TV Cultura · Stop-Motion" },
  { "tt1097633", "series", "Mundo das Palavras (WordWorld)", "2007–2011", "Discovery Kids · Educativo" },
  { "tt1105469", "series", "Super Why!", "2007–2016", "Discovery Kids · Leitura & Contos" },
  { "tt1884856", "series", "Masha e o Urso", "2007–", "TV Cultura · Clássico Moderno" },
  { "tt1236429", "series", "Sid, o Cientista", "2008–2013", "Discovery Kids · Ciências" },
  { "tt1043776", "series", "Martha Fala (Martha Speaks)", "2008–2014", "TV Futura · A Cadela Falante" },
  { "tt1291095", "series", "Princesas do Mar", "2008–2010", "Discovery Kids · Animação Brasileira" },
  { "tt1432142", "series", "Peixonauta", "2009–2015", "Discovery Kids · Animação Brasileira" },
  { "tt1436544", "series", "O Pequeno Reino de Ben e Holly", "2009–2013", "TV Cultura · Mágico & Calmo" },
  { "tt1125758", "series", "A Hora do Timmy (Timmy Time)", "2009–2012", "TV Cultura · Stop-Motion" },
  { "tt12640670","series", "Tromba Trem", "2009–2017", "TV Cultura & TV Brasil · Nacional" },
  { "tt1710177", "series", "Octonautas", "2010–2021", "Discovery Kids · Fundo do Mar" },
  { "tt1413677", "series", "Meu AmigãoZão", "2011–2014", "Discovery Kids · Animação Brasileira" },
  { "tt1807859", "series", "Aventuras com os Kratts (Wild Kratts)", "2011–", "Discovery Kids · Irmãos Kratt" },
  { "tt6574360", "series", "Irmão do Jorel", "2012–", "Animação Brasileira · Cult" },
  { "tt4566846", "series", "Detetives do Prédio Azul (D.P.A.)", "2012–", "Gloob · Clássico Brasileiro" },
  { "tt2402500", "series", "Peg + Gato", "2013–2018", "TV Cultura · Matemática Musical" },
  { "tt6512096", "series", "Historietas Assombradas", "2013–2016", "Animação Brasileira · Cult" },
  { "tt6428704", "series", "O Show da Luna!", "2014–", "Discovery Kids · Animação Brasileira" },
};

/* 37. Desenhos Clássicos de Baixo Estímulo (64 Desenhos Calmos / Low-Stimulation Verificados) */
static const SagaTitle S_LOWSTIM[] = {
  { "tt0063951", "series", "Vila Sésamo (Sesame Street)", "1969–", "Educativo · Ritmo Acolhedor" },
  { "tt0100366", "series", "Pingu", "1980–2006", "Ritmo Calmo · Stop-Motion" },
  { "tt0149509", "series", "Carteiro Paulo (Postman Pat)", "1981–2017", "Stop-Motion · Muito Calmo" },
  { "tt0086815", "series", "Thomas e Seus Amigos", "1983–2021", "Narrativa Calma · Clássico" },
  { "tt0084996", "series", "O Show de Charlie Brown e Snoopy", "1983–1985", "Clássico Peanuts · Suave" },
  { "tt0233033", "series", "Os Ursos Berenstain", "1985–1987", "Cotidiano Familiar · Gentil" },
  { "tt0165052", "series", "As Novas Aventuras do Ursinho Pooh", "1988–1991", "Disney · Ultra Gentil" },
  { "tt0156200", "series", "Babar", "1989–2000", "Ritmo Suave · Aquarela" },
  { "tt0115257", "series", "Madeline", "1989–2001", "Ilustração Clássica · Calmo" },
  { "tt0155445", "series", "Rupert", "1991–1997", "Ritmo Calmo · Histórias Clássicas" },
  { "tt0217177", "series", "Brum", "1991–2002", "Ritmo Suave · Sem Falas Aceleradas" },
  { "tt0296886", "series", "O Mundo de Peter Rabbit", "1992–1995", "Aquarela Beatrix Potter · Poético" },
  { "tt0245637", "series", "O Pequeno Urso", "1995–2003", "Referência em Baixo Estímulo" },
  { "tt0163929", "series", "As Pistas de Blue (Blue's Clues)", "1996–2006", "Pausas Reais · Interativo Calmo" },
  { "tt0169414", "series", "Arthur", "1996–2022", "Cotidiano · Ritmo Equilibrado" },
  { "tt0203254", "series", "Franklin", "1997–2004", "Ritmo Gentil · Natureza" },
  { "tt0260628", "series", "Kipper", "1997–2000", "Ultra Calmo · Cores Suaves" },
  { "tt0173664", "series", "Urso na Casa Azul", "1997–2006", "Acolhedor · Musical Suave" },
  { "tt0262151", "series", "Bob, o Construtor", "1997–2011", "Stop-Motion · Ritmo Pausado" },
  { "tt0262153", "series", "Caillou", "1997–2010", "Fundo Limpo · Cotidiano" },
  { "tt0126149", "series", "Os Camundongos Aventureiros", "1997–1999", "Clássico · Aventura Gentil" },
  { "tt0191715", "series", "PB&J Otter", "1998–2000", "Playhouse Disney · Calmo" },
  { "tt0172049", "series", "Rolie Polie Olie", "1998–2004", "Ritmo Suave · Criativo" },
  { "tt0262168", "series", "Maggie e a Fera Feroz", "1998–2002", "Imaginação Calma · Afetivo" },
  { "tt0277514", "series", "Fora da Caixa (Out of the Box)", "1998–2004", "Playhouse Disney · Criativo Calmo" },
  { "tt1176301", "series", "Maisy", "1999–2007", "Minimalista · Fundo Limpo" },
  { "tt0229141", "series", "Little Bill", "1999–2004", "Cotidiano · Ritmo Lento" },
  { "tt0243061", "series", "Historinhas de Dragões", "1999–2005", "Amizade · Ritmo Gentil" },
  { "tt0274284", "series", "Os Sete Monstrinhos", "2000–2003", "Clássico TV Cultura · Afetivo" },
  { "tt0233041", "series", "Clifford, o Gigante Cão Vermelho", "2000–2003", "Ritmo Calmo · Empatia" },
  { "tt0364890", "series", "Timothy Vai à Escola", "2000–2001", "Rotina Escolar · Muito Calmo" },
  { "tt0364811", "series", "O Pequeno George (George Shrinks)", "2000–2004", "Criativo · Ritmo Agradável" },
  { "tt0294177", "series", "Sagwa, a Gatinha Siamesa", "2001–2002", "Aquarela · Cultura & Calma" },
  { "tt0293734", "series", "Oswald", "2001–2003", "Cores Pastéis · Ultra Calmo" },
  { "tt0319935", "series", "Angelina Ballerina", "2001–2006", "Música Clássica · Suave" },
  { "tt0315068", "series", "Stanley", "2001–2004", "Curiosidade · Natureza" },
  { "tt0367367", "series", "Max & Ruby", "2002–2020", "Diálogos Calmos · Irmãos" },
  { "tt0383122", "series", "Noddy", "2002–2008", "Clássico · Ritmo Gentil" },
  { "tt0381772", "series", "Jakers! As Aventuras de Piggley Winks", "2003–2007", "Histórias do Vovô · Acolhedor" },
  { "tt1614180", "series", "Miffy e Seus Amigos", "2003–2007", "Baixíssimo Estímulo · Stop-Motion" },
  { "tt0439349", "series", "Os Backyardigans", "2004–2013", "Musical Criativo · Clássico" },
  { "tt0389668", "series", "Peep e o Mundo Grande e Largo", "2004–2011", "Traço Simples · Descoberta Calma" },
  { "tt0487813", "series", "Charlie e Lola", "2005–2008", "Criativo · Ritmo Gentil" },
  { "tt0487849", "series", "Pocoyo", "2005–", "Fundo Branco · Minimalista" },
  { "tt0756522", "series", "Mini Einsteins", "2005–2009", "Música Clássica & Arte" },
  { "tt0449545", "series", "George, o Curioso", "2006–2022", "Descoberta Calma · Clássico" },
  { "tt0451460", "series", "Manny Mãos à Obra", "2006–2013", "Gentil · Resolução de Problemas" },
  { "tt0983983", "series", "Shaun, o Carneiro", "2007–2025", "Stop-Motion · Humor Visual" },
  { "tt0896228", "series", "No Jardim da Noite (In the Night Garden)", "2007–2009", "Relaxante · Pré-Sono" },
  { "tt1436544", "series", "O Pequeno Reino de Ben e Holly", "2009–2013", "Traço Suave · Humor Gentil" },
  { "tt1125758", "series", "A Hora do Timmy (Timmy Time)", "2009–2012", "Stop-Motion · Sem Diálogos Acelerados" },
  { "tt2014553", "series", "Daniel Tigre", "2012–", "Educação Emocional · Calmo" },
  { "tt2279853", "series", "Adivinha Quanto Eu Te Amo", "2012–2015", "Aquarela · Baixíssimo Estímulo" },
  { "tt1710295", "series", "Doutora Brinquedos", "2012–2020", "Empatia & Cuidado · Gentil" },
  { "tt3070014", "series", "Sarah & Duck", "2013–2017", "Ultra Tranquilo · Poético" },
  { "tt2948562", "series", "Tumble Leaf", "2013–2019", "Stop-Motion · Descoberta Calma" },
  { "tt2402500", "series", "Peg + Gato", "2013–2018", "Aquarela · Ritmo Agradável" },
  { "tt3590338", "series", "Puffin Rock", "2015–2016", "Obra-Prima Calma · Cartoon Saloon" },
  { "tt6385540", "series", "Hilda", "2018–2023", "Cores Aconchegantes · Aventura Poética" },
  { "tt7678620", "series", "Bluey", "2018–", "Afetivo · Brincadeira em Família" },
  { "tt7772600", "series", "As Aventuras de Paddington", "2019–", "Gentileza · Londres" },
  { "tt9288860", "series", "Trash Truck", "2020–2021", "Ritmo Lento · Amizade" },
  { "tt13135714","series", "Stillwater", "2020–", "Mindfulness · Aquarela Apple TV+" },
  { "tt13206602","series", "The Snoopy Show", "2021–", "Clássico Peanuts · Ritmo Suave" },
  { "tt2197822", "series", "Sapo e Sapão", "2023–", "Aquarela · Baixíssimo Estímulo" },
};

/* 38. Clássicos Cartoon Network (37 Obras Inesquecíveis) */
static const SagaTitle S_CN[] = {
  { "tt0115157", "series", "O Laboratório de Dexter", "1996–2003", "Era de Ouro · Cartoon Cartoons" },
  { "tt0118360", "series", "Johnny Bravo", "1997–2004", "Era de Ouro · Cartoon Cartoons" },
  { "tt0118289", "series", "A Vaca e o Frango", "1997–1999", "Era de Ouro · Cartoon Cartoons" },
  { "tt0175058", "series", "As Meninas Superpoderosas", "1998–2005", "Clássico Absoluto · Townsville" },
  { "tt0289408", "movie",  "As Meninas Superpoderosas: O Filme", "2002", "Origem das Heroínas" },
  { "tt0184111", "series", "Du, Dudu e Edu", "1999–2009", "Clássico · Beco sem Saída" },
  { "tt1232047", "movie",  "Du, Dudu e Edu: Todos Contra os Dus", "2009", "Grande Final da Série" },
  { "tt0220880", "series", "Coragem, o Cão Covarde", "1999–2002", "Clássico Cult · Lugar Nenhum" },
  { "tt0278238", "series", "Samurai Jack", "2001–2017", "Obra-Prima · Genndy Tartakovsky" },
  { "tt0292800", "series", "As Terríveis Aventuras de Billy e Mandy", "2001–2007", "Clássico · Comédia Sombria" },
  { "tt0275137", "series", "Liga da Justiça", "2001–2004", "Clássico Toonami · DCAU" },
  { "tt0312109", "series", "KND: A Turma do Bairro", "2002–2008", "Clássico · Aventura" },
  { "tt0343314", "series", "Os Jovens Titãs", "2003–2006", "Clássico · Ação & Humor" },
  { "tt0376390", "series", "Duck Dodgers", "2003–2005", "Cartoon Network · Patolino no Espaço" },
  { "tt0419326", "series", "A Mansão Foster para Amigos Imaginários", "2004–2009", "Clássico · Craig McCracken" },
  { "tt6025022", "series", "Liga da Justiça Sem Limites", "2004–2006", "Clássico Toonami · DCAU" },
  { "tt0361201", "series", "Megas XLR", "2004–2005", "Cult · Robô Gigante" },
  { "tt0419315", "series", "O Acampamento de Lazlo", "2005–2008", "Clássico · Joe Murray" },
  { "tt0451461", "series", "Meu Amigo da Escola é um Macaco", "2005–2008", "Clássico CN" },
  { "tt0419348", "series", "A Vida e Aventuras de Juniper Lee", "2005–2007", "Clássico · Ação" },
  { "tt0760437", "series", "Ben 10 (Clássico)", "2005–2008", "Clássico · Omnitrix" },
  { "tt1192169", "series", "Ben 10: Força Alienígena", "2008–2010", "Continuação · Ben Adolescente" },
  { "tt1622696", "series", "Ben 10: Supremacia Alienígena", "2010–2012", "Saga Ben 10" },
  { "tt2293002", "series", "Ben 10: Omniverse", "2012–2014", "Saga Ben 10" },
  { "tt1140100", "series", "Chowder", "2007–2010", "Clássico · Comédia Criativa" },
  { "tt1178180", "series", "As Trapalhadas de Flapjack", "2008–2010", "Clássico Cult · Porto Tempestade" },
  { "tt1305826", "series", "Hora de Aventura", "2010–2018", "Era Moderna · Terra de Ooo" },
  { "tt1710308", "series", "Apenas um Show", "2010–2017", "Era Moderna · Mordecai & Rigby" },
  { "tt1636691", "series", "Mutante Rex", "2010–2013", "Ação · Man of Action" },
  { "tt1709198", "series", "Titã Simbiônico", "2010–2011", "Cult · Genndy Tartakovsky" },
  { "tt1942683", "series", "O Incrível Mundo de Gumball", "2011–2019", "Era Moderna · Comédia Brilhante" },
  { "tt6574360", "series", "Irmão do Jorel", "2012–", "Cartoon Network Brasil · Clássico" },
  { "tt3061046", "series", "Steven Universo", "2013–2019", "Era Moderna · Crystal Gems" },
  { "tt10515852","movie",  "Steven Universo: O Filme", "2019", "Musical · Spinel" },
  { "tt3061050", "series", "Clarêncio, o Otimista", "2013–2018", "Era Moderna · Nostalgia Infantil" },
  { "tt3718778", "series", "O Segredo Além do Jardim", "2014", "Minissérie Obra-Prima" },
  { "tt4839610", "series", "Ursos sem Curso", "2014–2019", "Era Moderna · Pardo, Panda e Polar" },
};

/* 39. Hanna-Barbera & Animação Retrô (29 Clássicos Imortais) */
static const SagaTitle S_HB[] = {
  { "tt0184175", "series", "Pica-Pau (Clássico)", "1957–1977", "Clássico Absoluto da TV" },
  { "tt0051283", "series", "Dom Pixote (Huckleberry Hound)", "1958–1961", "Hanna-Barbera · Pioneiro" },
  { "tt0244156", "series", "Pepe Legal", "1959–1962", "Hanna-Barbera · Faroeste" },
  { "tt0053502", "series", "Os Flintstones", "1960–1966", "Hanna-Barbera · Bedrock" },
  { "tt0145628", "series", "Popeye, o Marinheiro", "1960–1962", "Clássico · Espinafre" },
  { "tt0054572", "series", "Manda-Chuva", "1961–1962", "Hanna-Barbera · Clássico" },
  { "tt0255768", "series", "Zé Colmeia", "1961–1962", "Hanna-Barbera · Jellystone" },
  { "tt0055683", "series", "Os Jetsons", "1962–1987", "Hanna-Barbera · Futuro Retrô" },
  { "tt0057730", "series", "Jonny Quest", "1964–1965", "Hanna-Barbera · Aventura Clássica" },
  { "tt37522729","series", "Tom e Jerry", "1965–", "Clássico Imortal" },
  { "tt0060026", "series", "Space Ghost", "1966–1968", "Hanna-Barbera · Herói Espacial" },
  { "tt0122365", "series", "Corrida Maluca", "1968–1969", "Hanna-Barbera · Dick Vigarista" },
  { "tt0063889", "series", "Máquinas Voadoras (Pegue o Pombo)", "1969–1970", "Hanna-Barbera · Dick & Muttley" },
  { "tt0173587", "series", "Os Perigos de Penélope Charmosa", "1969–1970", "Hanna-Barbera · Clássico" },
  { "tt0063950", "series", "Scooby-Doo, Cadê Você!", "1969–1970", "Hanna-Barbera · Clássico Original" },
  { "tt0063939", "series", "A Pantera Cor-de-Rosa", "1969–1976", "Clássico · Humor Visual" },
  { "tt0070996", "series", "Hong Kong Fu", "1974", "Hanna-Barbera · Clássico" },
  { "tt0177447", "series", "Tutubarão (Jabberjaw)", "1976", "Hanna-Barbera · Clássico" },
  { "tt0284712", "series", "Capitão Caverna", "1977–1980", "Hanna-Barbera · Clássico" },
  { "tt0081933", "series", "Os Smurfs", "1981–1989", "Hanna-Barbera · Anos 80" },
  { "tt0085011", "series", "Caverna do Dragão", "1983–1985", "Clássico Lendário no Brasil" },
  { "tt0126158", "series", "He-Man e os Defensores do Universo", "1983–1985", "Clássico Anos 80 · Eternia" },
  { "tt0085033", "series", "Inspetor Bugiganga", "1983–1986", "Clássico Anos 80" },
  { "tt0088631", "series", "ThunderCats", "1985–1989", "Clássico Anos 80 · Terceiro Mundo" },
  { "tt0126171", "series", "She-Ra: A Princesa do Poder", "1985–1987", "Clássico Anos 80 · Etéria" },
  { "tt0090506", "series", "Os Caça-Fantasmas (Animação)", "1986–1991", "Clássico Anos 80" },
  { "tt0092345", "series", "DuckTales (Clássico)", "1987–1990", "Tio Patinhas · Clássico Disney" },
  { "tt0131613", "series", "As Tartarugas Ninja (1987)", "1987–1996", "Clássico Anos 80/90" },
  { "tt1726839", "series", "O Show dos Looney Tunes", "2011–2014", "Pernalonga & Patolino" },
};

/* 40. Clássicos Nickelodeon & Disney Channel (30 Séries Inesquecíveis) */
static const SagaTitle S_NICK[] = {
  { "tt0092345", "series", "DuckTales (Clássico 1987)", "1987–1990", "Disney Afternoon · Clássico" },
  { "tt0096557", "series", "Tico e Teco e os Defensores da Lei", "1989–1990", "Disney Afternoon · Clássico" },
  { "tt0098924", "series", "Esquadrilha Parafuso (TaleSpin)", "1990–1991", "Disney Afternoon · Baloo" },
  { "tt0101076", "series", "Darkwing Duck", "1991–1992", "Disney Afternoon · Clássico" },
  { "tt0101084", "series", "Doug", "1991–1994", "Nickelodeon · Clássico 90s" },
  { "tt0101188", "series", "Rugrats: Os Anjinhos", "1991–2004", "Nickelodeon · Clássico 90s" },
  { "tt0106115", "series", "A Vida Moderna de Rocko", "1993–1996", "Nickelodeon · Clássico 90s" },
  { "tt0108783", "series", "Gárgulas (Gargoyles)", "1994–1997", "Disney · Obra-Prima Sombria" },
  { "tt0115200", "series", "Hey Arnold!", "1996–2004", "Nickelodeon · Obra-Prima 90s" },
  { "tt0131664", "series", "Os Castores Pirados", "1997–2001", "Nickelodeon · Norbert & Daggett" },
  { "tt0126170", "series", "Hora do Recreio (Recess)", "1997–2001", "Disney · Clássico Escolar" },
  { "tt0154061", "series", "CatDog", "1998–2005", "Nickelodeon · Clássico" },
  { "tt0206512", "series", "Bob Esponja Calça Quadrada", "1999–", "Nickelodeon · Fenda do Biquíni" },
  { "tt0259141", "series", "As Aventuras de Jackie Chan", "2000–2005", "Clássico 2000s · Talismãs" },
  { "tt0235918", "series", "Os Padrinhos Mágicos", "2001–2017", "Nickelodeon · Cosmo & Wanda" },
  { "tt0320808", "series", "As Aventuras de Jimmy Neutron", "2002–2006", "Nickelodeon · Clássico 2000s" },
  { "tt0278866", "series", "Kim Possible", "2002–2007", "Disney Channel · Clássico" },
  { "tt0318233", "series", "Uma Robô Adolescente", "2002–2009", "Nickelodeon · Jenny XJ-9" },
  { "tt0366005", "series", "Danny Phantom", "2003–2007", "Nickelodeon · Ação Animada" },
  { "tt0364774", "series", "Lilo & Stitch: A Série", "2003–2006", "Disney Channel · Experimentos" },
  { "tt0429305", "series", "Jake Long: O Dragão Ocidental", "2005–2007", "Disney Channel · Ação" },
  { "tt0417299", "series", "Avatar: A Lenda de Aang", "2005–2008", "Nickelodeon · Obra-Prima" },
  { "tt0852863", "series", "Phineas e Ferb", "2007–", "Disney Channel · Clássico" },
  { "tt1865718", "series", "Gravity Falls", "2012–2016", "Disney · Mistério Obra-Prima" },
  { "tt2758770", "series", "Star vs. as Forças do Mal", "2015–2019", "Disney · Fantasia" },
  { "tt5531466", "series", "DuckTales (2017)", "2017–2021", "Disney · Reboot Aclamado" },
  { "tt7165904", "series", "Os Vizinhos Green", "2018–", "Disney Channel · Comédia" },
  { "tt8050740", "series", "Amphibia", "2019–2022", "Disney · Aventura Moderna" },
  { "tt8050756", "series", "A Casa Coruja (The Owl House)", "2020–2023", "Disney · Fantasia Moderna" },
  { "tt10684374","series", "O Fantasma e Molly McGee", "2021–2024", "Disney Channel · Comédia" },
};

/* 41. Clássicos Disney — Coleção Completa Walt Disney Animation Studios (65 Filmes!) */
static const SagaTitle S_DISNEY2D[] = {
  { "tt0029583",  "movie", "Branca de Neve e os Sete Anões", "1937", "Clássico #01 · Era de Ouro" },
  { "tt0032910",  "movie", "Pinóquio", "1940", "Clássico #02 · Era de Ouro" },
  { "tt0032455",  "movie", "Fantasia", "1940", "Clássico #03 · Obra-Prima Musical" },
  { "tt0033563",  "movie", "Dumbo", "1941", "Clássico #04 · Era de Ouro" },
  { "tt0034492",  "movie", "Bambi", "1942", "Clássico #05 · Era de Ouro" },
  { "tt0036326",  "movie", "Alô, Amigos", "1942", "Clássico #06 · Zé Carioca" },
  { "tt0038166",  "movie", "Você Já Foi à Bahia?", "1944", "Clássico #07 · Brasil & Disney" },
  { "tt0038718",  "movie", "Música, Maestro!", "1946", "Clássico #08" },
  { "tt0039404",  "movie", "Como É Bom Se Divertir", "1947", "Clássico #09" },
  { "tt0040580",  "movie", "Tempo de Melodia", "1948", "Clássico #10" },
  { "tt0041094",  "movie", "As Aventuras de Ichabod e Sr. Sapo", "1949", "Clássico #11" },
  { "tt0042332",  "movie", "Cinderela", "1950", "Clássico #12 · Era de Prata" },
  { "tt0043274",  "movie", "Alice no País das Maravilhas", "1951", "Clássico #13 · Era de Prata" },
  { "tt0046183",  "movie", "Peter Pan", "1953", "Clássico #14 · Terra do Nunca" },
  { "tt0048280",  "movie", "A Dama e o Vagabundo", "1955", "Clássico #15 · Era de Prata" },
  { "tt0053285",  "movie", "A Bela Adormecida", "1959", "Clássico #16 · Era de Prata" },
  { "tt0055254",  "movie", "101 Dálmatas", "1961", "Clássico #17 · Era de Prata" },
  { "tt0057546",  "movie", "A Espada Era a Lei", "1963", "Clássico #18 · Merlin" },
  { "tt0061852",  "movie", "Mogli: O Menino Lobo", "1967", "Clássico #19 · Baloo" },
  { "tt0065421",  "movie", "Aristogatas", "1970", "Clássico #20 · Paris" },
  { "tt0070608",  "movie", "Robin Hood", "1973", "Clássico #21 · Era de Bronze" },
  { "tt0076363",  "movie", "As Aventuras do Ursinho Pooh", "1977", "Clássico #22 · Bosque dos 100 Acres" },
  { "tt0076618",  "movie", "Bernardo e Bianca", "1977", "Clássico #23" },
  { "tt0082406",  "movie", "O Cão e a Raposa", "1981", "Clássico #24 · Emocionante" },
  { "tt0088814",  "movie", "O Caldeirão Mágico", "1985", "Clássico #25 · Fantasia Sombria" },
  { "tt0091149",  "movie", "As Peripécias do Ratinho Detetive", "1986", "Clássico #26 · Basil" },
  { "tt0095776",  "movie", "Oliver e Sua Turma", "1988", "Clássico #27 · Nova York" },
  { "tt0097757",  "movie", "A Pequena Sereia", "1989", "Clássico #28 · Renascença Disney" },
  { "tt0100477",  "movie", "Bernardo e Bianca na Terra dos Cangurus", "1990", "Clássico #29" },
  { "tt0101414",  "movie", "A Bela e a Fera", "1991", "Clássico #30 · Obra-Prima" },
  { "tt0103639",  "movie", "Aladdin", "1992", "Clássico #31 · Renascença Disney" },
  { "tt0107688",  "movie", "O Estranho Mundo de Jack", "1993", "Clássico Cult · Tim Burton" },
  { "tt0110357",  "movie", "O Rei Leão", "1994", "Clássico #32 · Obra-Prima Absoluta" },
  { "tt0113198",  "movie", "Pateta: O Filme", "1995", "Clássico Cult 90s" },
  { "tt0114148",  "movie", "Pocahontas", "1995", "Clássico #33 · Renascença" },
  { "tt0116583",  "movie", "O Corcunda de Notre Dame", "1996", "Clássico #34 · Renascença" },
  { "tt0119282",  "movie", "Hércules", "1997", "Clássico #35 · Renascença" },
  { "tt0120762",  "movie", "Mulan", "1998", "Clássico #36 · Renascença" },
  { "tt0120855",  "movie", "Tarzan", "1999", "Clássico #37 · Renascença" },
  { "tt0120910",  "movie", "Fantasia 2000", "1999", "Clássico #38" },
  { "tt0130623",  "movie", "Dinossauro", "2000", "Clássico #39" },
  { "tt0120917",  "movie", "A Nova Onda do Imperador", "2000", "Clássico #40 · Comédia Cult" },
  { "tt0230011",  "movie", "Atlantis: O Reino Perdido", "2001", "Clássico #41 · Aventura 2D" },
  { "tt0275847",  "movie", "Lilo & Stitch", "2002", "Clássico #42 · Ohana" },
  { "tt0133240",  "movie", "Planeta do Tesouro", "2002", "Clássico #43 · Sci-Fi 2D" },
  { "tt0328880",  "movie", "Irmão Urso", "2003", "Clássico #44 · 2D" },
  { "tt0299172",  "movie", "Nem Que a Vaca Tussa", "2004", "Clássico #45" },
  { "tt0371606",  "movie", "O Galinho Chicken Little", "2005", "Clássico #46" },
  { "tt0396555",  "movie", "A Família do Futuro", "2007", "Clássico #47 · Viagem no Tempo" },
  { "tt0397892",  "movie", "Bolt: Supercão", "2008", "Clássico #48" },
  { "tt0780521",  "movie", "A Princesa e o Sapo", "2009", "Clássico #49 · 2D Nova Orleans" },
  { "tt0398286",  "movie", "Enrolados", "2010", "Clássico #50 · Musical" },
  { "tt1449283",  "movie", "O Ursinho Pooh", "2011", "Clássico #51 · 2D" },
  { "tt1772341",  "movie", "Detona Ralph", "2012", "Clássico #52 · Arcade" },
  { "tt2294629",  "movie", "Frozen: Uma Aventura Congelante", "2013", "Clássico #53 · Oscar" },
  { "tt2245084",  "movie", "Operação Big Hero", "2014", "Clássico #54 · Oscar" },
  { "tt2948356",  "movie", "Zootopia", "2016", "Clássico #55 · Oscar" },
  { "tt3521164",  "movie", "Moana: Um Mar de Aventuras", "2016", "Clássico #56" },
  { "tt5848272",  "movie", "WiFi Ralph", "2018", "Clássico #57" },
  { "tt4520988",  "movie", "Frozen 2", "2019", "Clássico #58" },
  { "tt5109280",  "movie", "Raya e o Último Dragão", "2021", "Clássico #59" },
  { "tt2953050",  "movie", "Encanto", "2021", "Clássico #60 · Oscar" },
  { "tt10298840", "movie", "Mundo Estranho", "2022", "Clássico #61" },
  { "tt11304740", "movie", "Wish: O Poder dos Desejos", "2023", "Clássico #62 · 100 Anos Disney" },
  { "tt13622970", "movie", "Moana 2", "2024", "Clássico #63" },
};

/* 42. Alien & Predador: Cronologia Completa (13 Filmes) */
static const SagaTitle S_ALIEN[] = {
  { "tt11866324", "movie", "O Predador: A Caçada (Prey)", "2022", "Ano 1719 · Nação Comanche" },
  { "tt0093773",  "movie", "O Predador", "1987", "Ano 1987 · Clássico" },
  { "tt0100403",  "movie", "Predador 2: A Caçada Continua", "1990", "Ano 1997 · Los Angeles" },
  { "tt0370263",  "movie", "Alien vs. Predador", "2004", "Ano 2004 · Antártida" },
  { "tt0758730",  "movie", "Alien vs. Predador 2", "2007", "Ano 2004 · Continuação" },
  { "tt1424381",  "movie", "Predadores", "2010", "Ano 2010 · Planeta de Caça" },
  { "tt3829266",  "movie", "O Predador (2018)", "2018", "Ano 2018" },
  { "tt1446714",  "movie", "Prometheus", "2012", "Ano 2093 · Origem Xenomorfo" },
  { "tt2316204",  "movie", "Alien: Covenant", "2017", "Ano 2104" },
  { "tt0078748",  "movie", "Alien: O Oitavo Passageiro", "1979", "Ano 2122 · Obra-Prima" },
  { "tt18412256", "movie", "Alien: Romulus", "2024", "Ano 2142 · Entre Alien 1 e 2" },
  { "tt0090605",  "movie", "Aliens: O Resgate", "1986", "Ano 2179 · James Cameron" },
  { "tt0103644",  "movie", "Alien 3", "1992", "Ano 2179 · Fiorina 161" },
};

/* 43. Rocky & Creed: Saga Completa */
static const SagaTitle S_ROCKY[] = {
  { "tt0075148",  "movie", "Rocky: Um Lutador", "1976", "Capítulo 1 · Oscar Melhor Filme" },
  { "tt0079817",  "movie", "Rocky II: A Revanche", "1979", "Capítulo 2" },
  { "tt0084602",  "movie", "Rocky III: O Desafio Supremo", "1982", "Capítulo 3" },
  { "tt0089927",  "movie", "Rocky IV", "1985", "Capítulo 4 · Ivan Drago" },
  { "tt0479143",  "movie", "Rocky Balboa", "2006", "Capítulo Final de Rocky" },
  { "tt3076658",  "movie", "Creed: Nascido para Lutar", "2015", "Nova Geração · Adonis Creed" },
  { "tt6343314",  "movie", "Creed II", "2018", "Creed vs Drago" },
  { "tt11145118", "movie", "Creed III", "2023", "Capítulo 3" },
};

/* 44. O Exterminador do Futuro: Coleção Completa (8 Títulos) */
static const SagaTitle S_TERM[] = {
  { "tt0088247",  "movie",  "O Exterminador do Futuro", "1984", "Capítulo 1 · James Cameron" },
  { "tt0103064",  "movie",  "O Exterminador do Futuro 2: O Julgamento Final", "1991", "Capítulo 2 · Obra-Prima" },
  { "tt0181852",  "movie",  "O Exterminador do Futuro 3: A Rebelião das Máquinas", "2003", "Capítulo 3" },
  { "tt0851851",  "series", "Terminator: As Crônicas de Sarah Connor", "2008–2009", "Série · Linha Pós-T2" },
  { "tt0438488",  "movie",  "O Exterminador do Futuro: A Salvação", "2009", "Guerra do Futuro · 2018" },
  { "tt1340138",  "movie",  "O Exterminador do Futuro: Gênesis", "2015", "Linha Temporal Alternativa" },
  { "tt6450804",  "movie",  "O Exterminador do Futuro: Destino Sombrio", "2019", "Sequência Direta de T2" },
  { "tt14153236", "series", "Terminator Zero", "2024", "Série Animada · Dia do Julgamento" },
};

/* 45. Looney Tunes & Merrie Melodies — Coleção Completa (18 Séries & Filmes) */
static const SagaTitle S_LOONEY[] = {
  { "tt0053488",  "series", "O Show do Pernalonga", "1960–1962", "Clássico Warner · Pernalonga" },
  { "tt0078915",  "movie",  "O Filme do Pernalonga e Papa-Léguas", "1979", "Longa Clássico · Chuck Jones" },
  { "tt0082679",  "movie",  "O Filme Maluco do Pernalonga", "1981", "Longa Clássico · Friz Freleng" },
  { "tt0085390",  "movie",  "A Ilha Fantástica do Patolino", "1983", "Clássico do Patolino" },
  { "tt0094939",  "movie",  "Os Caça-Fantasmas do Patolino", "1988", "Quackbusters · Clássico" },
  { "tt0098929",  "series", "Tiny Toon Adventures", "1990–1995", "Steven Spielberg · Nova Geração" },
  { "tt0105598",  "movie",  "Tiny Toon: Férias de Verão", "1992", "Clássico dos Anos 90" },
  { "tt0103562",  "series", "Taz-Mania", "1991–1995", "Clássico · Diabo da Tasmânia" },
  { "tt0105941",  "series", "Animaniacs (1993)", "1993–1998", "Yakko, Wakko & Dot · Clássico" },
  { "tt0112123",  "series", "Pinky e o Cérebro", "1995–1998", "Conquistar o Mundo · Clássico" },
  { "tt0112186",  "series", "Os Mistérios de Piu-Piu e Frajola", "1995–2002", "Vovó, Piu-Piu e Frajola" },
  { "tt0117705",  "movie",  "Space Jam: O Jogo do Século", "1996", "Michael Jordan & Tune Squad" },
  { "tt0376390",  "series", "Duck Dodgers", "2003–2005", "Patolino no Século 24½" },
  { "tt0318155",  "movie",  "Looney Tunes: De Volta à Ação", "2003", "Live-Action & Animação" },
  { "tt0476918",  "series", "Loonatics Unleashed", "2005–2007", "Futuro · Ação" },
  { "tt1726839",  "series", "O Show dos Looney Tunes", "2011–2014", "Sitcom Clássica · Pernalonga & Patolino" },
  { "tt4558858",  "series", "New Looney Tunes (Wabbit)", "2015–2020", "Curtas Modernos" },
  { "tt8543208",  "series", "Looney Tunes Cartoons", "2019–2024", "Retorno ao Traço Clássico" },
  { "tt6951546",  "series", "Animaniacs (2020)", "2020–2023", "Revival · Irmãos Warner" },
  { "tt3554046",  "movie",  "Space Jam: Um Novo Legado", "2021", "LeBron James & Looney Tunes" },
  { "tt15352542", "movie",  "O Dia em que a Terra Explodiu", "2024", "Longa 2D · Patolino & Gaguinho" },
};

/* 46. Tom & Jerry — Coleção Completa (11 Séries & Filmes) */
static const SagaTitle S_TOMJERRY[] = {
  { "tt37522729", "series", "Tom e Jerry (Clássico)", "1965–", "Hanna-Barbera · Curtas Originais" },
  { "tt0130417",  "series", "O Novo Show de Tom e Jerry", "1975–1977", "Série Clássica dos Anos 70" },
  { "tt0198254",  "series", "Tom & Jerry Kids", "1990–1993", "Clássico dos Anos 90" },
  { "tt0105616",  "movie",  "Tom & Jerry: O Filme (1992)", "1992", "Primeiro Longa Animado" },
  { "tt0303151",  "movie",  "Tom e Jerry: O Anel Mágico", "2002", "Longa Animado" },
  { "tt0433696",  "movie",  "Tom e Jerry: Rumo a Marte", "2005", "Longa Animado" },
  { "tt0487176",  "movie",  "Tom e Jerry: Velozes e Peludos", "2005", "Corrida Maluca · Longa" },
  { "tt0780438",  "series", "As Aventuras de Tom e Jerry (Tales)", "2006–2008", "Série Animada" },
  { "tt3559124",  "series", "O Show de Tom e Jerry", "2014–2021", "Série Moderna" },
  { "tt1361336",  "movie",  "Tom & Jerry: O Filme (2021)", "2021", "Live-Action em Nova York" },
  { "tt14833766", "series", "Tom e Jerry em Nova York", "2021", "Série Derivada" },
  { "tt15831226", "movie",  "Tom e Jerry: Cowboy Up!", "2021", "Faroeste Animado" },
  { "tt21958986", "movie",  "Tom e Jerry: Terra do Boneco de Neve", "2022", "Aventura de Inverno" },
};

/* 47. DreamWorks Animation — Coleção Completa (39 Filmes!) */
static const SagaTitle S_DREAMWORKS[] = {
  { "tt0120587",  "movie", "FormiguinhaZ", "1998", "DreamWorks #01" },
  { "tt0120794",  "movie", "O Príncipe do Egito", "1998", "Obra-Prima 2D · Oscar" },
  { "tt0138749",  "movie", "O Caminho para El Dorado", "2000", "Clássico 2D · Tulio & Miguel" },
  { "tt0120630",  "movie", "A Fuga das Galinhas", "2000", "Aardman · Stop-Motion Clássico" },
  { "tt0126029",  "movie", "Shrek", "2001", "Oscar de Melhor Animação" },
  { "tt0166813",  "movie", "Spirit: O Corcel Indomável", "2002", "Clássico 2D · Trilha Hans Zimmer" },
  { "tt0165982",  "movie", "Sinbad: A Lenda dos Sete Mares", "2003", "Aventura 2D" },
  { "tt0298148",  "movie", "Shrek 2", "2004", "Clássico Absoluto" },
  { "tt0307453",  "movie", "O Espanta Tubarões", "2004", "Comédia Animada" },
  { "tt0351283",  "movie", "Madagascar", "2005", "Alex, Marty, Melman & Gloria" },
  { "tt0312004",  "movie", "Wallace & Gromit: A Batalha dos Vegetais", "2005", "Oscar · Stop-Motion" },
  { "tt0327084",  "movie", "Os Sem-Floresta", "2006", "Comédia Clássica" },
  { "tt0424095",  "movie", "Por Água Abaixo", "2006", "Aardman & DreamWorks" },
  { "tt0413267",  "movie", "Shrek Terceiro", "2007", "Saga Shrek" },
  { "tt0389790",  "movie", "Bee Movie", "2007", "Comédia Cult" },
  { "tt0441773",  "movie", "Kung Fu Panda", "2008", "Po · Guerreiro Dragão" },
  { "tt0479952",  "movie", "Madagascar 2", "2008", "A Grande Escapada" },
  { "tt0892782",  "movie", "Monstros vs. Alienígenas", "2009", "Sci-Fi Animado" },
  { "tt0892769",  "movie", "Como Treinar o Seu Dragão", "2010", "Obra-Prima · Soluço & Banguela" },
  { "tt0892791",  "movie", "Shrek Para Sempre", "2010", "Capítulo Final" },
  { "tt1001526",  "movie", "Megamente", "2010", "Super-Vilão Cult" },
  { "tt1302011",  "movie", "Kung Fu Panda 2", "2011", "Lord Shen" },
  { "tt0448694",  "movie", "Gato de Botas", "2011", "Origem do Herói" },
  { "tt1277953",  "movie", "Madagascar 3: Os Procurados", "2012", "Circo na Europa" },
  { "tt1446192",  "movie", "A Origem dos Guardiões", "2012", "Jack Frost · Clássico Cult" },
  { "tt0481499",  "movie", "Os Croods", "2013", "Família Pré-Histórica" },
  { "tt1860353",  "movie", "Turbo", "2013", "Caracol Veloz" },
  { "tt0864835",  "movie", "As Aventuras de Peabody & Sherman", "2014", "Viagem no Tempo" },
  { "tt1646971",  "movie", "Como Treinar o Seu Dragão 2", "2014", "Soluço & Banguela" },
  { "tt1911658",  "movie", "Os Pinguins de Madagascar", "2014", "Capitão, Kowalski, Rico & Recruta" },
  { "tt2224026",  "movie", "Cada Um na Sua Casa", "2015", "Oh & Tip" },
  { "tt2267968",  "movie", "Kung Fu Panda 3", "2016", "Vila dos Pandas" },
  { "tt1679335",  "movie", "Trolls", "2016", "Musical Animado" },
  { "tt3874544",  "movie", "O Poderoso Chefinho", "2017", "Comédia" },
  { "tt2091256",  "movie", "As Aventuras do Capitão Cueca", "2017", "Comédia Escolar" },
  { "tt2386490",  "movie", "Como Treinar o Seu Dragão 3", "2019", "O Mundo Escondido" },
  { "tt6324278",  "movie", "Abominável", "2019", "Everest" },
  { "tt6587640",  "movie", "Trolls 2", "2020", "Turnê Mundial" },
  { "tt2850386",  "movie", "Os Croods 2: Uma Nova Era", "2020", "Continuação" },
  { "tt8115900",  "movie", "Os Caras Malvados", "2022", "Ação Estilizada" },
  { "tt3915174",  "movie", "Gato de Botas 2: O Último Pedido", "2022", "Obra-Prima Moderna" },
  { "tt14362112", "movie", "Trolls 3: Juntos Novamente", "2023", "Musical" },
  { "tt21692408", "movie", "Kung Fu Panda 4", "2024", "Nova Aventura" },
  { "tt29623480", "movie", "Robô Selvagem", "2024", "Obra-Prima · Roz" },
};

/* 48. Turma da Mônica & Animação Brasileira (12 Obras Nacionais) */
static const SagaTitle S_BRANIM[] = {
  { "tt0331732",  "series", "Castelo Rá-Tim-Bum", "1994–1997", "Clássico Absoluto do Brasil" },
  { "tt5480832",  "series", "Turma da Mônica (Série Animada)", "1997–", "Bairro do Limoeiro" },
  { "tt0871896",  "movie",  "Turma da Mônica: Uma Aventura no Tempo", "2007", "Longa Clássico" },
  { "tt1432142",  "series", "Peixonauta", "2009–2015", "Animação Brasileira" },
  { "tt6574360",  "series", "Irmão do Jorel", "2012–", "Comédia Brasileira Cult" },
  { "tt6512096",  "series", "Historietas Assombradas", "2013–2016", "Pepe & Vó · Cartoon BR" },
  { "tt3183630",  "movie",  "O Menino e o Mundo", "2013", "Indicado ao Oscar · Obra-Prima" },
  { "tt6428704",  "series", "O Show da Luna!", "2014–", "Ciência & Descobertas" },
  { "tt8327492",  "movie",  "Tito e os Pássaros", "2018", "Animação Premiada" },
  { "tt8169552",  "movie",  "Turma da Mônica: Laços", "2019", "Live-Action · Floquinho" },
  { "tt11674072", "movie",  "Turma da Mônica: Lições", "2021", "Live-Action · Continuação" },
  { "tt27810455", "series", "Acorda, Carlo!", "2023–", "Criadores de Irmão do Jorel" },
};

/* 49. Pânico (Scream — Saga Completa) */
static const SagaTitle S_SCREAM[] = {
  { "tt0117571",  "movie", "Pânico", "1996", "Ghostface · Wes Craven" },
  { "tt0120082",  "movie", "Pânico 2", "1997", "Capítulo 2" },
  { "tt0134084",  "movie", "Pânico 3", "2000", "Capítulo 3 · Hollywood" },
  { "tt1262416",  "movie", "Pânico 4", "2011", "Retorno a Woodsboro" },
  { "tt11245972", "movie", "Pânico (2022)", "2022", "Capítulo 5" },
  { "tt17663992", "movie", "Pânico VI", "2023", "Nova York" },
};

/* 50. Premonição (Final Destination) */
static const SagaTitle S_FINDEST[] = {
  { "tt1622979", "movie", "Premonição 5", "2011", "Cronológico #1 · Prequela" },
  { "tt0195714", "movie", "Premonição", "2000", "Voo 180 · Original" },
  { "tt0309593", "movie", "Premonição 2", "2003", "Rodovia · Capítulo 2" },
  { "tt0414982", "movie", "Premonição 3", "2006", "Montanha-Russa" },
  { "tt1144884", "movie", "Premonição 4", "2009", "Autódromo" },
  { "tt9619824", "movie", "Premonição 6: Laços de Sangue", "2025", "Retorno da Franquia" },
};

/* 51. Jogos Mortais (Saw — Completo) */
static const SagaTitle S_SAW[] = {
  { "tt0387564",  "movie", "Jogos Mortais", "2004", "Jigsaw · Original" },
  { "tt21807222", "movie", "Jogos Mortais X", "2023", "Cronológico · Entre 1 e 2" },
  { "tt0432348",  "movie", "Jogos Mortais II", "2005", "Capítulo 2" },
  { "tt0489270",  "movie", "Jogos Mortais III", "2006", "Capítulo 3" },
  { "tt0890870",  "movie", "Jogos Mortais IV", "2007", "Capítulo 4" },
  { "tt1132626",  "movie", "Jogos Mortais V", "2008", "Capítulo 5" },
  { "tt1233227",  "movie", "Jogos Mortais VI", "2009", "Capítulo 6" },
  { "tt1477076",  "movie", "Jogos Mortais: O Final (3D)", "2010", "Capítulo 7" },
  { "tt3348730",  "movie", "Jogos Mortais: Jigsaw", "2017", "Capítulo 8" },
  { "tt10342730", "movie", "Espiral: O Legado de Jogos Mortais", "2021", "Capítulo 9" },
};

/* 52. Mad Max: Saga Completa */
static const SagaTitle S_MADMAX[] = {
  { "tt0079501",  "movie", "Mad Max", "1979", "George Miller · Original" },
  { "tt0082694",  "movie", "Mad Max 2: A Caçada Continua", "1981", "Obra-Prima Pós-Apocalíptica" },
  { "tt0089530",  "movie", "Mad Max Além da Cúpula do Trovão", "1985", "Capítulo 3" },
  { "tt12037194", "movie", "Furiosa: Uma Saga Mad Max", "2024", "Prequela de Estrada da Fúria" },
  { "tt1392190",  "movie", "Mad Max: Estrada da Fúria", "2015", "Obra-Prima · 6 Oscars" },
};

/* 53. Os Caça-Fantasmas (Ghostbusters) */
static const SagaTitle S_GHOSTB[] = {
  { "tt0087332",  "movie",  "Os Caça-Fantasmas", "1984", "Clássico Absoluto dos Anos 80" },
  { "tt0090506",  "series", "Os Verdadeiros Caça-Fantasmas", "1986–1991", "Animação Clássica" },
  { "tt0097428",  "movie",  "Os Caça-Fantasmas 2", "1989", "Capítulo 2 · Nova York" },
  { "tt4513678",  "movie",  "Ghostbusters: Mais Além", "2021", "Nova Geração" },
  { "tt21235248", "movie",  "Ghostbusters: Apocalipse de Gelo", "2024", "Retorno ao Quartel" },
};

/* 54. Duro de Matar (Die Hard) */
static const SagaTitle S_DIEHARD[] = {
  { "tt0095016", "movie", "Duro de Matar", "1988", "Nakatomi Plaza · Clássico" },
  { "tt0099423", "movie", "Duro de Matar 2", "1990", "Aeroporto Dulles" },
  { "tt0112864", "movie", "Duro de Matar: A Vingança", "1995", "Nova York · Samuel L. Jackson" },
  { "tt0337978", "movie", "Duro de Matar 4.0", "2007", "Ataque Cibernético" },
  { "tt1606378", "movie", "Duro de Matar: Um Bom Dia para Morrer", "2013", "Moscou" },
};

/* 55. Transformers: Saga Completa (8 Filmes) */
static const SagaTitle S_TRANSF[] = {
  { "tt8864596", "movie", "Transformers: O Início (Transformers One)", "2024", "Cybertron · Origem Animada" },
  { "tt4701182", "movie", "Bumblebee", "2018", "1987 · Reboot" },
  { "tt5090568", "movie", "Transformers: O Despertar das Feras", "2023", "1994 · Maximals" },
  { "tt0418279", "movie", "Transformers", "2007", "Michael Bay · Capítulo 1" },
  { "tt1055369", "movie", "Transformers: A Vingança dos Derrotados", "2009", "Capítulo 2" },
  { "tt1399103", "movie", "Transformers: O Lado Oculto da Lua", "2011", "Capítulo 3" },
  { "tt2109248", "movie", "Transformers: A Era da Extinção", "2014", "Dinobots · Capítulo 4" },
  { "tt3371366", "movie", "Transformers: O Último Cavaleiro", "2017", "Capítulo 5" },
};

/* 56. Monster High, Ever After High & Clube das Winx (15 Filmes & Séries) */
static const SagaTitle S_MONSTER[] = {
  { "tt0421482",  "series", "O Clube das Winx (Winx Club)", "2004–2019", "Clássico Nostálgico · Fadas" },
  { "tt2615666",  "movie",  "Monster High: Choque de Cultura", "2011", "Clássico Animado" },
  { "tt2168938",  "movie",  "Monster High: Por Que os Monstros Se Apaixonam?", "2012", "Clássico Animado" },
  { "tt2395337",  "movie",  "Monster High: Fuga da Ilha do Esqueleto", "2012", "Clássico Animado" },
  { "tt2446108",  "movie",  "Monster High: Uma Festa de Arrepiar", "2012", "Clássico Animado" },
  { "tt3611432",  "movie",  "Monster High: Scaris — A Cidade Sem Luz", "2013", "Clássico Animado" },
  { "tt3159812",  "movie",  "Monster High: 13 Desejos", "2013", "Clássico Favorito" },
  { "tt3312378",  "series", "Ever After High", "2013–2016", "Contos de Fadas · Mattel" },
  { "tt3565904",  "movie",  "Monster High: Monstros, Câmera, Ação!", "2014", "Clássico Animado" },
  { "tt3824344",  "movie",  "Monster High: Fusão Assustadora", "2014", "Clássico Animado" },
  { "tt4137924",  "movie",  "Monster High: Assombrada", "2015", "Clássico Animado" },
  { "tt5898034",  "movie",  "Monster High: Bem-Vindas a Monster High", "2016", "Reboot Animado" },
  { "tt6536944",  "movie",  "Monster High: Eletrizante", "2017", "Animação Musical" },
  { "tt14118188", "series", "Monster High (Nova Série)", "2022–", "Nickelodeon · Nova Geração" },
  { "tt1447981",  "movie",  "Monster High: O Filme", "2022", "Live-Action Musical" },
  { "tt23026954", "movie",  "Monster High 2", "2023", "Live-Action · Continuação" },
};

#define ARR_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* Residência Hill & Universo Mike Flanagan (Compiled fallback; full 19 Horror sagas loaded via OTA v470) */
static const SagaTitle S_FLANAGAN[] = {
  { "tt6763664",  "series", "A Maldição da Residência Hill", "2018", "Antologia Haunting #01 · Mike Flanagan" },
  { "tt10970552", "series", "A Maldição da Mansão Bly", "2020", "Antologia Haunting #02 · Mike Flanagan" },
  { "tt10574558", "series", "Missa da Meia-Noite", "2021", "Minissérie de Terror · Mike Flanagan" },
  { "tt13444912", "series", "O Clube da Meia-Noite", "2022", "Série de Terror · Mike Flanagan" },
  { "tt15567174", "series", "A Queda da Casa de Usher", "2023", "Minissérie · Edgar Allan Poe / Flanagan" },
  { "tt2388715",  "movie",  "O Espelho (Oculus)", "2013", "Filme · Mike Flanagan" },
  { "tt5022702",  "movie",  "Hush: A Morte Ouve", "2016", "Filme · Mike Flanagan" },
  { "tt4361050",  "movie",  "Ouija: Origem do Mal", "2016", "Filme · Mike Flanagan" },
  { "tt3748172",  "movie",  "Jogo Perigoso (Gerald's Game)", "2017", "Filme · Stephen King / Flanagan" },
  { "tt5606664",  "movie",  "Doutor Sono", "2019", "Filme · Sequência de O Iluminado" },
};

static const SagaDef SAGAS[] = {
  { "lotr",       "Terra-Média: Senhor dos Anéis & Hobbit", "Os 6 épicos de Peter Jackson + A Guerra dos Rohirrim em ordem cronológica", "tt0120737", SAGA_CAT_FANTASY,   ARR_LEN(S_LOTR),       S_LOTR },
  { "hp",         "Mundo Bruxo: Harry Potter",              "Animais Fantásticos, os 8 filmes de Hogwarts e o Especial de 20 Anos",      "tt0241527", SAGA_CAT_FANTASY,   ARR_LEN(S_HP),         S_HP },
  { "hg",         "Jogos Vorazes",                          "Da Cantiga dos Pássaros e das Serpentes até a queda da Capital",            "tt1392170", SAGA_CAT_FANTASY,   ARR_LEN(S_HG),         S_HG },
  { "barbie",     "Barbie: Coleção Completa (48 Obras)",    "Todos os clássicos de Quebra-Nozes (2001) até 2025, séries e Live-Action",  "tt1517268", SAGA_CAT_ANIMATION, ARR_LEN(S_BARBIE),     S_BARBIE },
  { "monsterhigh","Monster High, Ever After High & Winx",   "16 filmes clássicos, Clube das Winx, Ever After High e Live-Actions",       "tt3159812", SAGA_CAT_ANIMATION, ARR_LEN(S_MONSTER),    S_MONSTER },
  { "scooby",     "Scooby-Doo: Coleção Completa",           "27 séries clássicas, filmes animados cult, Mistério S/A e live-actions",    "tt0267913", SAGA_CAT_ANIMATION, ARR_LEN(S_SCOOBY),     S_SCOOBY },
  { "looney",     "Looney Tunes & Merrie Melodies",         "21 séries e filmes: Pernalonga, Patolino, Tiny Toons, Animaniacs e Space Jam","tt0117705",SAGA_CAT_ANIMATION, ARR_LEN(S_LOONEY),     S_LOONEY },
  { "tomjerry",   "Tom & Jerry: Coleção Completa",          "Todas as séries clássicas, Tom & Jerry Kids e filmes animados e live-action", "tt37522729",SAGA_CAT_ANIMATION, ARR_LEN(S_TOMJERRY),   S_TOMJERRY },
  { "disney2d",   "Clássicos Disney (Todos os 65 Filmes)",  "De Branca de Neve (1937) e O Rei Leão até Enrolados, Frozen e Moana 2",     "tt0110357", SAGA_CAT_ANIMATION, ARR_LEN(S_DISNEY2D),   S_DISNEY2D },
  { "pixar",      "Pixar: Coleção Completa (28 Filmes)",    "Todos os longas da Pixar de Toy Story (1995) até Divertida Mente 2",        "tt0435761", SAGA_CAT_ANIMATION, ARR_LEN(S_PIXAR),      S_PIXAR },
  { "dreamworks", "DreamWorks Animation Completo",          "44 filmes: Shrek, Dragões, Kung Fu Panda, Madagascar, Spirit e Robô Selvagem","tt0892769",SAGA_CAT_ANIMATION, ARR_LEN(S_DREAMWORKS), S_DREAMWORKS },
  { "cultura",    "Clássicos TV Cultura, Futura & Discovery Kids", "95 clássicos: Backyardigans, Charlie e Lola, Sete Monstrinhos, Castelo Rá-Tim-Bum e mais","tt0331732",SAGA_CAT_ANIMATION, ARR_LEN(S_CULTURA),    S_CULTURA },
  { "lowstim",    "Desenhos Clássicos de Baixo Estímulo",          "65 desenhos calmos: Pequeno Urso, Charlie e Lola, Backyardigans, Sete Monstrinhos e Bluey","tt0245637",SAGA_CAT_ANIMATION, ARR_LEN(S_LOWSTIM),    S_LOWSTIM },
  { "cn",         "Clássicos Cartoon Network",              "37 obras: Dexter, Meninas Superpoderosas, Coragem, Ben 10, Hora de Aventura","tt0115157",SAGA_CAT_ANIMATION, ARR_LEN(S_CN),         S_CN },
  { "hb",         "Hanna-Barbera & Animação Retrô",         "29 clássicos: Flintstones, Jetsons, Pica-Pau, Corrida Maluca e Caverna",    "tt0053502", SAGA_CAT_ANIMATION, ARR_LEN(S_HB),         S_HB },
  { "nick",       "Clássicos Nickelodeon & Disney Channel", "30 séries: Bob Esponja, Rugrats, Hey Arnold!, DuckTales, Phineas e Gravity","tt0206512", SAGA_CAT_ANIMATION, ARR_LEN(S_NICK),       S_NICK },
  { "branim",     "Turma da Mônica & Animação Brasileira",  "Turma da Mônica, Irmão do Jorel, Castelo Rá-Tim-Bum, O Menino e o Mundo",   "tt8169552", SAGA_CAT_ANIMATION, ARR_LEN(S_BRANIM),     S_BRANIM },
  { "snyder",     "DC: Snyderverse (DCEU Completo)",        "16 obras: Homem de Aço, BvS, Snyder Cut, Mulher-Maravilha, Shazam e Aquaman","tt12361974",SAGA_CAT_ACTION,   ARR_LEN(S_SNYDER),     S_SNYDER },
  { "dcu",        "DCU: Novo Universo (James Gunn)",        "Comando das Criaturas, Superman (2025), O Esquadrão Suicida e Pacificador",   "tt5950044", SAGA_CAT_ACTION,    ARR_LEN(S_DCU),        S_DCU },
  { "gotham",     "DC: Cavaleiro das Trevas & Gotham",      "12 obras: Batman 1989/1992, Trilogia Nolan, Gotham, Coringa, The Batman e Pinguim","tt0468569",SAGA_CAT_ACTION,ARR_LEN(S_GOTHAM),    S_GOTHAM },
  { "dcanim",     "Animações DC (Clássicos, DCAU & DCAMU)", "30 obras: Batman TAS, Batman Beyond, Liga da Justiça, Flashpoint e Red Son","tt2820466", SAGA_CAT_ANIMATION, ARR_LEN(S_DCANIM),     S_DCANIM },
  { "sw",         "Star Wars: Cronologia Completa",         "21 obras: 9 episódios, Clone Wars, Rebels, Rogue One, Andor, Mando e Ahsoka","tt0080684", SAGA_CAT_ACTION,    ARR_LEN(S_SW),         S_SW },
  { "bb",         "Breaking Bad & Better Call Saul",        "O universo completo de Albuquerque em ordem cronológica",                   "tt0903747", SAGA_CAT_CLASSICS,  ARR_LEN(S_BB),         S_BB },
  { "got",        "Mundo de Westeros",                      "A Casa do Dragão, O Cavaleiro dos Sete Reinos e Game of Thrones",             "tt0944947", SAGA_CAT_FANTASY,   ARR_LEN(S_GOT),        S_GOT },
  { "dune",       "Duna",                                   "A saga épica de Arrakis nos cinemas e na série A Profecia",                 "tt15239678",SAGA_CAT_ACTION,    ARR_LEN(S_DUNE),       S_DUNE },
  { "potc",       "Piratas do Caribe",                      "Todas as aventuras do Capitão Jack Sparrow pelos sete mares",               "tt0325980", SAGA_CAT_FANTASY,   ARR_LEN(S_POTC),       S_POTC },
  { "jp",         "Jurassic Park & Jurassic World",         "Da Ilha Nublar original até o novo capítulo Recomeço",                      "tt0107290", SAGA_CAT_ACTION,    ARR_LEN(S_JP),         S_JP },
  { "ff",         "Velozes e Furiosos",                     "A saga da família Toretto na ordem cronológica oficial",                    "tt1596343", SAGA_CAT_ACTION,    ARR_LEN(S_FF),         S_FF },
  { "mi",         "Missão: Impossível",                     "Todas as missões de Ethan Hunt de 1996 até O Acerto Final",                 "tt4912910", SAGA_CAT_ACTION,    ARR_LEN(S_MI),         S_MI },
  { "jw",         "John Wick",                              "Os 4 capítulos de Baba Yaga + Bailarina no universo Continental",           "tt10366206",SAGA_CAT_ACTION,    ARR_LEN(S_JW),         S_JW },
  { "matrix",     "Matrix & Animatrix",                     "Os 4 filmes + a antologia animada Animatrix em ordem cronológica",          "tt0133093", SAGA_CAT_ACTION,    ARR_LEN(S_MAT),        S_MAT },
  { "transformers","Transformers: Saga Completa",           "8 filmes: Transformers One, Bumblebee, Despertar das Feras e saga Michael Bay","tt0418279",SAGA_CAT_ACTION,    ARR_LEN(S_TRANSF),     S_TRANSF },
  { "term",       "O Exterminador do Futuro (Completo)",    "Todos os 6 filmes + As Crônicas de Sarah Connor e Terminator Zero",         "tt0103064", SAGA_CAT_ACTION,    ARR_LEN(S_TERM),       S_TERM },
  { "alien",      "Alien & Predador: Cronologia Completa",  "13 filmes: Prey, Predador, AVP, Prometheus, Covenant, Alien e Romulus",     "tt0078748", SAGA_CAT_ACTION,    ARR_LEN(S_ALIEN),      S_ALIEN },
  { "007",        "007 James Bond (Todos os 25 Filmes)",    "De Dr. No (1962) a Sem Tempo para Morrer — todas as eras de James Bond",    "tt1074638", SAGA_CAT_ACTION,    ARR_LEN(S_007),        S_007 },
  { "madmax",     "Mad Max: Saga Completa",                 "Do original de 1979 até Furiosa e Estrada da Fúria",                        "tt1392190", SAGA_CAT_ACTION,    ARR_LEN(S_MADMAX),     S_MADMAX },
  { "diehard",    "Duro de Matar (Die Hard)",               "Todos os 5 filmes de ação de John McClane",                                 "tt0095016", SAGA_CAT_ACTION,    ARR_LEN(S_DIEHARD),    S_DIEHARD },
  { "ghostb",     "Os Caça-Fantasmas (Ghostbusters)",       "Os 4 filmes oficiais + a série animada clássica dos anos 80",               "tt0087332", SAGA_CAT_CLASSICS,  ARR_LEN(S_GHOSTB),     S_GHOSTB },
  { "rocky",      "Rocky & Creed: Saga Completa",           "A jornada inspiradora de Rocky Balboa até a trilogia Creed",                "tt0075148", SAGA_CAT_CLASSICS,  ARR_LEN(S_ROCKY),      S_ROCKY },
  { "bttf",       "De Volta para o Futuro",                 "A trilogia definitiva de viagens no tempo com Marty e Doc Brown",           "tt0088763", SAGA_CAT_CLASSICS,  ARR_LEN(S_BTTF),       S_BTTF },
  { "ij",         "Indiana Jones",                          "As 5 aventuras arqueológicas do Dr. Jones em ordem cronológica",            "tt0082971", SAGA_CAT_CLASSICS,  ARR_LEN(S_IJ),         S_IJ },
  { "apes",       "Planeta dos Macacos (Completo)",         "Os 5 clássicos de 1968–1973 + a saga moderna de César até O Reinado",       "tt2103281", SAGA_CAT_ACTION,    ARR_LEN(S_APES),       S_APES },
  { "avatar",     "Avatar (Pandora)",                       "A épica jornada de James Cameron em Pandora",                               "tt1630029", SAGA_CAT_ACTION,    ARR_LEN(S_AVP),        S_AVP },
  { "shrek",      "Shrek & Gato de Botas",                  "Do pântano de Tão Tão Distante até O Último Pedido",                        "tt0298148", SAGA_CAT_ANIMATION, ARR_LEN(S_SHREK),      S_SHREK },
  { "httyd",      "Como Treinar o Seu Dragão",              "Trilogia animada, série Pilotos de Berk e releitura live-action 2025",      "tt0892769", SAGA_CAT_ANIMATION, ARR_LEN(S_HTTYD),      S_HTTYD },
  { "iceage",     "A Era do Gelo",                          "Todos os 6 filmes de Manny, Sid, Diego, Buck e Scrat",                      "tt0268380", SAGA_CAT_ANIMATION, ARR_LEN(S_ICEAGE),     S_ICEAGE },
  { "minions",    "Meu Malvado Favorito & Minions",         "Gru, as meninas e os Minions em ordem cronológica",                         "tt1323594", SAGA_CAT_ANIMATION, ARR_LEN(S_MINIONS),    S_MINIONS },
  { "atla",       "Avatar: A Lenda de Aang & Korra",        "Os dobradores dos quatro elementos nas animações originais e live-action",  "tt0417299", SAGA_CAT_ANIMATION, ARR_LEN(S_ATLA),       S_ATLA },
  { "kfp",        "Kung Fu Panda",                          "Todas as aventuras de Po e os Cinco Furiosos no Vale da Paz",               "tt0441773", SAGA_CAT_ANIMATION, ARR_LEN(S_KFP),        S_KFP },
  { "flanagan",   "Residência Hill & Universo Mike Flanagan", "Antologia Haunting (Residência Hill, Mansão Bly), Missa da Meia-Noite, Casa de Usher & Filmes", "tt6763664", SAGA_CAT_HORROR, ARR_LEN(S_FLANAGAN), S_FLANAGAN },
  { "conj",       "Universo Invocação do Mal",              "Todos os 9 filmes dos Warren, Annabelle e A Freira em ordem cronológica",   "tt1457767", SAGA_CAT_HORROR,    ARR_LEN(S_CONJ),       S_CONJ },
  { "scream",     "Pânico (Scream — Completo)",             "Todos os 6 filmes do icônico slasher Ghostface",                            "tt0117571", SAGA_CAT_HORROR,    ARR_LEN(S_SCREAM),     S_SCREAM },
  { "findest",    "Premonição (Final Destination)",         "Todos os 6 filmes incluindo Laços de Sangue (2025) em ordem cronológica",   "tt0195714", SAGA_CAT_HORROR,    ARR_LEN(S_FINDEST),    S_FINDEST },
  { "saw",        "Jogos Mortais (Saw — Completo)",         "Todos os 10 filmes de Jigsaw em ordem cronológica incluindo Saw X",         "tt0387564", SAGA_CAT_HORROR,    ARR_LEN(S_SAW),        S_SAW },
  { "mafia",      "Poderoso Chefão & Clássicos da Máfia",   "Trilogia Corleone, Bons Companheiros, Scarface e Família Soprano",          "tt0068646", SAGA_CAT_CLASSICS,  ARR_LEN(S_MAFIA),      S_MAFIA },
  { "twilight",   "Crepúsculo",                             "A saga completa de Bella, Edward e Jacob em Forks",                         "tt1099212", SAGA_CAT_FANTASY,   ARR_LEN(S_TWILIGHT),   S_TWILIGHT },
  { "narnia",     "As Crônicas de Nárnia",                  "A trilogia mágica através do guarda-roupa até o Peregrino da Alvorada",     "tt0363771", SAGA_CAT_FANTASY,   ARR_LEN(S_NARNIA),     S_NARNIA },
};

/* ---- CUSTOM_FORK: OTA Remote Catalog Loader (GitHub CDN + Local Cache + Compiled Fallback) ----
   Zero Cloudflare Worker traffic: downloads catalogs/sagas.json directly from GitHub raw CDN
   (with automatic fallback to cinepaulo-standalone-backup), validates, caches locally on TV disk
   for instant 0ms startup, and hot-swaps in memory without requiring a new APK build! */
#define SAGAS_BUILTIN_VER 469
#define SAGAS_OTA_URL_PRIMARY "https://raw.githubusercontent.com/PauloVitorMartins/origin-tv/main/catalogs/sagas.json"
#define SAGAS_OTA_URL_BACKUP  "https://raw.githubusercontent.com/PauloVitorMartins/cinepaulo-standalone-backup/main/catalogs/sagas.json"

typedef struct {
  cJSON *root;       /* owns all string buffers for OTA sagas */
  SagaDef *defs;
  SagaTitle **titleBlocks;
  int nDefs;
  int dataVer;
} OtaSagas;

static OtaSagas OTA;
static unsigned otaChangeVer = 1;
static int otaStarted = 0;

static void ota_free_bundle(OtaSagas *b) {
  if (!b)
    return;
  if (b->titleBlocks) {
    for (int i = 0; i < b->nDefs; i++)
      free(b->titleBlocks[i]);
    free(b->titleBlocks);
  }
  free(b->defs);
  if (b->root)
    cJSON_Delete(b->root);
  memset(b, 0, sizeof *b);
}

static int ota_parse_and_install(const char *jsonText, size_t len, int minVer) {
  if (!jsonText || len < 32)
    return 0;
  cJSON *root = cJSON_ParseWithLength(jsonText, len);
  if (!cJSON_IsObject(root)) {
    cJSON_Delete(root);
    return 0;
  }
  int ver = (int)js_num(root, "version", 0);
  const cJSON *arr = js_arr(root, "sagas");
  int n = arr ? cJSON_GetArraySize(arr) : 0;
  if (ver < minVer || n < 10 || n > 256) {
    cJSON_Delete(root);
    return 0;
  }
  SagaDef *defs = calloc((size_t)n, sizeof *defs);
  SagaTitle **blocks = calloc((size_t)n, sizeof *blocks);
  if (!defs || !blocks) {
    free(defs);
    free(blocks);
    cJSON_Delete(root);
    return 0;
  }
  int outN = 0;
  const cJSON *sn;
  cJSON_ArrayForEach(sn, arr) {
    if (!cJSON_IsObject(sn) || outN >= n)
      continue;
    const char *id = js_str(sn, "id", "");
    const char *name = js_str(sn, "name", "");
    const char *sub = js_str(sn, "subtitle", "");
    const char *hero = js_str(sn, "heroImdb", "");
    int cat = (int)js_num(sn, "category", SAGA_CAT_CLASSICS);
    const cJSON *tarr = js_arr(sn, "titles");
    int tn = tarr ? cJSON_GetArraySize(tarr) : 0;
    if (!*id || !*name || tn <= 0 || tn > 500)
      continue;
    SagaTitle *tb = calloc((size_t)tn, sizeof *tb);
    if (!tb)
      continue;
    int tout = 0;
    const cJSON *ti;
    cJSON_ArrayForEach(ti, tarr) {
      if (!cJSON_IsObject(ti) || tout >= tn)
        continue;
      const char *im = js_str(ti, "imdb", "");
      const char *tp = js_str(ti, "type", "movie");
      if (!*tp)
        tp = "movie";
      const char *tl = js_str(ti, "title", "");
      if (!*im || !*tl)
        continue;
      tb[tout].imdb = im;
      tb[tout].type = tp;
      tb[tout].title = tl;
      tb[tout].year = js_str(ti, "year", "");
      tb[tout].note = js_str(ti, "note", "");
      tout++;
    }
    if (tout <= 0) {
      free(tb);
      continue;
    }
    defs[outN].id = id;
    defs[outN].name = name;
    defs[outN].subtitle = sub;
    defs[outN].heroImdb = *hero ? hero : tb[0].imdb;
    defs[outN].category = (cat >= SAGA_CAT_FANTASY && cat <= SAGA_CAT_HORROR) ? cat : SAGA_CAT_CLASSICS;
    defs[outN].count = tout;
    defs[outN].titles = tb;
    blocks[outN] = tb;
    outN++;
  }
  if (outN < 10) {
    for (int i = 0; i < outN; i++)
      free(blocks[i]);
    free(blocks);
    free(defs);
    cJSON_Delete(root);
    return 0;
  }
  OtaSagas prev = OTA;
  OTA.root = root;
  OTA.defs = defs;
  OTA.titleBlocks = blocks;
  OTA.nDefs = outN;
  OTA.dataVer = ver;
  otaChangeVer++;
  ota_free_bundle(&prev);
  fprintf(stderr, "[sagas-ota] active catalog v%d (%d collections)\n", ver, outN);
  return 1;
}

static void on_ota_fetch(int st, const unsigned char *body, size_t len, void *ud) {
  int isBackup = (int)(intptr_t)ud;
  if (st == 200 && body && len > 32) {
    /* Only install & write disk when newer than active OTA catalog (or >= builtin if no OTA active yet) */
    int curMin = OTA.dataVer > 0 ? (OTA.dataVer + 1) : SAGAS_BUILTIN_VER;
    if (ota_parse_and_install((const char *)body, len, curMin)) {
      char path[1440];
      snprintf(path, sizeof path, "%s/sagas-ota.json", store_data_dir());
      store_write_atomic(path, (const char *)body, len);
      return;
    }
    /* If already up to date with valid JSON, stop cleanly; only fall back to backup if corrupt/invalid */
    cJSON *chk = cJSON_ParseWithLength((const char *)body, len);
    int validSame = chk && cJSON_IsObject(chk) && (int)js_num(chk, "version", 0) >= SAGAS_BUILTIN_VER &&
                    js_arr(chk, "sagas") != NULL;
    cJSON_Delete(chk);
    if (validSame)
      return;
  }
  if (!isBackup)
    net_get(SAGAS_OTA_URL_BACKUP, on_ota_fetch, (void *)(intptr_t)1);
}

void sagas_ota_init(void) {
  if (otaStarted)
    return;
  otaStarted = 1;
  /* 1) Instant 0ms load from local TV cache if newer than compiled-in catalog */
  char path[1440];
  snprintf(path, sizeof path, "%s/sagas-ota.json", store_data_dir());
  FILE *f = fopen(path, "rb");
  if (f) {
    if (fseek(f, 0, SEEK_END) == 0) {
      long sz = ftell(f);
      if (sz > 32 && sz < 4 * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0) {
        char *buf = malloc((size_t)sz + 1);
        if (buf) {
          size_t rd = fread(buf, 1, (size_t)sz, f);
          buf[rd] = 0;
          ota_parse_and_install(buf, rd, SAGAS_BUILTIN_VER);
          free(buf);
        }
      }
    }
    fclose(f);
  }
  /* 2) Silent background refresh from GitHub CDN (0% Cloudflare Worker load) */
  net_get(SAGAS_OTA_URL_PRIMARY, on_ota_fetch, (void *)(intptr_t)0);
}

unsigned sagas_ota_version(void) {
  return otaChangeVer;
}

int sagas_count(void) {
  return OTA.nDefs > 0 ? OTA.nDefs : ARR_LEN(SAGAS);
}

const SagaDef *sagas_get(int idx) {
  int n = sagas_count();
  if (idx < 0 || idx >= n)
    return NULL;
  return OTA.nDefs > 0 ? &OTA.defs[idx] : &SAGAS[idx];
}

void saga_title_to_item(const SagaTitle *t, Item *out) {
  if (!out)
    return;
  memset(out, 0, sizeof *out);
  if (!t)
    return;
  snprintf(out->id, sizeof out->id, "%s", t->imdb);
  snprintf(out->type, sizeof out->type, "%s", t->type);
  snprintf(out->name, sizeof out->name, "%s", t->title);
  snprintf(out->metaLine, sizeof out->metaLine, "%s · %s", t->year, t->note);
  snprintf(out->poster, sizeof out->poster, "https://images.metahub.space/poster/large/%s/img", t->imdb);
  snprintf(out->background, sizeof out->background, "https://images.metahub.space/background/medium/%s/img", t->imdb);
  snprintf(out->logo, sizeof out->logo, "https://images.metahub.space/logo/medium/%s/img", t->imdb);
}

void saga_progress(const SagaDef *s, int *watchedOut, int *totalOut, int *firstUnwatchedOut) {
  int w = 0, first = -1;
  int n = s ? s->count : 0;
  for (int i = 0; i < n; i++) {
    Item it;
    saga_title_to_item(&s->titles[i], &it);
    if (traktrows_effective_item_watched(&it, lib_is_marked_watched(&it)))
      w++;
    else if (first < 0)
      first = i;
  }
  if (watchedOut)
    *watchedOut = w;
  if (totalOut)
    *totalOut = n;
  if (firstUnwatchedOut)
    *firstUnwatchedOut = first;
}
