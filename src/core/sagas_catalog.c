/* CUSTOM_FORK: Curated Iconic Film & Series Sagas Catalog (35 Sagas, 231 Live-Verified Titles, Excl. MCU & Zero Anime) */
#include "core/sagas_catalog.h"
#include "core/traktrows.h"
#include <stdio.h>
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
  { "tt3183660", "movie", "Animais Fantásticos e Onde Habitam", "2016", "Mundo Bruxo · 1926" },
  { "tt4123430", "movie", "Animais Fantásticos: Os Crimes de Grindelwald", "2018", "Mundo Bruxo · 1927" },
  { "tt4123432", "movie", "Animais Fantásticos: Os Segredos de Dumbledore", "2022", "Mundo Bruxo · 1932" },
  { "tt0241527", "movie", "Harry Potter e a Pedra Filosofal", "2001", "Ano 1 · Hogwarts" },
  { "tt0295297", "movie", "Harry Potter e a Câmara Secreta", "2002", "Ano 2 · Hogwarts" },
  { "tt0304141", "movie", "Harry Potter e o Prisioneiro de Azkaban", "2004", "Ano 3 · Hogwarts" },
  { "tt0330373", "movie", "Harry Potter e o Cálice de Fogo", "2005", "Ano 4 · Torneio Tribruxo" },
  { "tt0373889", "movie", "Harry Potter e a Ordem da Fênix", "2007", "Ano 5 · Armada de Dumbledore" },
  { "tt0417741", "movie", "Harry Potter e o Enigma do Príncipe", "2009", "Ano 6 · Horcruxes" },
  { "tt0926084", "movie", "Harry Potter e as Relíquias da Morte: Parte 1", "2010", "Ano 7 · A Caçada" },
  { "tt1201607", "movie", "Harry Potter e as Relíquias da Morte: Parte 2", "2011", "Ano 7 · Batalha de Hogwarts" },
};

/* 3. Jogos Vorazes */
static const SagaTitle S_HG[] = {
  { "tt10545296", "movie", "Jogos Vorazes: A Cantiga dos Pássaros e das Serpentes", "2023", "10ª Edição · Prequela" },
  { "tt1392170",  "movie", "Jogos Vorazes", "2012", "74ª Edição · Panem" },
  { "tt1951264",  "movie", "Jogos Vorazes: Em Chamas", "2013", "75ª Edição · Massacre Quaternário" },
  { "tt1951265",  "movie", "Jogos Vorazes: A Esperança — Parte 1", "2014", "Rebelião · Distrito 13" },
  { "tt1951266",  "movie", "Jogos Vorazes: A Esperança — O Final", "2015", "Queda da Capital" },
};

