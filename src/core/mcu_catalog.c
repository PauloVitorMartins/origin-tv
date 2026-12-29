/* CUSTOM_FORK: Prime Collection #1 — Curated & Chronologically Audited Marvel / MCU Multiverse Catalog (2000–2026) */
#include "core/mcu_catalog.h"
#include "core/traktrows.h"
#include <stdio.h>
#include <string.h>

/* All 96 entries verified live against Cinemeta IMDb IDs (2000–2026).
   Excludes Sony Spider-Man-less SSU (Venom 1-3, Morbius, Madame Web, Kraven) & universally panned entries
   (Fant4stic 2015, Inhumans, Helstrom, New Mutants, Elektra, Ghost Rider 2, Punisher War Zone, X-Men Origins, Dark Phoenix).
   Logan (set in 2029) is placed immediately before Deadpool & Wolverine to keep marathon viewing spoiler-free! */
static const McuEntry MCU_CATALOG[] = {
  { "tt13968252", "series", "Eyes of Wakanda", "2025", "Antiguidade–Séc. XIX", "Terra-616", "História de Wakanda · Fase 5", MCU_FLAG_MAIN },
  { "tt0458339",  "movie",  "Capitão América: O Primeiro Vingador", "2011", "1943–1945", "Terra-616", "Saga do Infinito · Fase 1", MCU_FLAG_MAIN },
  { "tt3475734",  "series", "Agente Carter", "2015–2016", "1946–1947", "Terra-616", "Pós-Guerra · Origem da S.H.I.E.L.D.", MCU_FLAG_MAIN },
  { "tt1270798",  "movie",  "X-Men: Primeira Classe", "2011", "1962", "Terra-10005", "Saga X-Men (Fox)", MCU_FLAG_MULTI },
  { "tt10676052", "movie",  "Quarteto Fantástico: Primeiros Passos", "2025", "Anos 1960 (Alt.)", "Terra-828", "Saga do Multiverso · Fase 6", MCU_FLAG_BRIDGE },
  { "tt1877832",  "movie",  "X-Men: Dias de Um Futuro Esquecido", "2014", "1973 / 2023", "Terra-10005", "Ruptura Temporal · X-Men", MCU_FLAG_MULTI },
  { "tt3385516",  "movie",  "X-Men: Apocalipse", "2016", "1983", "Terra-10005", "Linha Revisada · X-Men", MCU_FLAG_MULTI },
  { "tt4154664",  "movie",  "Capitã Marvel", "2019", "1995", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt16026746", "series", "X-Men '97", "2024", "1997", "Terra-92131", "Animação Multiverso", MCU_FLAG_MULTI },
  { "tt0120903",  "movie",  "X-Men: O Filme", "2000", "2000", "Terra-10005", "Trilogia Clássica X-Men", MCU_FLAG_MULTI },
  { "tt0187738",  "movie",  "Blade II", "2002", "2002", "Terra-26320", "Legado Blade", MCU_FLAG_MULTI },
  { "tt0145487",  "movie",  "Homem-Aranha", "2002", "2002", "Terra-96283", "Trilogia Sam Raimi", MCU_FLAG_MULTI },
  { "tt0290334",  "movie",  "X-Men 2", "2003", "2003", "Terra-10005", "Trilogia Clássica X-Men", MCU_FLAG_MULTI },
  { "tt0286716",  "movie",  "Hulk", "2003", "2003", "Terra-400083", "Clássicos Marvel 2000s", MCU_FLAG_MULTI },
  { "tt0287978",  "movie",  "Demolidor: O Homem Sem Medo", "2003", "2003", "Terra-701306", "Clássicos Marvel 2000s", MCU_FLAG_MULTI },
  { "tt0330793",  "movie",  "O Justiceiro", "2004", "2004", "Terra-58732", "Clássicos Marvel 2000s", MCU_FLAG_MULTI },
  { "tt0359013",  "movie",  "Blade: Trinity", "2004", "2004", "Terra-26320", "Legado Blade", MCU_FLAG_MULTI },
  { "tt0316654",  "movie",  "Homem-Aranha 2", "2004", "2004", "Terra-96283", "Trilogia Sam Raimi", MCU_FLAG_MULTI },
  { "tt0120667",  "movie",  "Quarteto Fantástico", "2005", "2005", "Terra-121698", "Clássicos Fox", MCU_FLAG_MULTI },
  { "tt0376994",  "movie",  "X-Men: O Confronto Final", "2006", "2006", "Terra-10005", "Trilogia Clássica X-Men", MCU_FLAG_MULTI },
  { "tt0259324",  "movie",  "Motoqueiro Fantasma", "2007", "2007", "Terra-121347", "Clássicos Marvel 2000s", MCU_FLAG_MULTI },
  { "tt0413300",  "movie",  "Homem-Aranha 3", "2007", "2007", "Terra-96283", "Trilogia Sam Raimi", MCU_FLAG_MULTI },
  { "tt0486576",  "movie",  "Quarteto Fantástico e o Surfista Prateado", "2007", "2007", "Terra-121698", "Clássicos Fox", MCU_FLAG_MULTI },
  { "tt0371746",  "movie",  "Homem de Ferro", "2008", "2008", "Terra-616", "Saga do Infinito · Fase 1", MCU_FLAG_MAIN },
  { "tt1228705",  "movie",  "Homem de Ferro 2", "2010", "2010", "Terra-616", "Saga do Infinito · Fase 1", MCU_FLAG_MAIN },
  { "tt0800080",  "movie",  "O Incrível Hulk", "2008", "2010", "Terra-616", "Saga do Infinito · Fase 1", MCU_FLAG_MAIN },
  { "tt0800369",  "movie",  "Thor", "2011", "2010", "Terra-616", "Saga do Infinito · Fase 1", MCU_FLAG_MAIN },
  { "tt0848228",  "movie",  "Os Vingadores", "2012", "2012", "Terra-616", "Saga do Infinito · Fase 1", MCU_FLAG_MAIN },
  { "tt0948470",  "movie",  "O Espetacular Homem-Aranha", "2012", "2012", "Terra-120703", "Duologia Marc Webb", MCU_FLAG_MULTI },
  { "tt1300854",  "movie",  "Homem de Ferro 3", "2013", "2012–2013", "Terra-616", "Saga do Infinito · Fase 2", MCU_FLAG_MAIN },
  { "tt1430132",  "movie",  "Wolverine: Imortal", "2013", "2013", "Terra-10005", "Saga X-Men (Fox)", MCU_FLAG_MULTI },
  { "tt1981115",  "movie",  "Thor: O Mundo Sombrio", "2013", "2013", "Terra-616", "Saga do Infinito · Fase 2", MCU_FLAG_MAIN },
  { "tt2364582",  "series", "Agents of S.H.I.E.L.D.", "2013–2020", "2013–2020", "Ramificação", "Pós-Vingadores · S.H.I.E.L.D.", MCU_FLAG_MULTI },
  { "tt1843866",  "movie",  "Capitão América 2: O Soldado Invernal", "2014", "2014", "Terra-616", "Saga do Infinito · Fase 2", MCU_FLAG_MAIN },
  { "tt1872181",  "movie",  "O Espetacular Homem-Aranha 2", "2014", "2014", "Terra-120703", "Duologia Marc Webb", MCU_FLAG_MULTI },
  { "tt2015381",  "movie",  "Guardiões da Galáxia", "2014", "2014", "Terra-616", "Saga do Infinito · Fase 2", MCU_FLAG_MAIN },
  { "tt3896198",  "movie",  "Guardiões da Galáxia Vol. 2", "2017", "2014", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt13623148", "series", "Eu Sou Groot", "2022–2023", "2014", "Terra-616", "Curtas · Pós-Guardiões Vol. 2", MCU_FLAG_MAIN },
  { "tt3322312",  "series", "Demolidor", "2015–2018", "2014–2015", "Terra-616", "Saga Defenders (Canon)", MCU_FLAG_MAIN },
  { "tt2357547",  "series", "Jessica Jones", "2015–2019", "2015", "Terra-616", "Saga Defenders (Canon)", MCU_FLAG_MAIN },
  { "tt2395427",  "movie",  "Vingadores: Era de Ultron", "2015", "2015", "Terra-616", "Saga do Infinito · Fase 2", MCU_FLAG_MAIN },
  { "tt0478970",  "movie",  "Homem-Formiga", "2015", "2015", "Terra-616", "Saga do Infinito · Fase 2", MCU_FLAG_MAIN },
  { "tt3322314",  "series", "Luke Cage", "2016–2018", "2015–2016", "Terra-616", "Saga Defenders (Canon)", MCU_FLAG_MAIN },
  { "tt3322310",  "series", "Punho de Ferro", "2017–2018", "2016", "Terra-616", "Saga Defenders (Canon)", MCU_FLAG_MAIN },
  { "tt4230076",  "series", "Os Defensores", "2017", "2016", "Terra-616", "Crossover Defenders (Canon)", MCU_FLAG_MAIN },
  { "tt1431045",  "movie",  "Deadpool", "2016", "2016", "Terra-10005", "Saga X-Men / Deadpool", MCU_FLAG_MULTI },
  { "tt3498820",  "movie",  "Capitão América: Guerra Civil", "2016", "2016", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt3480822",  "movie",  "Viúva Negra", "2021", "2016", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt1825683",  "movie",  "Pantera Negra", "2018", "2016", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt2250912",  "movie",  "Homem-Aranha: De Volta ao Lar", "2017", "2016", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt5675620",  "series", "O Justiceiro", "2017–2019", "2016", "Terra-616", "Saga Defenders (Canon)", MCU_FLAG_MAIN },
  { "tt1211837",  "movie",  "Doutor Estranho", "2016", "2016–2017", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt5114356",  "series", "Legion", "2017–2019", "2017", "Mutante Alt.", "Universo Mutante FX", MCU_FLAG_MULTI },
  { "tt3501632",  "movie",  "Thor: Ragnarok", "2017", "2017", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt5463162",  "movie",  "Deadpool 2", "2018", "2018", "Terra-10005", "Saga X-Men / Deadpool", MCU_FLAG_MULTI },
  { "tt5095030",  "movie",  "Homem-Formiga e a Vespa", "2018", "2018", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt4154756",  "movie",  "Vingadores: Guerra Infinita", "2018", "2018", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt4633694",  "movie",  "Homem-Aranha no Aranhaverso", "2018", "2018", "Terra-1610B", "Saga Aranhaverso", MCU_FLAG_MULTI },
  { "tt4154796",  "movie",  "Vingadores: Ultimato", "2019", "2023", "Terra-616", "Final da Saga do Infinito", MCU_FLAG_MAIN },
  { "tt9140554",  "series", "Loki", "2021–2023", "Fora do Tempo", "TVA", "Nascimento do Multiverso", MCU_FLAG_BRIDGE },
  { "tt10168312", "series", "What If...?", "2021–2024", "Multiverso", "Vigia · Ramif.", "Antologia do Multiverso", MCU_FLAG_MULTI },
  { "tt16027014", "series", "Marvel Zombies", "2025", "Multiverso", "Terra-89521", "Spin-off de What If...?", MCU_FLAG_MULTI },
  { "tt16027074", "series", "Seu Amigão da Vizinhança Homem-Aranha", "2025", "Multiverso", "Linha Alt.", "Animação Marvel Studios", MCU_FLAG_MULTI },
  { "tt9140560",  "series", "WandaVision", "2021", "2023", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt9376612",  "movie",  "Shang-Chi e a Lenda dos Dez Anéis", "2021", "2024", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt9208876",  "series", "Falcão e o Soldado Invernal", "2021", "2024", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt6320628",  "movie",  "Homem-Aranha: Longe de Casa", "2019", "2024", "Terra-616", "Saga do Infinito · Fase 3", MCU_FLAG_MAIN },
  { "tt9032400",  "movie",  "Eternos", "2021", "2024", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt10872600", "movie",  "Homem-Aranha: Sem Volta Para Casa", "2021", "2024", "Terra-616+", "Convergência Aranha · Fase 4", MCU_FLAG_BRIDGE },
  { "tt9419884",  "movie",  "Doutor Estranho no Multiverso da Loucura", "2022", "2024", "Terra-616+", "Incursões · Fase 4", MCU_FLAG_BRIDGE },
  { "tt10160804", "series", "Gavião Arqueiro", "2021", "2024 (Natal)", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt10234724", "series", "Cavaleiro da Lua", "2022", "2025", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt9114286",  "movie",  "Pantera Negra: Wakanda Para Sempre", "2022", "2025", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt13966962", "series", "Echo", "2024", "2025", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt10857160", "series", "Mulher-Hulk: Defensora de Heróis", "2022", "2025", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt10857164", "series", "Ms. Marvel", "2022", "2025", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt10648342", "movie",  "Thor: Amor e Trovão", "2022", "2025", "Terra-616", "Saga do Multiverso · Fase 4", MCU_FLAG_MAIN },
  { "tt15318872", "movie",  "Lobisomem na Noite", "2022", "2025", "Terra-616", "Apresentação Especial", MCU_FLAG_MAIN },
  { "tt13623136", "movie",  "Guardiões da Galáxia: Especial de Festas", "2022", "2025 (Natal)", "Terra-616", "Apresentação Especial", MCU_FLAG_MAIN },
  { "tt9362722",  "movie",  "Homem-Aranha: Através do Aranhaverso", "2023", "2025", "Terra-1610B", "Sociedade Aranha", MCU_FLAG_MULTI },
  { "tt10954600", "movie",  "Homem-Formiga e a Vespa: Quantumania", "2023", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt6791350",  "movie",  "Guardiões da Galáxia Vol. 3", "2023", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt13157618", "series", "Invasão Secreta", "2023", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt10676048", "movie",  "As Marvels", "2023", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt3315342",  "movie",  "Logan", "2017", "2029 (Pré-D&W)", "Terra-10005", "Epílogo Wolverine (Ver antes de D&W)", MCU_FLAG_MULTI },
  { "tt6263850",  "movie",  "Deadpool & Wolverine", "2024", "2026 / Vazio", "Terra-10005+", "Portal TVA · Fase 5", MCU_FLAG_BRIDGE },
  { "tt15571732", "series", "Agatha Desde Sempre", "2024", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt13623126", "series", "Coração de Ferro (Ironheart)", "2025", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt18923754", "series", "Demolidor: Renascido", "2025–2026", "2026", "Terra-616", "Saga do Multiverso · Fase 5/6", MCU_FLAG_MAIN },
  { "tt14513804", "movie",  "Capitão América: Admirável Mundo Novo", "2025", "2026", "Terra-616", "Saga do Multiverso · Fase 5", MCU_FLAG_MAIN },
  { "tt20969586", "movie",  "Thunderbolts*", "2025", "2026", "Terra-616", "Final da Fase 5", MCU_FLAG_MAIN },
  { "tt21066182", "series", "Magnum (Wonder Man)", "2026", "2026", "Terra-616", "Saga do Multiverso · Fase 6", MCU_FLAG_MAIN },
  { "tt36042156", "movie",  "O Justiceiro: One Last Kill", "2026", "2026", "Terra-616", "Apresentação Especial · Fase 6", MCU_FLAG_MAIN },
  { "tt22084616", "movie",  "Homem-Aranha: Um Novo Dia", "2026", "2026", "Terra-616", "Saga do Multiverso · Fase 6", MCU_FLAG_MAIN },
  { "tt23112594", "series", "VisionQuest", "2026", "2026", "Terra-616", "Saga do Multiverso · Fase 6", MCU_FLAG_MAIN },
  { "tt21357150", "movie",  "Vingadores: Doomsday", "2026", "2026", "Multiverso", "Convergência · Fase 6", MCU_FLAG_BRIDGE },
};

int mcu_catalog_total(void) {
  return (int)(sizeof MCU_CATALOG / sizeof MCU_CATALOG[0]);
}

int mcu_catalog_filter(int mode, int media, const McuEntry **out, int max) {
  int total = mcu_catalog_total();
  int n = 0;
  for (int i = 0; i < total && n < max; i++) {
    const McuEntry *e = &MCU_CATALOG[i];
    if (mode == MCU_MODE_MAIN && !(e->flags & MCU_FLAG_MAIN))
      continue;
    if (mode == MCU_MODE_MULTI && !(e->flags & MCU_FLAG_MULTI))
      continue;
    int isSeries = !strcmp(e->type, "series");
    if (media == MCU_MEDIA_MOVIES && isSeries)
      continue;
    if (media == MCU_MEDIA_SERIES && !isSeries)
      continue;
    if (out)
      out[n] = e;
    n++;
  }
  return n;
}

void mcu_entry_to_item(const McuEntry *e, Item *out) {
  if (!out)
    return;
  memset(out, 0, sizeof *out);
  if (!e)
    return;
  snprintf(out->id, sizeof out->id, "%s", e->imdb);
  snprintf(out->type, sizeof out->type, "%s", e->type);
  snprintf(out->name, sizeof out->name, "%s", e->title);
  snprintf(out->metaLine, sizeof out->metaLine, "%s · %s", e->timelineYear, e->universe);
  snprintf(out->poster, sizeof out->poster, "https://images.metahub.space/poster/medium/%s/img", e->imdb);
  snprintf(out->background, sizeof out->background, "https://images.metahub.space/background/medium/%s/img", e->imdb);
  snprintf(out->logo, sizeof out->logo, "https://images.metahub.space/logo/medium/%s/img", e->imdb);
}

void mcu_catalog_progress(int mode, int media, int *watchedOut, int *totalOut, int *firstUnwatchedIdxOut) {
  const McuEntry *list[128];
  int n = mcu_catalog_filter(mode, media, list, 128);
  int watched = 0;
  int firstUnw = -1;
  for (int i = 0; i < n; i++) {
    Item it;
    mcu_entry_to_item(list[i], &it);
    if (traktrows_effective_item_watched(&it, lib_is_marked_watched(&it))) {
      watched++;
    } else if (firstUnw < 0) {
      firstUnw = i;
    }
  }
  if (watchedOut)
    *watchedOut = watched;
  if (totalOut)
    *totalOut = n;
  if (firstUnwatchedIdxOut)
    *firstUnwatchedIdxOut = firstUnw;
}