/* 4. Barbie: Clássicos Animados & Live-Action */
static const SagaTitle S_BARBIE[] = {
  { "tt1517268", "movie", "Barbie", "2023", "Live-Action · Greta Gerwig" },
  { "tt0288441", "movie", "Barbie em O Quebra-Nozes", "2001", "Clássico Animado" },
  { "tt0313255", "movie", "Barbie como Rapunzel", "2002", "Clássico Animado" },
  { "tt0383206", "movie", "Barbie: Lago dos Cisnes", "2003", "Clássico Animado" },
  { "tt0426955", "movie", "Barbie em A Princesa e a Plebeia", "2004", "Clássico Favorito" },
  { "tt0450982", "movie", "Barbie: Fairytopia", "2005", "Clássico Animado" },
  { "tt0859594", "movie", "Barbie em As 12 Princesas Bailarinas", "2006", "Clássico Animado" },
  { "tt1092053", "movie", "Barbie em A Princesa da Ilha", "2007", "Clássico Animado" },
  { "tt1294138", "movie", "Barbie e o Castelo de Diamante", "2008", "Clássico Favorito" },
  { "tt2066832", "movie", "Barbie: Escola de Princesas", "2011", "Clássico Favorito" },
  { "tt2396690", "movie", "Barbie: A Princesa e a Pop Star", "2012", "Clássico Musical" },
  { "tt2946582", "movie", "Barbie: Mariposa e a Princesa Fairy", "2013", "Clássico Animado" },
  { "tt3921852", "movie", "Barbie e o Portal Secreto", "2014", "Clássico Animado" },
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

/* 6. DC: Snyderverse (DCEU) */
static const SagaTitle S_SNYDER[] = {
  { "tt0451279",  "movie",  "Mulher-Maravilha", "2017", "1918 · Primeira Guerra" },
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
  { "tt0439572",  "movie",  "The Flash", "2023", "Flashpoint · Multiverso" },
  { "tt9362930",  "movie",  "Besouro Azul", "2023", "Jaime Reyes" },
};

/* 7. DCU (Novo Universo James Gunn) */
static const SagaTitle S_DCU[] = {
  { "tt6334354",  "movie",  "O Esquadrão Suicida", "2021", "Prólogo Canônico" },
  { "tt13146488", "series", "Pacificador", "2022–", "Prólogo & Capítulo 1" },
  { "tt26545355", "series", "Comando das Criaturas", "2024–", "DCU · Abertura Oficial" },
  { "tt5950044",  "movie",  "Superman", "2025", "DCU · Capítulo 1: Deuses e Monstros" },
};

/* 8. DC: Cavaleiro das Trevas & Gotham */
static const SagaTitle S_GOTHAM[] = {
  { "tt0372784",  "movie",  "Batman Begins", "2005", "Trilogia Nolan · Origem" },
  { "tt0468569",  "movie",  "Batman: O Cavaleiro das Trevas", "2008", "Trilogia Nolan · Obra-Prima" },
  { "tt1345836",  "movie",  "Batman: O Cavaleiro das Trevas Ressurge", "2012", "Trilogia Nolan · Final" },
  { "tt7286456",  "movie",  "Coringa", "2019", "Gotham · Elseworlds" },
  { "tt1877830",  "movie",  "Batman (The Batman)", "2022", "Universo Matt Reeves" },
  { "tt15435876", "series", "Pinguim", "2024", "Universo Matt Reeves · Série" },
};

/* 9. Animações DC (Clássicos & Universo Animado) */
static const SagaTitle S_DCANIM[] = {
  { "tt0103359",  "series", "Batman: A Série Animada", "1992–1995", "DCAU · Clássico Absoluto" },
  { "tt0106364",  "movie",  "Batman: A Máscara do Fantasma", "1993", "DCAU · Obra-Prima" },
  { "tt0275137",  "series", "Liga da Justiça", "2001–2004", "DCAU · Série Clássica" },
  { "tt6025022",  "series", "Liga da Justiça Sem Limites", "2004–2006", "DCAU · Expansão" },
  { "tt0343314",  "series", "Os Jovens Titãs", "2003–2006", "Série Animada Clássica" },
  { "tt1641384",  "series", "Justiça Jovem", "2010–2022", "Série Animada Aclamada" },
  { "tt1569923",  "movie",  "Batman Contra o Capuz Vermelho", "2010", "Filme Animado · Favorito" },
  { "tt1672723",  "movie",  "Batman: Ano Um", "2011", "Frank Miller · Adaptação" },
  { "tt2313197",  "movie",  "Batman: O Cavaleiro das Trevas — Parte 1", "2012", "Frank Miller · Parte 1" },
  { "tt2166834",  "movie",  "Batman: O Cavaleiro das Trevas — Parte 2", "2013", "Frank Miller · Parte 2" },
  { "tt2820466",  "movie",  "Liga da Justiça: Ponto de Ignição", "2013", "Flashpoint · Início DCAMU" },
  { "tt4853102",  "movie",  "Batman: A Piada Mortal", "2016", "Alan Moore · Adaptação" },
  { "tt11079148", "movie",  "Liga da Justiça Sombria: Guerra de Apokolips", "2020", "Final Épico do DCAMU" },
};

/* 10. Star Wars: Saga Skywalker & Séries Canônicas */
static const SagaTitle S_SW[] = {
  { "tt0120915",  "movie",  "Star Wars: Episódio I — A Ameaça Fantasma", "1999", "32 ABY · República" },
  { "tt0121765",  "movie",  "Star Wars: Episódio II — Ataque dos Clones", "2002", "22 ABY · Guerras Clônicas" },
  { "tt0458290",  "series", "Star Wars: The Clone Wars", "2008–2020", "22–19 ABY · Animação Canônica" },
  { "tt0121766",  "movie",  "Star Wars: Episódio III — A Vingança dos Sith", "2005", "19 ABY · Queda Jedi" },
  { "tt12708542", "series", "Star Wars: The Bad Batch", "2021–2024", "19–18 ABY · Era Imperial" },
  { "tt8466564",  "series", "Obi-Wan Kenobi", "2022", "9 ABY · Era Imperial" },
  { "tt9253284",  "series", "Andor", "2022–2025", "5–0 ABY · Origem da Rebelião" },
  { "tt3748528",  "movie",  "Rogue One: Uma História Star Wars", "2016", "0 ABY · Planos da Estrela da Morte" },
  { "tt0076759",  "movie",  "Star Wars: Episódio IV — Uma Nova Esperança", "1977", "0 ABY · Trilogia Original" },
  { "tt0080684",  "movie",  "Star Wars: Episódio V — O Império Contra-Ataca", "1980", "3 DBY · Trilogia Original" },
  { "tt0086190",  "movie",  "Star Wars: Episódio VI — O Retorno de Jedi", "1983", "4 DBY · Trilogia Original" },
  { "tt8111088",  "series", "The Mandalorian", "2019–2023", "9 DBY · Nova República" },
  { "tt13622776", "series", "Ahsoka", "2023", "9 DBY · Nova República" },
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

/* 22. 007 — Era Daniel Craig */
static const SagaTitle S_007[] = {
  { "tt0381061", "movie", "007 — Cassino Royale", "2006", "Licença para Matar" },
  { "tt0830515", "movie", "007 — Quantum of Solace", "2008", "Continuação Direta" },
  { "tt1074638", "movie", "007 — Operação Skyfall", "2012", "50 Anos de Bond" },
  { "tt2379713", "movie", "007 Contra Spectre", "2015", "A Organização" },
  { "tt2382320", "movie", "007 — Sem Tempo para Morrer", "2021", "Despedida de Craig" },
};

/* 23. Planeta dos Macacos (Saga Moderna) */
static const SagaTitle S_APES[] = {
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
  { "tt0892769",  "movie", "Como Treinar o Seu Dragão", "2010", "Berk · Parte 1" },
  { "tt1646971",  "movie", "Como Treinar o Seu Dragão 2", "2014", "Berk · Parte 2" },
  { "tt2386490",  "movie", "Como Treinar o Seu Dragão 3", "2019", "O Mundo Escondido" },
  { "tt26743210", "movie", "Como Treinar o Seu Dragão (Live-Action)", "2025", "Releitura Live-Action" },
};

/* 27. Clássicos & Franquias Pixar */
static const SagaTitle S_PIXAR[] = {
  { "tt0114709",  "movie", "Toy Story", "1995", "Toy Story · 1" },
  { "tt0120363",  "movie", "Toy Story 2", "1999", "Toy Story · 2" },
  { "tt0435761",  "movie", "Toy Story 3", "2010", "Toy Story · 3" },
  { "tt1979376",  "movie", "Toy Story 4", "2019", "Toy Story · 4" },
  { "tt1453405",  "movie", "Universidade Monstros", "2013", "Monstros · Prequela" },
  { "tt0198781",  "movie", "Monstros S.A.", "2001", "Monstros · Clássico" },
  { "tt0266543",  "movie", "Procurando Nemo", "2003", "Oceano · 1" },
  { "tt2277860",  "movie", "Procurando Dory", "2016", "Oceano · 2" },
  { "tt0317705",  "movie", "Os Incríveis", "2004", "Família Pêra · 1" },
  { "tt3606756",  "movie", "Os Incríveis 2", "2018", "Família Pêra · 2" },
  { "tt0317219",  "movie", "Carros", "2006", "Radiator Springs · 1" },
  { "tt1216475",  "movie", "Carros 2", "2011", "Corrida Mundial · 2" },
  { "tt3606752",  "movie", "Carros 3", "2017", "Copa Pistão · 3" },
  { "tt2096673",  "movie", "Divertida Mente", "2015", "Emoções · 1" },
  { "tt22022452", "movie", "Divertida Mente 2", "2024", "Emoções · 2" },
};

/* 28. A Era do Gelo */
static const SagaTitle S_ICEAGE[] = {
  { "tt0268380", "movie", "A Era do Gelo", "2002", "Capítulo 1" },
  { "tt0438097", "movie", "A Era do Gelo 2: O Degelo", "2006", "Capítulo 2" },
  { "tt1080016", "movie", "A Era do Gelo 3: Despertar dos Dinossauros", "2009", "Capítulo 3" },
  { "tt1667889", "movie", "A Era do Gelo 4", "2012", "Capítulo 4" },
  { "tt3416828", "movie", "A Era do Gelo: O Big Bang", "2016", "Capítulo 5" },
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

/* 36. Clássicos TV Cultura & TV Futura (18 Clássicos Nostálgicos) */
static const SagaTitle S_CULTURA[] = {
  { "tt0100366", "series", "Pingu", "1980–2006", "TV Cultura · Stop-Motion Clássico" },
  { "tt0156200", "series", "Babar", "1989–2000", "TV Cultura · Clássico Animado" },
  { "tt0300815", "series", "Mundo da Lua", "1990–1992", "TV Cultura · Lucas Silva e Silva" },
  { "tt0101084", "series", "Doug", "1991–1994", "TV Cultura · Clássico dos Anos 90" },
  { "tt0179552", "series", "As Aventuras de Tintim", "1991–1992", "TV Cultura · Clássico Europeu" },
  { "tt0155445", "series", "Rupert", "1991–1997", "TV Cultura · Clássico Calmo" },
  { "tt0106367", "series", "O Mundo de Beakman", "1992–1997", "TV Cultura · Ciência Divertida" },
  { "tt0331732", "series", "Castelo Rá-Tim-Bum", "1994–1997", "TV Cultura · Obra-Prima Brasileira" },
  { "tt0245637", "series", "O Pequeno Urso", "1995–2003", "TV Cultura · Clássico Acolhedor" },
  { "tt0473573", "series", "Cocoricó", "1996–2013", "TV Cultura · Fazenda do Júlio" },
  { "tt0169414", "series", "Arthur", "1996–2022", "TV Cultura · Clássico Educativo" },
  { "tt0262153", "series", "Caillou", "1997–2010", "TV Cultura · Clássico Infantil" },
  { "tt5480832", "series", "Turma da Mônica", "1997–", "Clássico Nacional · Mauricio de Sousa" },
  { "tt0233041", "series", "Clifford, o Gigante Cão Vermelho", "2000–2003", "TV Cultura & Futura" },
  { "tt0309141", "series", "Cyberchase", "2002–", "TV Cultura · Matemática & Aventura" },
  { "tt1432142", "series", "Peixonauta", "2009–2015", "Animação Brasileira · Clássico" },
  { "tt6574360", "series", "Irmão do Jorel", "2012–", "Animação Brasileira · Cult" },
  { "tt6428704", "series", "O Show da Luna!", "2014–", "Animação Brasileira · Descobertas" },
};

/* 37. Desenhos Clássicos de Baixo Estímulo (Calmos / Low-Stimulation) */
static const SagaTitle S_LOWSTIM[] = {
  { "tt0100366", "series", "Pingu", "1980–2006", "Ritmo Calmo · Stop-Motion" },
  { "tt0156200", "series", "Babar", "1989–2000", "Ritmo Suave · Aquarela" },
  { "tt0155445", "series", "Rupert", "1991–1997", "Ritmo Calmo · Histórias Clássicas" },
  { "tt0245637", "series", "O Pequeno Urso", "1995–2003", "Referência em Baixo Estímulo" },
  { "tt0203254", "series", "Franklin", "1997–2004", "Ritmo Gentil · Natureza" },
  { "tt0260628", "series", "Kipper", "1997–2000", "Ultra Calmo · Cores Suaves" },
  { "tt0173664", "series", "Urso na Casa Azul", "1997–2006", "Acolhedor · Musical Suave" },
  { "tt1176301", "series", "Maisy", "1999–2007", "Minimalista · Fundo Limpo" },
  { "tt1614180", "series", "Miffy e Seus Amigos", "2003–2007", "Baixíssimo Estímulo · Stop-Motion" },
  { "tt0487813", "series", "Charlie e Lola", "2005–2008", "Criativo · Ritmo Gentil" },
  { "tt2014553", "series", "Daniel Tigre", "2012–", "Educação Emocional · Calmo" },
  { "tt3070014", "series", "Sarah & Duck", "2013–2017", "Ultra Tranquilo · Poético" },
  { "tt2948562", "series", "Tumble Leaf", "2013–2019", "Stop-Motion · Descoberta Calma" },
  { "tt3590338", "series", "Puffin Rock", "2015–2016", "Obra-Prima Calma · Cartoon Saloon" },
  { "tt7678620", "series", "Bluey", "2018–", "Afetivo · Brincadeira em Família" },
  { "tt13206602","series", "The Snoopy Show", "2021–", "Clássico Peanuts · Ritmo Suave" },
  { "tt2197822", "series", "Sapo e Sapão", "2023–", "Aquarela · Baixíssimo Estímulo" },
};

/* 38. Clássicos Cartoon Network (20 Obras Inesquecíveis) */
static const SagaTitle S_CN[] = {
  { "tt0115157", "series", "O Laboratório de Dexter", "1996–2003", "Era de Ouro · Cartoon Cartoons" },
  { "tt0118360", "series", "Johnny Bravo", "1997–2004", "Era de Ouro · Cartoon Cartoons" },
  { "tt0118289", "series", "A Vaca e o Frango", "1997–1999", "Era de Ouro · Cartoon Cartoons" },
  { "tt0175058", "series", "As Meninas Superpoderosas", "1998–2005", "Clássico Absoluto · Townsville" },
  { "tt0184111", "series", "Du, Dudu e Edu", "1999–2009", "Clássico · Beco sem Saída" },
  { "tt0220880", "series", "Coragem, o Cão Covarde", "1999–2002", "Clássico Cult · Lugar Nenhum" },
  { "tt0278238", "series", "Samurai Jack", "2001–2017", "Obra-Prima · Genndy Tartakovsky" },
  { "tt0292800", "series", "As Terríveis Aventuras de Billy e Mandy", "2001–2007", "Clássico · Comédia Sombria" },
  { "tt0312109", "series", "KND: A Turma do Bairro", "2002–2008", "Clássico · Aventura" },
  { "tt0343314", "series", "Os Jovens Titãs", "2003–2006", "Clássico · Ação & Humor" },
  { "tt0419326", "series", "A Mansão Foster para Amigos Imaginários", "2004–2009", "Clássico · Craig McCracken" },
  { "tt0760437", "series", "Ben 10 (Clássico)", "2005–2008", "Clássico · Omnitrix" },
  { "tt1140100", "series", "Chowder", "2007–2010", "Clássico · Comédia Criativa" },
  { "tt1178180", "series", "As Trapalhadas de Flapjack", "2008–2010", "Clássico Cult · Porto Tempestade" },
  { "tt1305826", "series", "Hora de Aventura", "2010–2018", "Era Moderna · Terra de Ooo" },
  { "tt1710308", "series", "Apenas um Show", "2010–2017", "Era Moderna · Mordecai & Rigby" },
  { "tt1942683", "series", "O Incrível Mundo de Gumball", "2011–2019", "Era Moderna · Comédia Brilhante" },
  { "tt3061046", "series", "Steven Universo", "2013–2019", "Era Moderna · Crystal Gems" },
  { "tt3061050", "series", "Clarêncio, o Otimista", "2013–2018", "Era Moderna · Nostalgia Infantil" },
  { "tt3718778", "series", "O Segredo Além do Jardim", "2014", "Minissérie Obra-Prima" },
};

/* 39. Clássicos Hanna-Barbera & Animação Retrô (15 Clássicos) */
static const SagaTitle S_HB[] = {
  { "tt0184175", "series", "Pica-Pau (Clássico)", "1957–1977", "Clássico Absoluto da TV" },
  { "tt0053502", "series", "Os Flintstones", "1960–1966", "Hanna-Barbera · Bedrock" },
  { "tt0054572", "series", "Manda-Chuva", "1961–1962", "Hanna-Barbera · Clássico" },
  { "tt0255768", "series", "Zé Colmeia", "1961–1962", "Hanna-Barbera · Jellystone" },
  { "tt0055683", "series", "Os Jetsons", "1962–1987", "Hanna-Barbera · Futuro Retrô" },
  { "tt37522729","series", "Tom e Jerry", "1965–", "Clássico Imortal" },
  { "tt0122365", "series", "Corrida Maluca", "1968–1969", "Hanna-Barbera · Dick Vigarista" },
  { "tt0063939", "series", "A Pantera Cor-de-Rosa", "1969–1976", "Clássico · Humor Visual" },
  { "tt0081933", "series", "Os Smurfs", "1981–1989", "Hanna-Barbera · Anos 80" },
  { "tt0085011", "series", "Caverna do Dragão", "1983–1985", "Clássico Lendário no Brasil" },
  { "tt0126158", "series", "He-Man e os Defensores do Universo", "1983–1985", "Clássico Anos 80 · Eternia" },
  { "tt0085033", "series", "Inspetor Bugiganga", "1983–1986", "Clássico Anos 80" },
  { "tt0088631", "series", "ThunderCats", "1985–1989", "Clássico Anos 80 · Terceiro Mundo" },
  { "tt0092345", "series", "DuckTales (Clássico)", "1987–1990", "Tio Patinhas · Clássico Disney" },
  { "tt1726839", "series", "O Show dos Looney Tunes", "2011–2014", "Pernalonga & Patolino" },
};

/* 40. Clássicos Nickelodeon & Disney Channel (14 Séries) */
static const SagaTitle S_NICK[] = {
  { "tt0101188", "series", "Rugrats: Os Anjinhos", "1991–2004", "Nickelodeon · Clássico 90s" },
  { "tt0106115", "series", "A Vida Moderna de Rocko", "1993–1996", "Nickelodeon · Clássico 90s" },
  { "tt0115200", "series", "Hey Arnold!", "1996–2004", "Nickelodeon · Obra-Prima 90s" },
  { "tt0126170", "series", "Hora do Recreio (Recess)", "1997–2001", "Disney · Clássico Escolar" },
  { "tt0154061", "series", "CatDog", "1998–2005", "Nickelodeon · Clássico" },
  { "tt0206512", "series", "Bob Esponja Calça Quadrada", "1999–", "Nickelodeon · Fenda do Biquíni" },
  { "tt0235918", "series", "Os Padrinhos Mágicos", "2001–2017", "Nickelodeon · Cosmo & Wanda" },
  { "tt0320808", "series", "As Aventuras de Jimmy Neutron", "2002–2006", "Nickelodeon · Clássico 2000s" },
  { "tt0278866", "series", "Kim Possible", "2002–2007", "Disney Channel · Clássico" },
  { "tt0366005", "series", "Danny Phantom", "2003–2007", "Nickelodeon · Ação Animada" },
  { "tt0852863", "series", "Phineas e Ferb", "2007–", "Disney Channel · Clássico" },
  { "tt1865718", "series", "Gravity Falls", "2012–2016", "Disney · Mistério Obra-Prima" },
  { "tt8050740", "series", "Amphibia", "2019–2022", "Disney · Aventura Moderna" },
  { "tt8050756", "series", "A Casa Coruja (The Owl House)", "2020–2023", "Disney · Fantasia Moderna" },
};

/* 41. Clássicos Disney (Animações Clássicas 2D & Musicais) */
static const SagaTitle S_DISNEY2D[] = {
  { "tt0097757", "movie", "A Pequena Sereia", "1989", "Renascença Disney" },
  { "tt0101414", "movie", "A Bela e a Fera", "1991", "Renascença Disney · Obra-Prima" },
  { "tt0103639", "movie", "Aladdin", "1992", "Renascença Disney" },
  { "tt0110357", "movie", "O Rei Leão", "1994", "Clássico Absoluto" },
  { "tt0119282", "movie", "Hércules", "1997", "Renascença Disney" },
  { "tt0120762", "movie", "Mulan", "1998", "Renascença Disney" },
  { "tt0120855", "movie", "Tarzan", "1999", "Renascença Disney" },
  { "tt0120917", "movie", "A Nova Onda do Imperador", "2000", "Comédia Cult Disney" },
  { "tt0230011", "movie", "Atlantis: O Reino Perdido", "2001", "Aventura 2D" },
  { "tt0275847", "movie", "Lilo & Stitch", "2002", "Clássico Emocionante" },
  { "tt0133240", "movie", "Planeta do Tesouro", "2002", "Aventura Sci-Fi 2D" },
  { "tt0328880", "movie", "Irmão Urso", "2003", "Clássico 2D" },
  { "tt0780521", "movie", "A Princesa e o Sapo", "2009", "Clássico 2D · Nova Orleans" },
  { "tt0398286", "movie", "Enrolados", "2010", "Musical Disney" },
  { "tt2294629", "movie", "Frozen: Uma Aventura Congelante", "2013", "Musical Disney" },
};

/* 42. Alien: Cronologia Completa */
static const SagaTitle S_ALIEN[] = {
  { "tt1446714",  "movie", "Prometheus", "2012", "Ano 2093 · Origem" },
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

/* 44. O Exterminador do Futuro */
static const SagaTitle S_TERM[] = {
  { "tt0088247", "movie", "O Exterminador do Futuro", "1984", "Clássico · James Cameron" },
  { "tt0103064", "movie", "O Exterminador do Futuro 2: O Julgamento Final", "1991", "Obra-Prima Sci-Fi" },
};

#define ARR_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const SagaDef SAGAS[] = {
  { "lotr",     "Terra-Média: Senhor dos Anéis & Hobbit", "Os 6 épicos de Peter Jackson + A Guerra dos Rohirrim em ordem cronológica", "tt0120737", SAGA_CAT_FANTASY,   ARR_LEN(S_LOTR),     S_LOTR },
  { "hp",       "Mundo Bruxo: Harry Potter",              "Animais Fantásticos e os 8 filmes de Hogwarts em ordem cronológica",        "tt0241527", SAGA_CAT_FANTASY,   ARR_LEN(S_HP),       S_HP },
  { "hg",       "Jogos Vorazes",                          "Da Cantiga dos Pássaros e das Serpentes até a queda da Capital",            "tt1392170", SAGA_CAT_FANTASY,   ARR_LEN(S_HG),       S_HG },
  { "barbie",   "Barbie: Clássicos & Live-Action",        "Barbie (2023) e os 12 filmes clássicos animados mais amados",               "tt1517268", SAGA_CAT_ANIMATION, ARR_LEN(S_BARBIE),   S_BARBIE },
  { "scooby",   "Scooby-Doo: Coleção Completa",           "27 séries clássicas, filmes animados cult, Mistério S/A e live-actions",    "tt0267913", SAGA_CAT_ANIMATION, ARR_LEN(S_SCOOBY),   S_SCOOBY },
  { "cultura",  "Clássicos TV Cultura & TV Futura",       "Castelo Rá-Tim-Bum, Mundo da Lua, Cocoricó, Pingu, Doug, Tintim e mais",    "tt0331732", SAGA_CAT_ANIMATION, ARR_LEN(S_CULTURA),  S_CULTURA },
  { "lowstim",  "Desenhos Clássicos de Baixo Estímulo",   "O Pequeno Urso, Pingu, Franklin, Kipper, Bluey, Puffin Rock e mais",        "tt0245637", SAGA_CAT_ANIMATION, ARR_LEN(S_LOWSTIM),  S_LOWSTIM },
  { "cn",       "Clássicos Cartoon Network",              "Dexter, Meninas Superpoderosas, Coragem, Ben 10, Hora de Aventura e mais",  "tt0115157", SAGA_CAT_ANIMATION, ARR_LEN(S_CN),       S_CN },
  { "hb",       "Hanna-Barbera & Animação Retrô",         "Tom e Jerry, Flintstones, Jetsons, Pica-Pau, Caverna do Dragão e Smurfs",   "tt0053502", SAGA_CAT_ANIMATION, ARR_LEN(S_HB),       S_HB },
  { "nick",     "Clássicos Nickelodeon & Disney Channel", "Bob Esponja, Rugrats, Hey Arnold!, Padrinhos Mágicos, Phineas e Gravity",   "tt0206512", SAGA_CAT_ANIMATION, ARR_LEN(S_NICK),     S_NICK },
  { "disney2d", "Clássicos Disney (Animações 2D)",        "O Rei Leão, A Bela e a Fera, Aladdin, Mulan, Tarzan, Lilo & Stitch e mais", "tt0110357", SAGA_CAT_ANIMATION, ARR_LEN(S_DISNEY2D), S_DISNEY2D },
  { "snyder",   "DC: Snyderverse (DCEU)",                 "Homem de Aço, Batman vs Superman, Snyder Cut, Mulher-Maravilha e Aquaman",  "tt12361974",SAGA_CAT_ACTION,    ARR_LEN(S_SNYDER),   S_SNYDER },
  { "dcu",      "DCU: Novo Universo (James Gunn)",        "Comando das Criaturas, Superman (2025), O Esquadrão Suicida e Pacificador",   "tt5950044", SAGA_CAT_ACTION,    ARR_LEN(S_DCU),      S_DCU },
  { "gotham",   "DC: Cavaleiro das Trevas & Gotham",      "Trilogia Nolan, The Batman, Pinguim e Coringa",                             "tt0468569", SAGA_CAT_ACTION,    ARR_LEN(S_GOTHAM),   S_GOTHAM },
  { "dcanim",   "Animações DC (Clássicos & DCAU)",        "Batman TAS, Liga da Justiça, Capuz Vermelho, Flashpoint e Jovens Titãs",    "tt2820466", SAGA_CAT_ANIMATION, ARR_LEN(S_DCANIM),   S_DCANIM },
  { "sw",       "Star Wars: Saga Skywalker",              "Os 9 episódios principais, Rogue One, Andor, Clone Wars e Mandalorian",       "tt0080684", SAGA_CAT_ACTION,    ARR_LEN(S_SW),       S_SW },
  { "bb",       "Breaking Bad & Better Call Saul",        "O universo completo de Albuquerque em ordem cronológica",                   "tt0903747", SAGA_CAT_CLASSICS,  ARR_LEN(S_BB),       S_BB },
  { "got",      "Mundo de Westeros",                      "A Casa do Dragão e Game of Thrones em ordem cronológica",                   "tt0944947", SAGA_CAT_FANTASY,   ARR_LEN(S_GOT),      S_GOT },
  { "dune",     "Duna",                                   "A saga épica de Arrakis nos cinemas e na série A Profecia",                 "tt15239678",SAGA_CAT_ACTION,    ARR_LEN(S_DUNE),     S_DUNE },
  { "potc",     "Piratas do Caribe",                      "Todas as aventuras do Capitão Jack Sparrow pelos sete mares",               "tt0325980", SAGA_CAT_FANTASY,   ARR_LEN(S_POTC),     S_POTC },
  { "jp",       "Jurassic Park & Jurassic World",         "Da Ilha Nublar original até o novo capítulo Recomeço",                      "tt0107290", SAGA_CAT_ACTION,    ARR_LEN(S_JP),       S_JP },
  { "ff",       "Velozes e Furiosos",                     "A saga da família Toretto na ordem cronológica oficial",                    "tt1596343", SAGA_CAT_ACTION,    ARR_LEN(S_FF),       S_FF },
  { "mi",       "Missão: Impossível",                     "Todas as missões de Ethan Hunt de 1996 até O Acerto Final",                 "tt4912910", SAGA_CAT_ACTION,    ARR_LEN(S_MI),       S_MI },
  { "jw",       "John Wick",                              "Os 4 capítulos de Baba Yaga + Bailarina no universo Continental",           "tt10366206",SAGA_CAT_ACTION,    ARR_LEN(S_JW),       S_JW },
  { "matrix",   "Matrix",                                 "A quadrilogia cyberpunk que redefiniu a ficção científica",                 "tt0133093", SAGA_CAT_ACTION,    ARR_LEN(S_MAT),      S_MAT },
  { "alien",    "Alien: Cronologia Completa",             "De Prometheus e Covenant até Alien, Romulus e Aliens em ordem cronológica", "tt0078748", SAGA_CAT_ACTION,    ARR_LEN(S_ALIEN),    S_ALIEN },
  { "term",     "O Exterminador do Futuro",               "Os dois clássicos definitivos de ficção científica de James Cameron",       "tt0103064", SAGA_CAT_ACTION,    ARR_LEN(S_TERM),     S_TERM },
  { "rocky",    "Rocky & Creed: Saga Completa",           "A jornada inspiradora de Rocky Balboa até a trilogia Creed",                "tt0075148", SAGA_CAT_CLASSICS,  ARR_LEN(S_ROCKY),    S_ROCKY },
  { "bttf",     "De Volta para o Futuro",                 "A trilogia definitiva de viagens no tempo com Marty e Doc Brown",           "tt0088763", SAGA_CAT_CLASSICS,  ARR_LEN(S_BTTF),     S_BTTF },
  { "ij",       "Indiana Jones",                          "As 5 aventuras arqueológicas do Dr. Jones em ordem cronológica",            "tt0082971", SAGA_CAT_CLASSICS,  ARR_LEN(S_IJ),       S_IJ },
  { "007",      "007 — Era Daniel Craig",                 "O arco contínuo completo de James Bond de Cassino Royale a Sem Tempo",      "tt1074638", SAGA_CAT_ACTION,    ARR_LEN(S_007),      S_007 },
  { "apes",     "Planeta dos Macacos",                    "A aclamada saga moderna da origem de César até O Reinado",                  "tt2103281", SAGA_CAT_ACTION,    ARR_LEN(S_APES),     S_APES },
  { "avatar",   "Avatar (Pandora)",                       "A épica jornada de James Cameron em Pandora",                               "tt1630029", SAGA_CAT_ACTION,    ARR_LEN(S_AVP),      S_AVP },
  { "shrek",    "Shrek & Gato de Botas",                  "Do pântano de Tão Tão Distante até O Último Pedido",                        "tt0298148", SAGA_CAT_ANIMATION, ARR_LEN(S_SHREK),    S_SHREK },
  { "httyd",    "Como Treinar o Seu Dragão",              "Soluço e Banguela na trilogia animada + releitura live-action",             "tt0892769", SAGA_CAT_ANIMATION, ARR_LEN(S_HTTYD),    S_HTTYD },
  { "pixar",    "Clássicos & Franquias Pixar",            "Toy Story, Monstros S.A., Nemo, Os Incríveis, Carros e Divertida Mente",    "tt0435761", SAGA_CAT_ANIMATION, ARR_LEN(S_PIXAR),    S_PIXAR },
  { "iceage",   "A Era do Gelo",                          "Todas as aventuras de Manny, Sid, Diego e Scrat",                           "tt0268380", SAGA_CAT_ANIMATION, ARR_LEN(S_ICEAGE),   S_ICEAGE },
  { "minions",  "Meu Malvado Favorito & Minions",         "Gru, as meninas e os Minions em ordem cronológica",                         "tt1323594", SAGA_CAT_ANIMATION, ARR_LEN(S_MINIONS),  S_MINIONS },
  { "atla",     "Avatar: A Lenda de Aang & Korra",        "Os dobradores dos quatro elementos nas animações originais e live-action",  "tt0417299", SAGA_CAT_ANIMATION, ARR_LEN(S_ATLA),     S_ATLA },
  { "conj",     "Universo Invocação do Mal",              "Os casos dos Warren, Annabelle e A Freira em ordem cronológica",            "tt1457767", SAGA_CAT_CLASSICS,  ARR_LEN(S_CONJ),     S_CONJ },
  { "mafia",    "Poderoso Chefão & Clássicos da Máfia",   "Trilogia Corleone, Bons Companheiros, Scarface e Família Soprano",          "tt0068646", SAGA_CAT_CLASSICS,  ARR_LEN(S_MAFIA),    S_MAFIA },
  { "twilight", "Crepúsculo",                             "A saga completa de Bella, Edward e Jacob em Forks",                         "tt1099212", SAGA_CAT_FANTASY,   ARR_LEN(S_TWILIGHT), S_TWILIGHT },
  { "narnia",   "As Crônicas de Nárnia",                  "A trilogia mágica através do guarda-roupa até o Peregrino da Alvorada",     "tt0363771", SAGA_CAT_FANTASY,   ARR_LEN(S_NARNIA),   S_NARNIA },
  { "kfp",      "Kung Fu Panda",                          "Todas as aventuras de Po e os Cinco Furiosos no Vale da Paz",               "tt0441773", SAGA_CAT_ANIMATION, ARR_LEN(S_KFP),      S_KFP },
};

int sagas_count(void) {
  return ARR_LEN(SAGAS);
}

const SagaDef *sagas_get(int idx) {
  if (idx < 0 || idx >= ARR_LEN(SAGAS))
    return NULL;
  return &SAGAS[idx];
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
