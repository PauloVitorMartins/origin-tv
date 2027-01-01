export interface Env {
  SYNC_KV: KVNamespace;
  SYNC_DB: D1Database; // Cloudflare D1: 100,000 free writes/day (100x KV's 1,000/day limit)
  AI?: { run: (model: string, input: Record<string, unknown>) => Promise<unknown> }; // Cloudflare Workers AI (10,000 free neurons/day)
  ADMIN_TOKEN: string; // Set via `wrangler secret put ADMIN_TOKEN`
  AVATARS_GITHUB_REPO?: string;
}

let dbReady = false;
async function ensureDb(env: Env): Promise<void> {
  if (dbReady) return;
  await env.SYNC_DB.prepare(
    "CREATE TABLE IF NOT EXISTS kv_store (k TEXT PRIMARY KEY, v TEXT NOT NULL, expires_at INTEGER)",
  ).run();
  dbReady = true;
}

async function storeGet(env: Env, key: string): Promise<string | null> {
  await ensureDb(env);
  const nowSec = Math.floor(Date.now() / 1000);
  const row = await env.SYNC_DB.prepare("SELECT v, expires_at FROM kv_store WHERE k = ?")
    .bind(key)
    .first<{ v: string; expires_at: number | null }>();
  if (row) {
    if (row.expires_at && row.expires_at <= nowSec) {
      await env.SYNC_DB.prepare("DELETE FROM kv_store WHERE k = ?").bind(key).run();
      return null;
    }
    return row.v;
  }
  // Seamless read-through migration from legacy SYNC_KV (zero data loss, zero KV write quota used!)
  try {
    const legacy = await env.SYNC_KV.get(key);
    if (legacy !== null) return legacy;
  } catch {
    // ignore KV failure
  }
  return null;
}

async function storePut(env: Env, key: string, value: string, ttlSec?: number): Promise<void> {
  await ensureDb(env);
  const exp = ttlSec ? Math.floor(Date.now() / 1000) + ttlSec : null;
  await env.SYNC_DB.prepare(
    "INSERT INTO kv_store (k, v, expires_at) VALUES (?, ?, ?) ON CONFLICT(k) DO UPDATE SET v = excluded.v, expires_at = excluded.expires_at",
  )
    .bind(key, value, exp)
    .run();
}

async function storeDel(env: Env, key: string): Promise<void> {
  await ensureDb(env);
  await env.SYNC_DB.prepare("DELETE FROM kv_store WHERE k = ?").bind(key).run();
}

interface ProfileRecord {
  id: number;
  name: string;
  color: string;
  avatar?: string;
  pin?: string;
  letterboxd?: string;
  made: number;
}

interface IptvPlaylistRecord {
  name: string;
  url: string;
  epgUrl?: string;
}

interface GlobalConfig {
  profiles: ProfileRecord[];
  theme: "auto" | "off" | "christmas" | "newyear" | "halloween";
  trakt?: {
    client_id: string;
    client_secret?: string;
  };
  tmdbApiKey?: string;
  iptvPlaylists?: IptvPlaylistRecord[];
  globalAddons?: Array<{ transportUrl: string; manifest: Record<string, unknown> }>;
  updatedAt: number;
}

const DEFAULT_CONFIG: GlobalConfig = {
  profiles: [
    {
      id: 1,
      name: "Paulo",
      color: "#1E88E5",
      avatar:
        "https://raw.githubusercontent.com/PauloVitorMartins/avatares-streaming/main/paulo/paulo_senhor_dos_aneis_disney_digital_azul.png",
      made: Math.floor(Date.now() / 1000),
    },
    {
      id: 2,
      name: "Bruna",
      color: "#E53935",
      avatar:
        "https://raw.githubusercontent.com/PauloVitorMartins/avatares-streaming/main/bruna/bruna_senhor_dos_aneis_disney_digital_azul.png",
      made: Math.floor(Date.now() / 1000),
    },
  ],
  theme: "auto",
  updatedAt: Math.floor(Date.now() / 1000),
};

async function timingSafeEqual(a: string, b: string): Promise<boolean> {
  const enc = new TextEncoder();
  const ha = await crypto.subtle.digest("SHA-256", enc.encode(a));
  const hb = await crypto.subtle.digest("SHA-256", enc.encode(b));
  const ua = new Uint8Array(ha);
  const ub = new Uint8Array(hb);
  let diff = 0;
  for (let i = 0; i < ua.length; i++) diff |= ua[i] ^ ub[i];
  return diff === 0;
}

function randomCode(len: number): string {
  const chars = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  const bytes = new Uint8Array(len);
  crypto.getRandomValues(bytes);
  let out = "";
  for (let i = 0; i < len; i++) out += chars[bytes[i] % chars.length];
  return out;
}

function randomToken(): string {
  const bytes = new Uint8Array(32);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

function base64Url(bytes: Uint8Array): string {
  let s = "";
  for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]);
  return btoa(s).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/g, "");
}

function randomVerifier(): string {
  const bytes = new Uint8Array(48);
  crypto.getRandomValues(bytes);
  return base64Url(bytes);
}

async function pkceChallenge(verifier: string): Promise<string> {
  const hash = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(verifier));
  return base64Url(new Uint8Array(hash));
}

function jsonResponse(data: unknown, status = 200): Response {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      "content-type": "application/json; charset=utf-8",
      "cache-control": "no-store",
    },
  });
}

async function isAdmin(req: Request, env: Env): Promise<boolean> {
  if (!env.ADMIN_TOKEN) return false;
  const auth = req.headers.get("authorization") || "";
  if (!auth.startsWith("Bearer ")) return false;
  return timingSafeEqual(auth.slice(7).trim(), env.ADMIN_TOKEN);
}

async function isAuthorizedDevice(req: Request, env: Env): Promise<boolean> {
  const auth = req.headers.get("authorization") || "";
  if (!auth.startsWith("Bearer ")) return false;
  const token = auth.slice(7).trim();
  if (!token) return false;
  if (env.ADMIN_TOKEN && (await timingSafeEqual(token, env.ADMIN_TOKEN))) return true;
  const found = await storeGet(env, `device:${token}`);
  return found !== null;
}

async function getConfig(env: Env): Promise<GlobalConfig> {
  const raw = await storeGet(env, "config");
  if (!raw) return structuredClone(DEFAULT_CONFIG);
  try {
    return JSON.parse(raw) as GlobalConfig;
  } catch {
    return structuredClone(DEFAULT_CONFIG);
  }
}

async function maybeRefreshTraktState(
  env: Env,
  pid: number,
  st: Record<string, unknown>,
  cfg: GlobalConfig,
  redirectUri: string,
): Promise<Record<string, unknown>> {
  const g = st.watchHistoryGrant as
    | { service?: string; client?: string; token?: string; refresh?: string; expires?: number }
    | null
    | undefined;
  const nowSec = Math.floor(Date.now() / 1000);
  if (
    !g ||
    g.service !== "trakt" ||
    !g.refresh ||
    !g.expires ||
    g.expires > nowSec + 43200 || // still valid for >12h
    !cfg.trakt?.client_id
  ) {
    return st;
  }
  try {
    const form = new URLSearchParams();
    form.set("refresh_token", g.refresh);
    form.set("client_id", cfg.trakt.client_id);
    form.set("grant_type", "refresh_token");
    form.set("redirect_uri", redirectUri);
    if (cfg.trakt.client_secret) form.set("client_secret", cfg.trakt.client_secret);
    const tr = await fetch("https://auth.trakt.tv/oauth/token", {
      method: "POST",
      headers: {
        "content-type": "application/x-www-form-urlencoded",
        accept: "application/json",
        "user-agent": "CinePaulo-CloudSync/1.0",
      },
      body: form.toString(),
    });
    if (!tr.ok) return st;
    const tok = (await tr.json().catch(() => ({}))) as {
      access_token?: string;
      refresh_token?: string;
      expires_in?: number;
    };
    if (!tok.access_token) return st;
    const nextGrant = {
      client: cfg.trakt.client_id,
      service: "trakt",
      token: tok.access_token,
      refresh: tok.refresh_token || g.refresh,
      expires: nowSec + (tok.expires_in || 86400),
    };
    const next = { ...st, watchHistoryGrant: nextGrant, updatedAt: nowSec };
    await storePut(env, `profile_state:${pid}`, JSON.stringify(next));
    return next;
  } catch {
    return st;
  }
}

interface AvatarEntry {
  name: string;
  url: string;
}

interface CommunityAvatarCache {
  cats: Record<string, AvatarEntry[]>;
  builtAt: number;
}

const COMMUNITY_CAT_DEFS: Array<{ id: string; label: string }> = [
  { id: "Netflix", label: "Netflix" },
  { id: "Disney+", label: "Disney+" },
  { id: "Prime Video", label: "Prime Video" },
  { id: "Series", label: "Séries & Filmes" },
  { id: "Paramount+", label: "Paramount+" },
  { id: "Crunchyroll", label: "Crunchyroll" },
  { id: "Xbox", label: "Xbox" },
  { id: "PlayStation", label: "PlayStation" },
  { id: "Pop Culture", label: "Pop Culture" },
  { id: "Steam", label: "Steam" },
];

function encodeRepoPath(p: string): string {
  return p
    .split("/")
    .map((seg) => encodeURIComponent(seg))
    .join("/");
}

function normalizeKalibradoUrl(raw: string, useBackup = false): string {
  let u = raw.replace("/kalibrado/js-avatars-images/", "/kalibrado/jf-avatars-images/");
  u = u.replace(/\?raw=true$/i, "");
  const m = u.match(/^(https:\/\/raw\.githubusercontent\.com\/kalibrado\/jf-avatars-images\/main\/)(.+)$/);
  if (m) {
    const rel = encodeRepoPath(decodeURIComponent(m[2]));
    return useBackup
      ? `https://raw.githubusercontent.com/PauloVitorMartins/cinepaulo-avatars-community-backup/main/jf-avatars-images/${rel}`
      : m[1] + rel;
  }
  return encodeURI(u);
}

function mapKalibradoFolder(folder: string): string | null {
  const f = folder.trim().toLowerCase();
  if (f === "netflix") return "Netflix";
  if (f === "disney +" || f === "disney+") return "Disney+";
  if (f === "prime video") return "Prime Video";
  if (f === "paramount +" || f === "paramount+") return "Paramount+";
  if (f === "crunchyroll") return "Crunchyroll";
  if (f === "xbox one" || f === "xbox 360" || f === "xbox") return "Xbox";
  if (f === "playstation") return "PlayStation";
  if (f === "pop culture") return "Pop Culture";
  if (f === "steam") return "Steam";
  return null;
}

async function getMineAvatars(env: Env, force = false): Promise<AvatarEntry[]> {
  const repo = env.AVATARS_GITHUB_REPO || "PauloVitorMartins/avatares-streaming";
  const cacheKey = `avatars_mine_v1:${repo}`;
  const backupKey = `avatars_mine_last_good:${repo}`;
  if (!force) {
    const cached = await storeGet(env, cacheKey);
    if (cached) {
      try {
        const parsed = JSON.parse(cached) as AvatarEntry[];
        if (Array.isArray(parsed) && parsed.length > 0) return parsed;
      } catch {
        // refetch
      }
    }
  }
  const parseTreePaths = (paths: string[]): AvatarEntry[] =>
    paths
      .filter((p) => /\.(png|jpe?g|webp|gif)$/i.test(p))
      .map((p) => {
        const base = p.split("/").pop() || p;
        const name = base.replace(/\.(png|jpe?g|webp|gif)$/i, "").replace(/[_-]+/g, " ");
        return {
          name,
          url: `https://raw.githubusercontent.com/${repo}/main/${encodeRepoPath(p)}`,
        };
      });

  // 1) Try GitHub API tree first
  try {
    const res = await fetch(`https://api.github.com/repos/${repo}/git/trees/main?recursive=1`, {
      headers: { "user-agent": "CinePaulo-CloudSync/1.0", accept: "application/vnd.github+json" },
    });
    if (res.ok) {
      const j = (await res.json()) as { tree?: Array<{ path?: string; type?: string }> };
      const items = parseTreePaths((j.tree || []).filter((x) => x.type === "blob" && x.path).map((x) => x.path as string));
      if (items.length > 0) {
        await storePut(env, cacheKey, JSON.stringify(items), 1800);
        await storePut(env, backupKey, JSON.stringify(items)); // permanent fallback
        return items;
      }
    }
  } catch {
    // fall through to raw manifest
  }

  // 2) Fallback: raw.githubusercontent.com/main/manifest.json (ZERO GitHub API rate limit!)
  try {
    const mRes = await fetch(`https://raw.githubusercontent.com/${repo}/main/manifest.json`, {
      headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
    });
    if (mRes.ok) {
      const arr = (await mRes.json()) as Array<string | AvatarEntry>;
      if (Array.isArray(arr) && arr.length > 0) {
        const items: AvatarEntry[] =
          typeof arr[0] === "string"
            ? parseTreePaths(arr as string[])
            : (arr as AvatarEntry[]).filter((x) => x && x.url);
        if (items.length > 0) {
          await storePut(env, cacheKey, JSON.stringify(items), 1800);
          await storePut(env, backupKey, JSON.stringify(items));
          return items;
        }
      }
    }
  } catch {
    // fall through to permanent D1 backup
  }

  // 3) Last-known-good permanent D1 cache so rate-limits NEVER zero out personal avatars
  const fallback = await storeGet(env, backupKey);
  if (fallback) {
    try {
      const parsed = JSON.parse(fallback) as AvatarEntry[];
      if (Array.isArray(parsed) && parsed.length > 0) return parsed;
    } catch {
      // ignore
    }
  }
  return [];
}

async function getCommunityAvatars(env: Env, force = false): Promise<CommunityAvatarCache> {
  const cacheKey = "avatars_community_v1";
  if (!force) {
    const cached = await storeGet(env, cacheKey);
    if (cached) {
      try {
        return JSON.parse(cached) as CommunityAvatarCache;
      } catch {
        // refetch
      }
    }
  }
  const cats: Record<string, AvatarEntry[]> = {};
  for (const d of COMMUNITY_CAT_DEFS) cats[d.id] = [];

  await Promise.all([
    // 1) kalibrado/jf-avatars-images with automatic fallback to PauloVitorMartins/cinepaulo-avatars-community-backup
    (async () => {
      try {
        let useBackup = false;
        let r = await fetch("https://raw.githubusercontent.com/kalibrado/jf-avatars-images/main/images_metadata.json", {
          headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
        });
        if (!r.ok) {
          useBackup = true;
          r = await fetch("https://raw.githubusercontent.com/PauloVitorMartins/cinepaulo-avatars-community-backup/main/jf-avatars-images/images_metadata.json", {
            headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
          });
        }
        if (!r.ok) return;
        const arr = (await r.json()) as Array<{ name?: string; folder?: string; url?: string }>;
        if (!Array.isArray(arr)) return;
        for (const item of arr) {
          if (!item?.url || !item.folder) continue;
          const catId = mapKalibradoFolder(item.folder);
          if (!catId || !cats[catId]) continue;
          cats[catId].push({
            name: (item.name || "Avatar").slice(0, 48),
            url: normalizeKalibradoUrl(item.url, useBackup),
          });
        }
      } catch {
        // best effort
      }
    })(),
    // 2) eueueue292/Fusion-Profile-Avatars with automatic fallback to PauloVitorMartins/cinepaulo-avatars-community-backup
    (async () => {
      try {
        let useBackup = false;
        let r = await fetch("https://api.github.com/repos/eueueue292/Fusion-Profile-Avatars/git/trees/main?recursive=1", {
          headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
        });
        if (!r.ok) {
          useBackup = true;
          r = await fetch("https://api.github.com/repos/PauloVitorMartins/cinepaulo-avatars-community-backup/git/trees/main?recursive=1", {
            headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
          });
        }
        if (!r.ok) return;
        const j = (await r.json()) as { tree?: Array<{ path?: string; type?: string; size?: number }> };
        for (const x of j.tree || []) {
          if (x.type !== "blob" || !x.path || !/\.(png|jpe?g|webp)$/i.test(x.path)) continue;
          if (useBackup && !x.path.startsWith("Fusion-Profile-Avatars/")) continue;
          if (x.size && x.size > 3_500_000) continue; // skip huge >3.5MB files on TV
          const relPath = useBackup ? x.path.slice("Fusion-Profile-Avatars/".length) : x.path;
          const parts = relPath.split("/");
          const folder = parts.length > 1 ? parts[0] : "Séries";
          const file = (parts[parts.length - 1] || "").replace(/\.(png|jpe?g|webp)$/i, "");
          cats["Series"].push({
            name: `${folder} · ${file}`.slice(0, 56),
            url: useBackup
              ? `https://raw.githubusercontent.com/PauloVitorMartins/cinepaulo-avatars-community-backup/main/${encodeRepoPath(x.path)}`
              : `https://raw.githubusercontent.com/eueueue292/Fusion-Profile-Avatars/main/${encodeRepoPath(x.path)}`,
          });
        }
      } catch {
        // best effort
      }
    })(),
  ]);

  const result: CommunityAvatarCache = { cats, builtAt: Math.floor(Date.now() / 1000) };
  // Only cache in D1 if we got real data; preserve last-known-good if GitHub rate-limited
  const totalCount = Object.values(cats).reduce((acc, a) => acc + a.length, 0);
  if (totalCount > 50) {
    await storePut(env, cacheKey, JSON.stringify(result), 21600); // 6 hours TTL
    await storePut(env, "avatars_community_last_good", JSON.stringify(result));
    return result;
  }
  const prev = await storeGet(env, "avatars_community_last_good");
  if (prev) {
    try {
      return JSON.parse(prev) as CommunityAvatarCache;
    } catch {
      // ignore
    }
  }
  return result;
}

interface LetterboxdFeaturedList {
  id: string;
  title: string;
  subtitle: string;
  user: string;
  slug: string;
  badge: string;
  row: "rankings" | "curated";
  posters: string[];
  backdrop: string;
}

interface SavedLbList {
  u: string;
  s: string;
  t: string;
  p: string[];
  bg: string;
}

function mhPosters(ids: string[]): string[] {
  return ids.map((id) => `https://images.metahub.space/poster/small/${id}/img`);
}
function mhBg(id: string): string {
  return `https://images.metahub.space/background/medium/${id}/img`;
}

interface LetterboxdFilmCache {
  imdb: string;
  tmdbId: string;
  poster: string;
  backdrop: string;
}

interface LetterboxdFilmItem {
  imdb: string;
  tmdbId: string;
  slug: string;
  title: string;
  year: string;
  rating?: number;
  watchedDate?: string;
  poster: string;
  backdrop: string;
}

const LB_UA =
  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

const LETTERBOXD_FEATURED_LISTS: LetterboxdFeaturedList[] = [
  {
    id: "top-500",
    title: "Letterboxd Top 500",
    subtitle: "Os 500 filmes mais bem avaliados da história no Letterboxd",
    user: "official",
    slug: "letterboxds-top-500-films",
    badge: "OFICIAL",
    row: "rankings",
    posters: mhPosters(["tt0056058", "tt0068646", "tt0050083", "tt6751668"]),
    backdrop: mhBg("tt6751668"),
  },
  {
    id: "most-fans",
    title: "Top 250 Mais Favoritados",
    subtitle: "Os filmes com mais fãs declarados no perfil",
    user: "official",
    slug: "top-250-films-with-the-most-fans",
    badge: "OFICIAL",
    row: "rankings",
    posters: mhPosters(["tt0816692", "tt0097165", "tt3783958", "tt0137523"]),
    backdrop: mhBg("tt0816692"),
  },
  {
    id: "fastest-1m",
    title: "Mais Rápidos a 1 Milhão",
    subtitle: "Os 100 fenômenos que bateram 1M de logs mais rápido",
    user: "official",
    slug: "top-100-fastest-films-to-one-million-watched",
    badge: "OFICIAL",
    row: "rankings",
    posters: mhPosters(["tt1517268", "tt15398776", "tt15239678", "tt9362722"]),
    backdrop: mhBg("tt15239678"),
  },
  {
    id: "imdb-250",
    title: "IMDb Top 250",
    subtitle: "Clássicos definitivos do ranking IMDb no Letterboxd",
    user: "dave",
    slug: "imdb-top-250",
    badge: "CLÁSSICOS",
    row: "rankings",
    posters: mhPosters(["tt0111161", "tt0468569", "tt0167260", "tt0110912"]),
    backdrop: mhBg("tt0468569"),
  },
  {
    id: "must-watch",
    title: "Para Ver Antes de Morrer",
    subtitle: "Filmes essenciais que todo cinéfilo precisa assistir",
    user: "fcbarcelona",
    slug: "movies-everyone-should-watch-at-least-once",
    badge: "CURADORIA",
    row: "rankings",
    posters: mhPosters(["tt0120382", "tt0338013", "tt2582802", "tt0119217"]),
    backdrop: mhBg("tt2582802"),
  },
  {
    id: "edgar-wright",
    title: "Edgar Wright's 1000 Favorites",
    subtitle: "Os 1000 filmes favoritos do diretor Edgar Wright",
    user: "crew",
    slug: "edgar-wrights-1000-favorite-movies",
    badge: "DIRETOR",
    row: "rankings",
    posters: mhPosters(["tt0365748", "tt0425112", "tt0083658", "tt0073195"]),
    backdrop: mhBg("tt0083658"),
  },
  {
    id: "a24",
    title: "Todos os Filmes da A24",
    subtitle: "Filmografia completa do estúdio A24",
    user: "a24",
    slug: "every-a24-movie-ever",
    badge: "ESTÚDIO",
    row: "curated",
    posters: mhPosters(["tt6710474", "tt4975722", "tt7784604", "tt8772262"]),
    backdrop: mhBg("tt6710474"),
  },
  {
    id: "criterion",
    title: "The Criterion Collection",
    subtitle: "Catálogo completo da coleção Criterion",
    user: "jbutts15",
    slug: "the-complete-criterion-collection",
    badge: "COLEÇÃO",
    row: "curated",
    posters: mhPosters(["tt0047478", "tt0050976", "tt0118694", "tt0053198"]),
    backdrop: mhBg("tt0118694"),
  },
  {
    id: "top-horror",
    title: "Top 250 Terror",
    subtitle: "Os maiores filmes de horror de todos os tempos",
    user: "official",
    slug: "top-250-horror-films",
    badge: "TERROR",
    row: "curated",
    posters: mhPosters(["tt0084787", "tt0078748", "tt0081505", "tt0070047"]),
    backdrop: mhBg("tt0081505"),
  },
  {
    id: "top-scifi",
    title: "Top 250 Ficção Científica",
    subtitle: "O melhor do Sci-Fi segundo a comunidade Letterboxd",
    user: "official",
    slug: "top-250-science-fiction-films",
    badge: "SCI-FI",
    row: "curated",
    posters: mhPosters(["tt0062622", "tt1856101", "tt2543164", "tt0133093"]),
    backdrop: mhBg("tt1856101"),
  },
  {
    id: "top-animated",
    title: "Top 250 Animação",
    subtitle: "Obras-primas da animação mundial",
    user: "official",
    slug: "top-250-animated-films",
    badge: "ANIMAÇÃO",
    row: "curated",
    posters: mhPosters(["tt0245429", "tt4633694", "tt0110357", "tt0910970"]),
    backdrop: mhBg("tt4633694"),
  },
  {
    id: "top-action",
    title: "Top 250 Ação",
    subtitle: "Os filmes de ação mais aclamados",
    user: "official",
    slug: "top-250-action-films",
    badge: "AÇÃO",
    row: "curated",
    posters: mhPosters(["tt1392190", "tt0103064", "tt0095016", "tt2911666"]),
    backdrop: mhBg("tt1392190"),
  },
  {
    id: "top-crime",
    title: "Top 250 Crime & Noir",
    subtitle: "Máfia, suspense policial e thrillers criminais",
    user: "official",
    slug: "top-250-crime-films",
    badge: "CRIME",
    row: "curated",
    posters: mhPosters(["tt0099685", "tt0114369", "tt0102926", "tt0317248"]),
    backdrop: mhBg("tt0114369"),
  },
  {
    id: "top-mystery",
    title: "Top 250 Mistério",
    subtitle: "Enigmas, reviravoltas e investigações",
    user: "official",
    slug: "top-250-mystery-films",
    badge: "MISTÉRIO",
    row: "curated",
    posters: mhPosters(["tt0052357", "tt0209144", "tt1130884", "tt1392214"]),
    backdrop: mhBg("tt1130884"),
  },
  {
    id: "top-war",
    title: "Top 250 Guerra",
    subtitle: "Grandes épicos e dramas de guerra",
    user: "official",
    slug: "top-250-war-films",
    badge: "GUERRA",
    row: "curated",
    posters: mhPosters(["tt0078788", "tt0120815", "tt0091251", "tt8579674"]),
    backdrop: mhBg("tt8579674"),
  },
  {
    id: "top-docs",
    title: "Top 250 Documentários",
    subtitle: "Os melhores documentários do cinema",
    user: "official",
    slug: "top-250-documentary-films",
    badge: "DOCS",
    row: "curated",
    posters: mhPosters(["tt0110057", "tt0109508", "tt7775622", "tt0085809"]),
    backdrop: mhBg("tt7775622"),
  },
];

function decodeHtmlEntities(s: string): string {
  return s
    .replace(/<!\[CDATA\[([\s\S]*?)\]\]>/g, "$1")
    .replace(/&amp;/g, "&")
    .replace(/&lt;/g, "<")
    .replace(/&gt;/g, ">")
    .replace(/&quot;/g, '"')
    .replace(/&#0*39;|&#x27;|&apos;/gi, "'")
    .replace(/&rsquo;|&lsquo;/gi, "'")
    .replace(/&rdquo;|&ldquo;/gi, '"')
    .replace(/&ndash;/gi, "–")
    .replace(/&mdash;/gi, "—")
    .replace(/&#(\d+);/g, (_, n) => {
      const code = Number(n);
      return Number.isFinite(code) && code > 0 ? String.fromCharCode(code) : "";
    })
    .trim();
}

function splitTitleYear(raw: string): { title: string; year: string } {
  const clean = decodeHtmlEntities(raw);
  const m = clean.match(/^(.*?)\s*\((\d{4})\)\s*$/);
  if (m) return { title: m[1].trim(), year: m[2] };
  return { title: clean, year: "" };
}

function sanitizeLbToken(raw: string): string {
  return raw.trim().replace(/^@+/, "").toLowerCase().replace(/[^a-z0-9_-]/g, "").slice(0, 80);
}

async function storeGetBatch(env: Env, keys: string[]): Promise<Record<string, string>> {
  const out: Record<string, string> = {};
  if (!keys.length) return out;
  await ensureDb(env);
  const nowSec = Math.floor(Date.now() / 1000);
  const uniq = Array.from(new Set(keys));
  const chunk = 40;
  for (let i = 0; i < uniq.length; i += chunk) {
    const slice = uniq.slice(i, i + chunk);
    const placeholders = slice.map(() => "?").join(",");
    const res = await env.SYNC_DB.prepare(
      `SELECT k, v, expires_at FROM kv_store WHERE k IN (${placeholders})`,
    )
      .bind(...slice)
      .all<{ k: string; v: string; expires_at: number | null }>();
    for (const row of res.results || []) {
      if (!row.expires_at || row.expires_at > nowSec) out[row.k] = row.v;
    }
  }
  return out;
}

async function resolveFilmSlug(
  env: Env,
  slug: string,
  title: string,
  year: string,
  tmdbApiKey?: string,
  knownTmdbId?: string,
  knownPoster?: string,
): Promise<LetterboxdFilmCache | null> {
  let imdb = "";
  let tmdbId = knownTmdbId || "";
  let poster = knownPoster || "";
  let backdrop = "";

  // 1) Fast path: if we already have tmdbId (e.g. from RSS) + tmdbApiKey, 1 TMDB call gives imdb_id + HD art!
  if (tmdbId && tmdbApiKey) {
    try {
      const r = await fetch(
        `https://api.themoviedb.org/3/movie/${encodeURIComponent(tmdbId)}?api_key=${encodeURIComponent(tmdbApiKey)}&append_to_response=external_ids`,
        { headers: { "user-agent": "CinePaulo-CloudSync/1.0" } },
      );
      if (r.ok) {
        const j = (await r.json()) as {
          imdb_id?: string;
          poster_path?: string;
          backdrop_path?: string;
          external_ids?: { imdb_id?: string };
        };
        imdb = j.imdb_id || j.external_ids?.imdb_id || "";
        if (!poster && j.poster_path) poster = `https://image.tmdb.org/t/p/w500${j.poster_path}`;
        if (j.backdrop_path) backdrop = `https://image.tmdb.org/t/p/w1280${j.backdrop_path}`;
      }
    } catch {
      // fall through
    }
  }

  // 2) Direct Letterboxd film page scrape (zero API key needed! Gives BOTH imdb tt... AND tmdbId + og:image!)
  if (!imdb && slug) {
    try {
      const r = await fetch(`https://letterboxd.com/film/${encodeURIComponent(slug)}/`, {
        headers: { "user-agent": LB_UA, accept: "text/html,application/xhtml+xml" },
      });
      if (r.ok) {
        const html = await r.text();
        const mImdb = html.match(/imdb\.com\/title\/(tt\d{5,10})/i);
        if (mImdb) imdb = mImdb[1];
        const mTmdb = html.match(/themoviedb\.org\/movie\/(\d+)/i);
        if (!tmdbId && mTmdb) tmdbId = mTmdb[1];
        const mOg = html.match(/property="og:image"\s+content="([^"]+)"/i);
        if (!backdrop && mOg && mOg[1].startsWith("http")) backdrop = decodeHtmlEntities(mOg[1]);
      }
    } catch {
      // fall through
    }
  }

  // 3) Fallback: TMDB title+year search when Letterboxd film page didn't expose tt...
  if (!imdb && tmdbApiKey && title) {
    try {
      const q = new URLSearchParams({ api_key: tmdbApiKey, query: title });
      if (year) q.set("year", year);
      const sr = await fetch(`https://api.themoviedb.org/3/search/movie?${q.toString()}`, {
        headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
      });
      if (sr.ok) {
        const sj = (await sr.json()) as {
          results?: Array<{ id?: number; poster_path?: string; backdrop_path?: string }>;
        };
        const first = sj.results?.[0];
        if (first?.id) {
          tmdbId = String(first.id);
          if (!poster && first.poster_path) poster = `https://image.tmdb.org/t/p/w500${first.poster_path}`;
          if (!backdrop && first.backdrop_path) backdrop = `https://image.tmdb.org/t/p/w1280${first.backdrop_path}`;
          const er = await fetch(
            `https://api.themoviedb.org/3/movie/${first.id}/external_ids?api_key=${encodeURIComponent(tmdbApiKey)}`,
            { headers: { "user-agent": "CinePaulo-CloudSync/1.0" } },
          );
          if (er.ok) {
            const ej = (await er.json()) as { imdb_id?: string };
            if (ej.imdb_id) imdb = ej.imdb_id;
          }
        }
      }
    } catch {
      // best effort
    }
  }

  if (!imdb && !tmdbId) return null;
  if (imdb) {
    if (!poster) poster = `https://images.metahub.space/poster/medium/${imdb}/img`;
    if (!backdrop) backdrop = `https://images.metahub.space/background/medium/${imdb}/img`;
  }
  const entry: LetterboxdFilmCache = { imdb, tmdbId, poster, backdrop };
  if (slug) await storePut(env, `lb_slug:${slug}`, JSON.stringify(entry));
  if (tmdbId) await storePut(env, `lb_tmdb:${tmdbId}`, JSON.stringify(entry));
  return entry;
}

interface LbRawEntry {
  slug: string;
  title: string;
  year: string;
}

async function fetchLetterboxdHtmlPage(
  env: Env,
  cacheKey: string,
  pageUrl: string,
): Promise<{ entries: LbRawEntry[]; hasNextLbPage: boolean; pageTitle: string }> {
  const cached = await storeGet(env, cacheKey);
  if (cached) {
    try {
      return JSON.parse(cached) as { entries: LbRawEntry[]; hasNextLbPage: boolean; pageTitle: string };
    } catch {
      // refetch
    }
  }
  const res = await fetch(pageUrl, {
    headers: { "user-agent": LB_UA, accept: "text/html,application/xhtml+xml" },
  });
  if (!res.ok) {
    throw new Error(`letterboxd_http_${res.status}`);
  }
  const html = await res.text();
  const titleMatch = html.match(/<meta\s+property="og:title"\s+content="([^"]+)"/i);
  const pageTitle = titleMatch ? decodeHtmlEntities(titleMatch[1]).replace(/\s*[•·-]\s*Letterboxd.*$/i, "").trim() : "";

  const entries: LbRawEntry[] = [];
  const seen = new Set<string>();
  // Match each poster container carrying data-item-name & data-item-slug (or data-film-slug)
  const tagRe = /<div\b[^>]*data-(?:item|film)-slug="([^"]+)"[^>]*>/gi;
  let m: RegExpExecArray | null;
  while ((m = tagRe.exec(html)) !== null) {
    const tag = m[0];
    const slug = m[1].trim();
    if (!slug || seen.has(slug)) continue;
    seen.add(slug);
    const nameM = tag.match(/data-item-name="([^"]+)"/i) || tag.match(/data-film-name="([^"]+)"/i);
    const rawName = nameM ? nameM[1] : slug.replace(/-/g, " ");
    const { title, year } = splitTitleYear(rawName);
    entries.push({ slug, title, year });
  }
  const hasNextLbPage = /class="next"\s+href="[^"]+\/page\/\d+\//i.test(html) || /href="[^"]+\/page\/\d+\/"\s+class="next"/i.test(html);
  const parsed = { entries, hasNextLbPage, pageTitle };
  if (entries.length > 0) {
    await storePut(env, cacheKey, JSON.stringify(parsed), 21600); // 6h cache
  }
  return parsed;
}

async function resolveSliceEntries(
  env: Env,
  rawSlice: LbRawEntry[],
  tmdbApiKey?: string,
): Promise<LetterboxdFilmItem[]> {
  const keys = rawSlice.map((e) => `lb_slug:${e.slug}`);
  const cachedMap = await storeGetBatch(env, keys);
  const resolved: Record<string, LetterboxdFilmCache | null> = {};
  const missing: LbRawEntry[] = [];
  for (const e of rawSlice) {
    const raw = cachedMap[`lb_slug:${e.slug}`];
    if (raw) {
      try {
        resolved[e.slug] = JSON.parse(raw) as LetterboxdFilmCache;
        continue;
      } catch {
        // refetch
      }
    }
    missing.push(e);
  }
  // Resolve uncached slugs in parallel batches of 6 (stays well within CF Worker's 50 subrequest cap!)
  const batchSize = 6;
  for (let i = 0; i < missing.length; i += batchSize) {
    const batch = missing.slice(i, i + batchSize);
    await Promise.all(
      batch.map(async (e) => {
        resolved[e.slug] = await resolveFilmSlug(env, e.slug, e.title, e.year, tmdbApiKey);
      }),
    );
  }
  const items: LetterboxdFilmItem[] = [];
  for (const e of rawSlice) {
    const meta = resolved[e.slug];
    if (!meta || (!meta.imdb && !meta.tmdbId)) continue;
    items.push({
      imdb: meta.imdb || `tmdb:${meta.tmdbId}`,
      tmdbId: meta.tmdbId || "",
      slug: e.slug,
      title: e.title,
      year: e.year,
      poster: meta.poster || "",
      backdrop: meta.backdrop || "",
    });
  }
  return items;
}

async function getLetterboxdPaged(
  env: Env,
  kind: "list" | "watchlist",
  user: string,
  slug: string,
  page: number,
  tmdbApiKey?: string,
): Promise<{ title: string; page: number; hasMore: boolean; items: LetterboxdFilmItem[] }> {
  const perAppPage = 18; // 3 clean rows of 6 cards; <= 18 uncached subrequests worst case!
  const respCacheKey = `lb_res_v1:${kind}:${user}:${slug}:p${page}`;
  const cachedResp = await storeGet(env, respCacheKey);
  if (cachedResp) {
    try {
      return JSON.parse(cachedResp) as { title: string; page: number; hasMore: boolean; items: LetterboxdFilmItem[] };
    } catch {
      // rebuild
    }
  }
  // Letterboxd watchlists have 28 items/page; lists have 100 items/page.
  // Map app page (1-based, 18 items) onto Letterboxd HTML pages cleanly.
  const globalStart = (page - 1) * perAppPage;
  const globalEnd = globalStart + perAppPage;
  const estPerLbPage = kind === "watchlist" ? 28 : 100;
  let lbPage = Math.floor(globalStart / estPerLbPage) + 1;
  let offset = globalStart % estPerLbPage;

  const makeUrl = (lp: number) =>
    kind === "watchlist"
      ? `https://letterboxd.com/${encodeURIComponent(user)}/watchlist/${lp > 1 ? `page/${lp}/` : ""}`
      : `https://letterboxd.com/${encodeURIComponent(user)}/list/${encodeURIComponent(slug)}/${lp > 1 ? `page/${lp}/` : ""}`;
  const makeKey = (lp: number) => `lb_html_v1:${kind}:${user}:${slug}:lp${lp}`;

  const p1 = await fetchLetterboxdHtmlPage(env, makeKey(lbPage), makeUrl(lbPage));
  // If actual Letterboxd page size differs (e.g., list shorter than 100), slice directly
  let slice: LbRawEntry[] = [];
  let hasMore = false;
  if (offset < p1.entries.length) {
    slice = p1.entries.slice(offset, offset + perAppPage);
    if (offset + perAppPage < p1.entries.length) {
      hasMore = true;
    } else if (p1.hasNextLbPage) {
      hasMore = true;
      // Top up remainder from next LB page if slice < perAppPage
      if (slice.length < perAppPage) {
        try {
          const p2 = await fetchLetterboxdHtmlPage(env, makeKey(lbPage + 1), makeUrl(lbPage + 1));
          const need = perAppPage - slice.length;
          slice = slice.concat(p2.entries.slice(0, need));
          hasMore = need < p2.entries.length || p2.hasNextLbPage;
        } catch {
          // keep what we have
        }
      }
    }
  } else if (p1.hasNextLbPage && p1.entries.length > 0) {
    // Recompute using real LB page size
    const realSize = p1.entries.length;
    lbPage = Math.floor(globalStart / realSize) + 1;
    offset = globalStart % realSize;
    const pReal = await fetchLetterboxdHtmlPage(env, makeKey(lbPage), makeUrl(lbPage));
    slice = pReal.entries.slice(offset, offset + perAppPage);
    hasMore = offset + perAppPage < pReal.entries.length || pReal.hasNextLbPage;
  }

  const items = await resolveSliceEntries(env, slice, tmdbApiKey);
  const out = {
    title: p1.pageTitle || (kind === "watchlist" ? `Watchlist de @${user}` : slug.replace(/-/g, " ")),
    page,
    hasMore: hasMore && globalEnd < 1000,
    items,
  };
  if (items.length > 0) {
    await storePut(env, respCacheKey, JSON.stringify(out), 21600);
  }
  return out;
}

async function getLetterboxdUserOverview(
  env: Env,
  username: string,
  tmdbApiKey?: string,
): Promise<{
  username: string;
  displayName: string;
  diary: LetterboxdFilmItem[];
  lists: Array<{ title: string; user: string; slug: string; previewCount: number }>;
}> {
  const cacheKey = `lb_user_v1:${username}`;
  const cached = await storeGet(env, cacheKey);
  if (cached) {
    try {
      return JSON.parse(cached) as {
        username: string;
        displayName: string;
        diary: LetterboxdFilmItem[];
        lists: Array<{ title: string; user: string; slug: string; previewCount: number }>;
      };
    } catch {
      // refetch
    }
  }
  const rssRes = await fetch(`https://letterboxd.com/${encodeURIComponent(username)}/rss/`, {
    headers: { "user-agent": LB_UA, accept: "application/rss+xml, application/xml, text/xml" },
  });
  if (!rssRes.ok) {
    throw new Error(`letterboxd_user_http_${rssRes.status}`);
  }
  const xml = await rssRes.text();
  const chTitleM = xml.match(/<channel>[\s\S]*?<title>([\s\S]*?)<\/title>/i);
  const displayName = chTitleM
    ? decodeHtmlEntities(chTitleM[1]).replace(/^Letterboxd\s*-\s*/i, "").trim()
    : `@${username}`;

  const rawDiary: Array<{
    title: string;
    year: string;
    rating?: number;
    watchedDate?: string;
    tmdbId: string;
    slug: string;
    poster: string;
  }> = [];
  const lists: Array<{
    title: string;
    user: string;
    slug: string;
    previewCount: number;
    posters: string[];
    backdrop: string;
    filmSlugs?: string[];
  }> = [];
  const seenListSlugs = new Set<string>();
  const seenDiary = new Set<string>();

  const itemRe = /<item>([\s\S]*?)<\/item>/gi;
  let im: RegExpExecArray | null;
  while ((im = itemRe.exec(xml)) !== null) {
    const block = im[1];
    const guid = (block.match(/<guid[^>]*>([\s\S]*?)<\/guid>/i)?.[1] || "").trim();
    const link = (block.match(/<link>([\s\S]*?)<\/link>/i)?.[1] || "").trim();
    const titleRaw = (block.match(/<title>([\s\S]*?)<\/title>/i)?.[1] || "").trim();
    const desc = (block.match(/<description>([\s\S]*?)<\/description>/i)?.[1] || "").trim();

    if (guid.startsWith("letterboxd-list-") || /\/list\/[^/]+\/?$/i.test(link)) {
      const lm = link.match(/letterboxd\.com\/([^/]+)\/list\/([^/]+)/i);
      if (lm) {
        const lu = sanitizeLbToken(lm[1]);
        const ls = sanitizeLbToken(lm[2]);
        const key = `${lu}/${ls}`;
        if (lu && ls && !seenListSlugs.has(key)) {
          seenListSlugs.add(key);
          const liCount = (desc.match(/<li>/gi) || []).length;
          const plusM = desc.match(/\.\.\.plus\s+(\d+)\s+more/i);
          const previewCount = liCount + (plusM ? Number(plusM[1]) : 0);
          const fSlugs: string[] = [];
          const fsRe = /letterboxd\.com\/film\/([^/"']+)/gi;
          let fm: RegExpExecArray | null;
          while ((fm = fsRe.exec(desc)) !== null && fSlugs.length < 4) {
            const fs = sanitizeLbToken(fm[1]);
            if (fs && !fSlugs.includes(fs)) fSlugs.push(fs);
          }
          lists.push({
            title: decodeHtmlEntities(titleRaw) || ls.replace(/-/g, " "),
            user: lu,
            slug: ls,
            previewCount,
            posters: [],
            backdrop: "",
            filmSlugs: fSlugs,
          });
        }
      }
      continue;
    }

    const filmTitle = decodeHtmlEntities(block.match(/<letterboxd:filmTitle>([\s\S]*?)<\/letterboxd:filmTitle>/i)?.[1] || "");
    if (!filmTitle) continue;
    const filmYear = (block.match(/<letterboxd:filmYear>(\d{4})<\/letterboxd:filmYear>/i)?.[1] || "").trim();
    const tmdbId = (block.match(/<tmdb:movieId>(\d+)<\/tmdb:movieId>/i)?.[1] || "").trim();
    const ratingStr = (block.match(/<letterboxd:memberRating>([0-9.]+)<\/letterboxd:memberRating>/i)?.[1] || "").trim();
    const watchedDate = (block.match(/<letterboxd:watchedDate>([^<]+)<\/letterboxd:watchedDate>/i)?.[1] || "").trim();
    const slugM = link.match(/\/film\/([^/]+)/i);
    const slug = slugM ? sanitizeLbToken(slugM[1]) : "";
    const imgM = desc.match(/<img\s+src="(https:\/\/[^"]+)"/i);
    const poster = imgM ? decodeHtmlEntities(imgM[1]) : "";
    const dedup = `${tmdbId || slug || filmTitle}:${watchedDate}`;
    if (seenDiary.has(dedup)) continue;
    seenDiary.add(dedup);
    rawDiary.push({
      title: filmTitle,
      year: filmYear,
      rating: ratingStr ? Number(ratingStr) : undefined,
      watchedDate: watchedDate || undefined,
      tmdbId,
      slug,
      poster,
    });
  }

  // Resolve up to 24 diary items to IMDb IDs (using D1 permanent cache + batch resolution)
  const slice = rawDiary.slice(0, 24);
  const lookupKeys: string[] = [];
  for (const d of slice) {
    if (d.slug) lookupKeys.push(`lb_slug:${d.slug}`);
    if (d.tmdbId) lookupKeys.push(`lb_tmdb:${d.tmdbId}`);
  }
  const cachedMap = await storeGetBatch(env, lookupKeys);
  const resolved: Array<LetterboxdFilmCache | null> = slice.map((d) => {
    const raw = (d.slug && cachedMap[`lb_slug:${d.slug}`]) || (d.tmdbId && cachedMap[`lb_tmdb:${d.tmdbId}`]);
    if (raw) {
      try {
        return JSON.parse(raw) as LetterboxdFilmCache;
      } catch {
        return null;
      }
    }
    return null;
  });
  const missingIdx: number[] = [];
  for (let i = 0; i < slice.length; i++) if (!resolved[i]) missingIdx.push(i);
  for (let i = 0; i < missingIdx.length; i += 6) {
    const batch = missingIdx.slice(i, i + 6);
    await Promise.all(
      batch.map(async (idx) => {
        const d = slice[idx];
        resolved[idx] = await resolveFilmSlug(env, d.slug, d.title, d.year, tmdbApiKey, d.tmdbId, d.poster);
      }),
    );
  }
  const diary: LetterboxdFilmItem[] = [];
  for (let i = 0; i < slice.length; i++) {
    const d = slice[i];
    const meta = resolved[i];
    const imdb = meta?.imdb || (d.tmdbId ? `tmdb:${d.tmdbId}` : "");
    if (!imdb) continue;
    diary.push({
      imdb,
      tmdbId: d.tmdbId || meta?.tmdbId || "",
      slug: d.slug,
      title: d.title,
      year: d.year,
      rating: d.rating,
      watchedDate: d.watchedDate,
      poster: d.poster || meta?.poster || "",
      backdrop: meta?.backdrop || (meta?.imdb ? `https://images.metahub.space/background/medium/${meta.imdb}/img` : ""),
    });
  }

  // Populate 4-poster strip art for user's own RSS lists from cached slugs (best-effort, zero extra subrequests if over budget)
  const listSlugKeys: string[] = [];
  for (const l of lists) {
    for (const s of l.filmSlugs || []) listSlugKeys.push(`lb_slug:${s}`);
  }
  const listCache = await storeGetBatch(env, listSlugKeys);
  const unresolvedListSlugs: string[] = [];
  for (const l of lists) {
    for (const s of l.filmSlugs || []) {
      if (!listCache[`lb_slug:${s}`] && !unresolvedListSlugs.includes(s) && unresolvedListSlugs.length < 12) {
        unresolvedListSlugs.push(s);
      }
    }
  }
  for (let i = 0; i < unresolvedListSlugs.length; i += 6) {
    await Promise.all(
      unresolvedListSlugs.slice(i, i + 6).map(async (s) => {
        const r = await resolveFilmSlug(env, s, s.replace(/-/g, " "), "", tmdbApiKey);
        if (r) listCache[`lb_slug:${s}`] = JSON.stringify(r);
      }),
    );
  }
  const cleanLists = lists.map((l) => {
    const posters: string[] = [];
    let backdrop = "";
    for (const s of l.filmSlugs || []) {
      const raw = listCache[`lb_slug:${s}`];
      if (!raw) continue;
      try {
        const m = JSON.parse(raw) as LetterboxdFilmCache;
        if (m.imdb) {
          posters.push(`https://images.metahub.space/poster/small/${m.imdb}/img`);
          if (!backdrop) backdrop = m.backdrop || `https://images.metahub.space/background/medium/${m.imdb}/img`;
        } else if (m.poster) {
          posters.push(m.poster);
          if (!backdrop && m.backdrop) backdrop = m.backdrop;
        }
      } catch {
        // skip
      }
    }
    return {
      title: l.title,
      user: l.user,
      slug: l.slug,
      previewCount: l.previewCount,
      posters: posters.slice(0, 4),
      backdrop,
    };
  });

  const result = { username, displayName, diary, lists: cleanLists };
  await storePut(env, cacheKey, JSON.stringify(result), 3600); // 1h cache
  return result;
}

function parseLetterboxdListInput(raw: string): { user: string; slug: string } | null {
  const s = (raw || "").trim();
  if (!s) return null;
  const full = s.match(/letterboxd\.com\/([^/\s?#]+)\/list\/([^/\s?#]+)/i);
  if (full) {
    const user = sanitizeLbToken(full[1]);
    const slug = sanitizeLbToken(full[2]);
    return user && slug ? { user, slug } : null;
  }
  const cleaned = s.replace(/^@+/, "").replace(/^\/+|\/+$/g, "");
  const parts = cleaned.split("/").filter(Boolean);
  if (parts.length === 3 && parts[1].toLowerCase() === "list") {
    const user = sanitizeLbToken(parts[0]);
    const slug = sanitizeLbToken(parts[2]);
    return user && slug ? { user, slug } : null;
  }
  if (parts.length === 2) {
    const user = sanitizeLbToken(parts[0]);
    const slug = sanitizeLbToken(parts[1]);
    return user && slug ? { user, slug } : null;
  }
  return null;
}

async function getLetterboxdListInfo(
  env: Env,
  user: string,
  slug: string,
  tmdbApiKey?: string,
): Promise<{ title: string; user: string; slug: string; posters: string[]; backdrop: string; count: number }> {
  const cacheKey = `lb_info_v1:${user}:${slug}`;
  const cached = await storeGet(env, cacheKey);
  if (cached) {
    try {
      return JSON.parse(cached) as {
        title: string;
        user: string;
        slug: string;
        posters: string[];
        backdrop: string;
        count: number;
      };
    } catch {
      // refetch
    }
  }
  const pageUrl = `https://letterboxd.com/${encodeURIComponent(user)}/list/${encodeURIComponent(slug)}/`;
  const p1 = await fetchLetterboxdHtmlPage(env, `lb_html_v1:list:${user}:${slug}:lp1`, pageUrl);
  const top4 = await resolveSliceEntries(env, p1.entries.slice(0, 4), tmdbApiKey);
  const posters = top4
    .map((x) => (x.imdb.startsWith("tt") ? `https://images.metahub.space/poster/small/${x.imdb}/img` : x.poster))
    .filter(Boolean)
    .slice(0, 4);
  const backdrop =
    top4.find((x) => x.backdrop)?.backdrop ||
    (top4[0]?.imdb.startsWith("tt") ? `https://images.metahub.space/background/medium/${top4[0].imdb}/img` : "");
  const out = {
    title: p1.pageTitle || slug.replace(/-/g, " "),
    user,
    slug,
    posters,
    backdrop,
    count: p1.entries.length,
  };
  await storePut(env, cacheKey, JSON.stringify(out), 21600);
  return out;
}

async function getProfileStates(
  env: Env,
  profiles: ProfileRecord[],
  cfg?: GlobalConfig,
  redirectUri?: string,
): Promise<Record<string, unknown>> {
  const out: Record<string, unknown> = {};
  await Promise.all(
    profiles.map(async (p) => {
      const raw = await storeGet(env, `profile_state:${p.id}`);
      if (raw) {
        try {
          let parsed = JSON.parse(raw) as Record<string, unknown>;
          if (cfg && redirectUri) {
            parsed = await maybeRefreshTraktState(env, p.id, parsed, cfg, redirectUri);
          }
          out[String(p.id)] = parsed;
        } catch {
          // skip corrupt entry
        }
      }
    }),
  );
  return out;
}

function renderPanelHtml(repo: string): string {
  return `<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>CinePaulo Cloud Sync — Painel</title>
<link rel="icon" type="image/svg+xml" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 512 512'%3E%3Crect width='512' height='512' rx='120' fill='%23050507'/%3E%3Cg transform='translate(256 256) scale(0.76) translate(-256 -256)'%3E%3Cpath d='M456.04 216A204 204 0 1 0 100 387.45V256A156 156 0 0 1 406.78 216ZM196 450.98A204 204 0 0 0 456.04 296H406.78A156 156 0 0 1 196 400Z' fill='%23fff' fill-rule='evenodd'/%3E%3Cpath d='M124 411.54V256A132 132 0 1 1 172 357.82V441.9A204 204 0 0 1 124 411.54ZM211.36 208.17V303.83Q211.36 315.04 221.13 309.55L305.05 262.42Q316.48 256 305.05 249.58L221.13 202.45Q211.36 196.96 211.36 208.17Z' fill='%23fff' fill-rule='evenodd'/%3E%3C/g%3E%3C/svg%3E" />
<style>
  :root{--bg:#050507;--card:#101014;--line:#22222a;--txt:#f4f4f7;--muted:#9898a6;--acc:#ffffff;--acc-ink:#050507;--ok:#10b981;--err:#ef4444}
  *{box-sizing:border-box} body{margin:0;background:radial-gradient(circle at 50% 0%,#181820 0%,#050507 52%);min-height:100vh;color:var(--txt);font:15px/1.5 system-ui,-apple-system,sans-serif;padding:24px}
  .wrap{max-width:860px;margin:0 auto} h1{margin:0;font-size:26px;letter-spacing:-0.03em} .sub{color:var(--muted);margin:0 0 20px}
  .brand{display:flex;align-items:center;gap:14px;margin-bottom:8px}
  .cp-badge{width:48px;height:48px;border-radius:13px;background:linear-gradient(180deg,#1b1b23 0%,#0b0b0f 48%,#040406 100%);border:1px solid rgba(255,255,255,.20);box-shadow:inset 0 1px 0 rgba(255,255,255,.12);display:flex;align-items:center;justify-content:center;flex-shrink:0}
  .card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:20px;margin-bottom:16px}
  .row{display:flex;gap:12px;flex-wrap:wrap;align-items:center} .col{flex:1;min-width:180px}
  label{display:block;font-size:12px;color:var(--muted);margin:8px 0 4px}
  input,select{width:100%;padding:10px 12px;border-radius:9px;border:1px solid var(--line);background:#0a0a0d;color:var(--txt);font-size:14px}
  input:focus,select:focus{outline:none;border-color:rgba(255,255,255,.45)}
  button{background:var(--acc);color:var(--acc-ink);border:0;border-radius:9px;padding:10px 16px;font-weight:700;cursor:pointer}
  button:hover{opacity:.92}
  button.sec{background:#1c1c22;color:#f4f4f7;border:1px solid #2b2b34} button.del{background:#7f1d1d;color:#fff} button.ok{background:#065f46;color:#fff}
  .prof{display:grid;grid-template-columns:72px 1fr;gap:14px;padding:14px;border:1px solid var(--line);border-radius:12px;margin-bottom:12px;background:#0c0c10}
  .av{width:72px;height:72px;border-radius:14px;object-fit:cover;background:#1d1d24;display:flex;align-items:center;justify-content:center;font-weight:700;font-size:26px}
  .gallery{display:flex;gap:10px;flex-wrap:wrap;margin-top:8px}
  .gallery img{width:56px;height:56px;border-radius:10px;object-fit:cover;cursor:pointer;border:2px solid transparent}
  .gallery img:hover{border-color:#fff}
  .pill{display:inline-block;padding:6px 12px;border-radius:8px;background:#18181f;border:1px solid #2a2a33;font-family:monospace;font-size:15px;word-break:break-all}
  .badge{display:inline-flex;align-items:center;gap:6px;padding:5px 10px;border-radius:8px;font-size:12px;font-weight:600}
  .badge.on{background:#064e3b;color:#6ee7b7} .badge.off{background:#1c1c22;color:#9898a6}
  .trakt-box{margin-top:10px;padding:12px;border-radius:10px;background:#14141a;border:1px solid #2e2e38}
  .foot{text-align:center;color:#71717a;font-size:13px;margin:26px 0 8px;letter-spacing:.03em}
  .hidden{display:none} #msg{position:fixed;bottom:18px;right:18px;background:#141419;border:1px solid rgba(255,255,255,.35);padding:10px 16px;border-radius:10px;display:none}
</style>
</head>
<body>
<div class="wrap">
  <div class="brand">
    <div class="cp-badge">
      <svg viewBox="0 0 512 512" width="34" height="34" xmlns="http://www.w3.org/2000/svg">
        <path d="M 456.04 216.00 A 204.00 204.00 0 1 0 100.00 387.45 L 100.00 256.00 A 156.00 156.00 0 0 1 406.78 216.00 Z M 196.00 450.98 A 204.00 204.00 0 0 0 456.04 296.00 L 406.78 296.00 A 156.00 156.00 0 0 1 196.00 400.00 Z" fill="#fff" fill-rule="evenodd"/>
        <path d="M 124.00 411.54 L 124.00 256.00 A 132.00 132.00 0 1 1 172.00 357.82 L 172.00 441.90 A 204.00 204.00 0 0 1 124.00 411.54 Z M 211.36 208.17 L 211.36 303.83 Q 211.36 315.04 221.13 309.55 L 305.05 262.42 Q 316.48 256.00 305.05 249.58 L 221.13 202.45 Q 211.36 196.96 211.36 208.17 Z" fill="#fff" fill-rule="evenodd"/>
      </svg>
    </div>
    <div>
      <h1><span style="font-weight:300;color:#d4d4dc">Cine</span><span style="font-weight:800;color:#fff">Paulo</span> <span style="font-weight:400;font-size:16px;color:var(--muted)">Cloud Sync</span></h1>
    </div>
  </div>
  <p class="sub">Gerencie perfis, avatares do GitHub, Trakt individual e temas sazonais para suas TVs Android.</p>

  <div id="loginBox" class="card">
    <label>Senha de Administrador (ADMIN_TOKEN)</label>
    <div class="row">
      <input id="adminTok" type="password" placeholder="Cole sua senha admin..." class="col" />
      <button onclick="doLogin()">Entrar</button>
    </div>
  </div>

  <div id="app" class="hidden">
    <div class="card">
      <h2 style="margin-top:0">Parear Nova TV</h2>
      <div class="row">
        <button onclick="genPair()">Gerar código de 6 dígitos (15 min)</button>
        <span id="pairOut" class="pill hidden"></span>
      </div>
      <p class="sub" style="margin:8px 0 0">Ao abrir o <b>CinePaulo</b> em uma TV nova, digite apenas esse <b>código de 6 dígitos</b> na tela inicial (<b>sem precisar de conta Stremio</b>!) — ou em <b>Configurações &gt; Trakt e Cloud Sync</b>.</p>
    </div>

    <div class="card">
      <h2 style="margin-top:0">Addons Globais (todos os perfis)</h2>
      <p class="sub" style="margin-top:0">Instale aqui addons compartilhados entre <b>todos os perfis</b> (ex: legendas OpenSubtitles/SubDL). O <b>Cinemeta</b> já vem embutido automaticamente; cada perfil mantém seu próprio <b>Torrentio RD</b> isolado abaixo.</p>
      <div id="globalAddonsList"></div>
      <div class="row" style="margin-top:10px">
        <input id="globalAdUrl" placeholder="https://.../manifest.json ou stremio://..." class="col" style="padding:8px 10px;font-size:13px" />
        <button class="ok" style="padding:8px 14px;font-size:13px" onclick="addGlobalAddon()">+ Instalar para todos</button>
      </div>
    </div>

    <div class="card">
      <div class="row" style="justify-content:space-between;margin-bottom:10px">
        <h2 style="margin:0">Perfis (até 6)</h2>
        <button class="sec" onclick="addProfile()">+ Novo perfil</button>
      </div>
      <div id="profilesList"></div>
      <div style="margin-top:16px;padding-top:14px;border-top:1px solid var(--line)">
        <div class="row" style="justify-content:space-between;margin-bottom:8px">
          <div>
            <b style="font-size:14px">Galeria de Avatares (Meus Avatares + Comunidade)</b>
            <div style="font-size:12px;color:var(--muted)">Clique em qualquer avatar para aplicar imediatamente no perfil escolhido</div>
          </div>
          <div style="min-width:190px">
            <select id="avTargetProf" style="padding:7px 10px;font-size:13px"></select>
          </div>
        </div>
        <div id="avTabs" class="row" style="gap:6px;margin-bottom:10px"></div>
        <div id="ghGallery" class="gallery"></div>
        <div style="margin-top:10px;text-align:center">
          <button id="avMoreBtn" class="sec hidden" style="padding:7px 14px;font-size:13px" onclick="loadMoreAvatars()">Carregar mais avatares</button>
        </div>
      </div>
    </div>

    <div class="card">
      <h2 style="margin-top:0">Tema Sazonal & Integrações (Trakt / TMDB)</h2>
      <div class="row">
        <div class="col">
          <label>Tema sazonal nas TVs</label>
          <select id="themeSel">
            <option value="auto">Automático (Natal / Ano Novo / Halloween)</option>
            <option value="off">Desligado (CinePaulo padrão)</option>
            <option value="christmas">Natal (neve + brilho festivo)</option>
            <option value="newyear">Ano Novo (fogos + dourado)</option>
            <option value="halloween">Halloween (lua + morcegos)</option>
          </select>
        </div>
        <div class="col">
          <label>TMDB API Key (opcional, recomendações)</label>
          <input id="tmdbKey" placeholder="Chave v3 do TMDB" />
        </div>
      </div>
      <div class="row">
        <div class="col">
          <label>Trakt Client ID (trakt.tv/oauth/applications)</label>
          <input id="traktId" placeholder="Cole apenas o Client ID (PKCE não precisa de Secret)" />
        </div>
        <div class="col">
          <label>Trakt Client Secret (opcional — deixe vazio em apps PKCE)</label>
          <input id="traktSec" type="password" placeholder="Opcional (somente apps antigos)" />
        </div>
      </div>
      <div class="row" style="margin-top:10px;align-items:center">
        <small style="color:var(--muted)"><b>Redirect URI</b> para colar ao criar o app no Trakt:</small>
        <span id="cbUri" class="pill" style="font-size:12px"></span>
        <button class="sec" style="padding:6px 10px;font-size:12px" onclick="copyCb()">Copiar Redirect URI</button>
      </div>
      <p class="sub" style="margin:8px 0 0;font-size:12px">
        O <b>Client ID</b> identifica apenas o app <b>CinePaulo</b> (usando <b>PKCE</b>, sem Client Secret).
        O login pessoal do Trakt de cada pessoa fica <b>100% separado</b> — clique em <b>Conectar Trakt deste perfil</b> nos cards acima (ou escaneie o QR de 1 toque na TV) e todas as TVs já recebem logado e renovado automaticamente!
      </p>
      <div class="trakt-box" style="margin-top:10px;font-size:12px;color:#fde68a;border-color:#5b4a1f;background:#1b170b">
        <b>Importante para perfis de outras pessoas da família:</b> apps novos do Trakt começam em modo <i>Development</i> (que aceita o criador + <b>até 16 testadores</b>).
        Se aparecer <i>"este app ainda está em desenvolvimento"</i> ao logar com a conta de outro familiar, abra <a href="https://trakt.tv/oauth/applications" target="_blank" style="color:#fff;text-decoration:underline">trakt.tv/oauth/applications</a> na conta criadora, clique no seu app e adicione o <b>username do Trakt</b> de cada familiar na aba <b>Testers</b>!
      </div>
      <div style="margin-top:16px">
        <button onclick="saveAll()">Salvar tudo na nuvem</button>
      </div>
    </div>

    <div class="card">
      <div class="row" style="justify-content:space-between;margin-bottom:8px">
        <h2 style="margin:0">Canais ao Vivo (IPTV Gratuito · M3U / EPG)</h2>
        <div class="row" style="gap:8px">
          <button class="ok" style="padding:7px 12px;font-size:12px" onclick="addFreeBrIptv()">+ Canais BR Gratuitos (IPTV-Org)</button>
          <button class="sec" style="padding:7px 12px;font-size:12px" onclick="addIptvRow()">+ Nova lista M3U</button>
        </div>
      </div>
      <p class="sub" style="margin:0 0 12px;font-size:13px">
        Adicione até <b>3 listas M3U gratuitas</b> (e opcionalmente guia EPG XMLTV). Assim que salvar, a aba <b>Canais</b> ativa e sincroniza automaticamente em todas as suas TVs!
      </p>
      <div id="iptvList"></div>
      <div class="trakt-box" style="margin-top:12px;font-size:12px;color:var(--muted);line-height:1.6">
        <b style="color:var(--txt)">Fontes 100% Gratuitas recomendadas para o Brasil:</b><br/>
        • <b>Canais abertos &amp; FAST (IPTV-Org Brasil):</b> clique no botão verde acima para adicionar <b>350+ canais gratuitos</b> (Band, SBT, Record, TV Cultura, CNN Brasil, Pluto TV BR, etc.).<br/>
        • <b>Globoplay, Novelas &amp; Streamings:</b> a nova aba <b>Streamings</b> do CinePaulo já traz catálogos oficiais gratuitos de <b>Netflix, Apple TV+, Max, Prime Video, Disney+, Globoplay (com aba exclusiva de Novelas!)</b> e <b>Paramount+</b> via sua chave TMDB.<br/>
        • <b>Reprodução de Novelas / Dublado com Real-Debrid:</b> instale addons comunitários gratuitos como <b>Brazuca Torrents</b>, <b>Mico-Leão Dublado</b>, <b>Torrentio (RD)</b> ou <b>MediaFusion</b> nos perfis acima!
      </div>
      <div style="margin-top:14px">
        <button onclick="saveAll()">Salvar listas de Canais na nuvem</button>
      </div>
    </div>
  </div>
  <div class="foot">feito com amor para Bruna e família</div>
</div>
<div id="msg"></div>
<script>
const REPO = ${JSON.stringify(repo)};
let TOKEN = localStorage.getItem('origin_admin_tok') || '';
let CFG = null;
let TRAKT_STATUS = {};
let TRAKT_POLL = null;

function toast(t){const m=document.getElementById('msg');m.textContent=t;m.style.display='block';setTimeout(()=>m.style.display='none',3500);}

async function api(path, opts={}){
  const res = await fetch(path, {...opts, headers:{'authorization':'Bearer '+TOKEN,'content-type':'application/json',...(opts.headers||{})}});
  const data = await res.json().catch(()=>({}));
  if(!res.ok) throw new Error(data.error || ('HTTP '+res.status));
  return data;
}

async function doLogin(){
  TOKEN = document.getElementById('adminTok').value.trim();
  if(!TOKEN) return;
  try{
    const data = await api('/api/admin/config');
    TRAKT_STATUS = data.traktStatus || {};
    delete data.traktStatus;
    CFG = data;
    localStorage.setItem('origin_admin_tok', TOKEN);
    document.getElementById('loginBox').classList.add('hidden');
    document.getElementById('app').classList.remove('hidden');
    renderAll();
    loadGhGallery();
  }catch(e){ toast('Senha incorreta'); }
}

function renderAll(){
  document.getElementById('cbUri').textContent = location.origin + '/api/trakt/callback';
  document.getElementById('themeSel').value = CFG.theme || 'auto';
  document.getElementById('tmdbKey').value = CFG.tmdbApiKey || '';
  document.getElementById('traktId').value = (CFG.trakt && CFG.trakt.client_id) || '';
  document.getElementById('traktSec').value = (CFG.trakt && CFG.trakt.client_secret) || '';
  const list = document.getElementById('profilesList');
  list.innerHTML = '';
  (CFG.profiles||[]).forEach((p, idx)=>{
    const ts = TRAKT_STATUS[String(p.id)] || {};
    const div = document.createElement('div');
    div.className = 'prof';
      const traktHtml = ts.connected
      ? \`<span class="badge on">✓ Trakt conectado\${ts.username ? ' (@'+ts.username+')' : ''}</span>
         <button class="sec" style="padding:6px 12px;font-size:13px" onclick="disconnectTrakt(\${p.id})">Desconectar Trakt</button>\`
      : \`<span class="badge off">Trakt não conectado</span>
         <button class="ok" style="padding:6px 12px;font-size:13px" onclick="startTrakt(\${p.id})">Conectar Trakt deste perfil</button>\`;
    const inh = ts.inheritAddons !== undefined ? !!ts.inheritAddons : false;
    const pAddons = Array.isArray(ts.profileAddons) ? ts.profileAddons : [];
    const addonsListHtml = pAddons.length
      ? pAddons.map((a, ai) => \`<div class="row" style="justify-content:space-between;padding:5px 8px;border-radius:7px;background:#09090d;border:1px solid #23232c;margin-top:6px"><span style="font-size:12px"><b>\${a.name||a.id||'Addon'}</b> \${a.version?'<small style="color:var(--muted)">v'+a.version+'</small>':''}</span><button class="del" style="padding:3px 8px;font-size:11px" onclick="removeProfileAddon(\${p.id},\${ai})">Remover</button></div>\`).join('')
      : \`<small style="color:var(--muted);display:block;margin-top:4px">\${inh ? 'Usando addons da conta Stremio (legado).' : 'Nenhum addon exclusivo ainda — cole abaixo o link do Torrentio RD deste perfil.'}</small>\`;
    const pLbLists = Array.isArray(ts.savedLbLists) ? ts.savedLbLists : [];
    const lbListsHtml = pLbLists.length
      ? pLbLists.map((l, li) => \`<div class="row" style="justify-content:space-between;padding:5px 8px;border-radius:7px;background:#09090d;border:1px solid #23232c;margin-top:6px"><span style="font-size:12px"><b>\${l.t||l.s}</b> <small style="color:#4ade80">@\${l.u}</small></span><button class="del" style="padding:3px 8px;font-size:11px" onclick="removeSavedLbList(\${p.id},\${li})">Remover</button></div>\`).join('')
      : \`<small style="color:var(--muted);display:block;margin-top:4px">Cole qualquer link de lista pública do Letterboxd (de qualquer pessoa!) para aparecer em <b>Minhas Listas</b> na TV.</small>\`;
    const inhHtml = \`<label style="display:inline-flex;align-items:center;gap:8px;margin:0;cursor:pointer;color:var(--muted);font-size:12px"><input type="checkbox" style="width:auto" \${inh?'checked':''} onchange="setInheritAddons(\${p.id}, this.checked)" /> Herdar conta Stremio (legado)</label>\`;
    div.innerHTML = \`
      <div>\${p.avatar ? '<img class="av" src="'+p.avatar+'" />' : '<div class="av" style="background:'+(p.color||'#1E88E5')+'">'+(p.name||'?')[0].toUpperCase()+'</div>'}</div>
      <div>
        <div class="row">
          <div class="col"><label>Nome</label><input value="\${p.name||''}" onchange="CFG.profiles[\${idx}].name=this.value" /></div>
          <div style="width:110px"><label>Cor</label><input type="color" value="\${p.color||'#1E88E5'}" onchange="CFG.profiles[\${idx}].color=this.value" style="height:40px;padding:4px" /></div>
          <div style="width:120px"><label>PIN (opcional)</label><input value="\${p.pin||''}" maxlength="4" placeholder="4 dígitos" onchange="CFG.profiles[\${idx}].pin=this.value.trim()" /></div>
          <div style="width:175px"><label>Letterboxd @usuário</label><input value="\${p.letterboxd||''}" maxlength="40" placeholder="ex: usuario" onchange="CFG.profiles[\${idx}].letterboxd=this.value.trim().replace(/^@+/,'')" /></div>
        </div>
        <div class="row" style="margin-top:6px">
          <div class="col"><label>URL do Avatar (PNG/JPG ou Gravatar)</label><input value="\${p.avatar||''}" placeholder="https://..." onchange="CFG.profiles[\${idx}].avatar=this.value.trim();renderAll()" /></div>
          \${idx>0 ? '<button class="del" style="align-self:end" onclick="CFG.profiles.splice('+idx+',1);renderAll()">Remover</button>' : ''}
        </div>
        <div class="row" style="margin-top:10px;justify-content:space-between">
          <div class="row" style="gap:8px">\${traktHtml}</div>
          \${ts.connected
            ? '<span class="badge on" style="background:#181826;color:#c7d2fe">⇄ Histórico via Trakt</span>'
            : '<button class="sec" style="padding:6px 10px;font-size:12px" onclick="clearHistory('+p.id+')">Limpar histórico ('+((TRAKT_STATUS[String(p.id)]?.libCount)||0)+')</button>'}
        </div>
        <div class="trakt-box" style="margin-top:10px">
          <div class="row" style="justify-content:space-between;margin-bottom:6px">
            <b style="font-size:13px">Addons deste perfil</b>
            \${inhHtml}
          </div>
          \${addonsListHtml}
          <div class="row" style="margin-top:8px">
            <input id="adUrl_\${p.id}" placeholder="https://.../manifest.json ou stremio://..." class="col" style="padding:7px 10px;font-size:13px" />
            <button class="sec" style="padding:7px 12px;font-size:12px" onclick="addProfileAddon(\${p.id})">+ Instalar addon</button>
          </div>
        </div>
        <div class="trakt-box" style="margin-top:10px">
          <div class="row" style="justify-content:space-between;margin-bottom:4px">
            <b style="font-size:13px">Listas Salvas do Letterboxd (de qualquer pessoa)</b>
            <small style="color:#4ade80">● ● ●</small>
          </div>
          \${lbListsHtml}
          <div class="row" style="margin-top:8px">
            <input id="lbUrl_\${p.id}" placeholder="https://letterboxd.com/usuario/list/nome-da-lista/ ou usuario/slug" class="col" style="padding:7px 10px;font-size:13px" />
            <button class="ok" style="padding:7px 12px;font-size:12px" onclick="addSavedLbList(\${p.id})">+ Salvar lista</button>
          </div>
        </div>
        <div id="traktBox_\${p.id}" class="trakt-box hidden"></div>
      </div>\`;
    list.appendChild(div);
  });
  refreshAvatarTargetSelect();
  renderGlobalAddons();
  renderIptvList();
}

function renderGlobalAddons(){
  const box = document.getElementById('globalAddonsList');
  if(!box) return;
  const list = Array.isArray(CFG.globalAddonsSummary) ? CFG.globalAddonsSummary : [];
  if(!list.length){
    box.innerHTML = '<small style="color:var(--muted)">Nenhum addon global instalado (Cinemeta oficial já está ativo automaticamente).</small>';
    return;
  }
  box.innerHTML = list.map((a, idx) => \`<div class="row" style="justify-content:space-between;padding:6px 10px;border-radius:8px;background:#09090d;border:1px solid #23232c;margin-top:6px"><span style="font-size:13px"><b>\${a.name||a.id||'Addon'}</b> \${a.version?'<small style="color:var(--muted)">v'+a.version+'</small>':''}</span><button class="del" style="padding:3px 10px;font-size:12px" onclick="removeGlobalAddon(\${idx})">Remover</button></div>\`).join('');
}

async function addGlobalAddon(){
  const inp = document.getElementById('globalAdUrl');
  const url = (inp && inp.value || '').trim();
  if(!url) return toast('Cole a URL do addon (https://.../manifest.json ou stremio://...)');
  try{
    toast('Validando manifest.json…');
    const r = await api('/api/admin/global-addons', {method:'POST', body:JSON.stringify({url})});
    CFG.globalAddonsSummary = r.globalAddons || [];
    if(inp) inp.value = '';
    renderGlobalAddons();
    toast('Addon global instalado para todos os perfis!');
  }catch(e){
    toast('Erro ao instalar addon global: '+e.message);
  }
}

async function removeGlobalAddon(idx){
  const list = Array.isArray(CFG.globalAddonsSummary) ? CFG.globalAddonsSummary : [];
  const item = list[idx];
  if(!item) return;
  if(!confirm('Remover o addon global "'+(item.name||item.id)+'" de todos os perfis?')) return;
  try{
    const r = await api('/api/admin/global-addons', {method:'DELETE', body:JSON.stringify({transportUrl:item.transportUrl})});
    CFG.globalAddonsSummary = r.globalAddons || [];
    renderGlobalAddons();
    toast('Addon global removido.');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

function renderIptvList(){
  const box = document.getElementById('iptvList');
  if(!box) return;
  const pls = Array.isArray(CFG.iptvPlaylists) ? CFG.iptvPlaylists : [];
  if(!pls.length){
    box.innerHTML = '<small style="color:var(--muted)">Nenhuma lista M3U configurada ainda. Clique em <b>+ Canais BR Gratuitos (IPTV-Org)</b> acima para testar na hora!</small>';
    return;
  }
  box.innerHTML = pls.map((pl, idx) => \`
    <div style="padding:12px;border:1px solid var(--line);border-radius:10px;background:#0c0c10;margin-bottom:10px">
      <div class="row">
        <div style="flex:0 0 210px"><label>Nome da Lista</label><input value="\${(pl.name||'').replace(/"/g,'&quot;')}" placeholder="Ex: Brasil Aberto" onchange="CFG.iptvPlaylists[\${idx}].name=this.value.trim()" /></div>
        <div class="col"><label>URL M3U / M3U8</label><input value="\${(pl.url||'').replace(/"/g,'&quot;')}" placeholder="https://.../playlist.m3u" onchange="CFG.iptvPlaylists[\${idx}].url=this.value.trim()" /></div>
        <button class="del" style="align-self:end" onclick="CFG.iptvPlaylists.splice(\${idx},1);renderIptvList()">Remover</button>
      </div>
      <div style="margin-top:6px">
        <label>URL do Guia de Programação EPG XMLTV (opcional)</label>
        <input value="\${(pl.epgUrl||'').replace(/"/g,'&quot;')}" placeholder="https://.../epg.xml (opcional)" onchange="CFG.iptvPlaylists[\${idx}].epgUrl=this.value.trim()" />
      </div>
    </div>
  \`).join('');
}

function addIptvRow(){
  if(!Array.isArray(CFG.iptvPlaylists)) CFG.iptvPlaylists = [];
  if(CFG.iptvPlaylists.length >= 3) return toast('Máximo de 3 listas M3U suportadas pelo player.');
  CFG.iptvPlaylists.push({ name: 'Lista ' + (CFG.iptvPlaylists.length + 1), url: '', epgUrl: '' });
  renderIptvList();
}

function addFreeBrIptv(){
  if(!Array.isArray(CFG.iptvPlaylists)) CFG.iptvPlaylists = [];
  const brUrl = 'https://iptv-org.github.io/iptv/countries/br.m3u';
  if(CFG.iptvPlaylists.some(p => p && p.url === brUrl)){
    toast('Lista IPTV-Org Brasil já está adicionada! Clique em Salvar.');
    return;
  }
  if(CFG.iptvPlaylists.length >= 3) return toast('Máximo de 3 listas M3U — remova uma antes.');
  CFG.iptvPlaylists.push({ name: 'Brasil Aberto (IPTV-Org)', url: brUrl, epgUrl: '' });
  renderIptvList();
  toast('Lista Brasil Aberto (350+ canais gratuitos) adicionada! Clique em "Salvar" para enviar às TVs.');
}

function copyCb(){
  const u = location.origin + '/api/trakt/callback';
  navigator.clipboard?.writeText(u).catch(()=>{});
  toast('Redirect URI copiada!');
}

async function startTrakt(pid){
  const cid = document.getElementById('traktId').value.trim();
  const sec = document.getElementById('traktSec').value.trim();
  if(!cid){
    toast('Primeiro cole o Trakt Client ID abaixo e clique em Salvar!');
    document.getElementById('traktId').focus();
    return;
  }
  if(!CFG.trakt || CFG.trakt.client_id !== cid || (CFG.trakt.client_secret || '') !== sec){
    await saveAll();
  }
  const box = document.getElementById('traktBox_'+pid);
  box.classList.remove('hidden');
  box.innerHTML = 'Preparando login seguro (PKCE) no Trakt…';
  try{
    const r = await api('/api/admin/profile/'+pid+'/trakt/start', {method:'POST'});
    window.location.href = r.authUrl;
  }catch(e){
    box.innerHTML = '<span style="color:#fca5a5">Erro ao iniciar Trakt: '+e.message+'</span>';
  }
}

function cancelTrakt(pid){
  const box = document.getElementById('traktBox_'+pid);
  if(box) box.classList.add('hidden');
}

async function disconnectTrakt(pid){
  if(!confirm('Desconectar o Trakt deste perfil em todas as TVs?')) return;
  try{
    await api('/api/admin/profile/'+pid+'/trakt', {method:'DELETE'});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), connected: false, username: '' };
    renderAll();
    toast('Trakt desconectado deste perfil.');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

async function clearHistory(pid){
  if(!confirm('Limpar o Continuar Assistindo e o histórico local deste perfil em todas as TVs? (Não afeta outros perfis)')) return;
  try{
    await api('/api/admin/profile/'+pid+'/history', {method:'DELETE'});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), libCount: 0 };
    renderAll();
    toast('Histórico deste perfil limpo!');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

async function setInheritAddons(pid, inherit){
  try{
    await api('/api/admin/profile/'+pid+'/addons-inherit', {method:'PUT', body:JSON.stringify({inherit:!!inherit})});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), inheritAddons: !!inherit };
    renderAll();
    toast(inherit ? 'Addons da conta Stremio ativados neste perfil.' : 'Addons copiados do Stremio desativados neste perfil!');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

async function addProfileAddon(pid){
  const inp = document.getElementById('adUrl_'+pid);
  const url = (inp && inp.value || '').trim();
  if(!url) return toast('Cole a URL manifest.json do addon!');
  try{
    const r = await api('/api/admin/profile/'+pid+'/addons', {method:'POST', body:JSON.stringify({url})});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), profileAddons: r.profileAddons || [] };
    if(inp) inp.value = '';
    renderAll();
    toast('Addon instalado exclusivamente neste perfil!');
  }catch(e){
    toast('Erro ao instalar addon: '+e.message);
  }
}

async function removeProfileAddon(pid, idx){
  const list = (TRAKT_STATUS[String(pid)] && TRAKT_STATUS[String(pid)].profileAddons) || [];
  const item = list[idx];
  if(!item) return;
  if(!confirm('Remover o addon "'+(item.name||item.id||item.transportUrl)+'" deste perfil?')) return;
  try{
    const r = await api('/api/admin/profile/'+pid+'/addons', {method:'DELETE', body:JSON.stringify({transportUrl:item.transportUrl})});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), profileAddons: r.profileAddons || [] };
    renderAll();
    toast('Addon removido deste perfil.');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

async function addSavedLbList(pid){
  const inp = document.getElementById('lbUrl_'+pid);
  const url = (inp && inp.value || '').trim();
  if(!url) return toast('Cole a URL de uma lista pública do Letterboxd (ou usuario/slug)!');
  try{
    toast('Carregando capa e filmes da lista…');
    const r = await api('/api/admin/profile/'+pid+'/letterboxd-lists', {method:'POST', body:JSON.stringify({url})});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), savedLbLists: r.savedLbLists || [] };
    if(inp) inp.value = '';
    renderAll();
    toast('Lista Letterboxd salva neste perfil! Já vai aparecer em Minhas Listas na TV.');
  }catch(e){
    toast('Erro ao salvar lista: '+e.message);
  }
}

async function removeSavedLbList(pid, idx){
  const list = (TRAKT_STATUS[String(pid)] && TRAKT_STATUS[String(pid)].savedLbLists) || [];
  const item = list[idx];
  if(!item) return;
  if(!confirm('Remover a lista "'+(item.t||item.s)+'" deste perfil?')) return;
  try{
    const r = await api('/api/admin/profile/'+pid+'/letterboxd-lists', {method:'DELETE', body:JSON.stringify({u:item.u, s:item.s})});
    TRAKT_STATUS[String(pid)] = { ...(TRAKT_STATUS[String(pid)]||{}), savedLbLists: r.savedLbLists || [] };
    renderAll();
    toast('Lista Letterboxd removida.');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

function addProfile(){
  if(CFG.profiles.length>=6) return toast('Máximo de 6 perfis');
  const used = new Set(CFG.profiles.map(p=>p.id));
  let id=1; while(used.has(id)) id++;
  CFG.profiles.push({id, name:'Perfil '+id, color:'#43A047', avatar:'', pin:'', letterboxd:'', made:Math.floor(Date.now()/1000)});
  TRAKT_STATUS[String(id)] = { connected: false, libCount: 0, inheritAddons: false, profileAddons: [] };
  renderAll();
}

async function saveAll(){
  try{
    CFG.theme = document.getElementById('themeSel').value;
    CFG.tmdbApiKey = document.getElementById('tmdbKey').value.trim();
    const cid = document.getElementById('traktId').value.trim();
    const sec = document.getElementById('traktSec').value.trim();
    CFG.trakt = cid ? {client_id:cid, ...(sec ? {client_secret:sec} : {})} : undefined;
    CFG.iptvPlaylists = (Array.isArray(CFG.iptvPlaylists) ? CFG.iptvPlaylists : [])
      .map(p => ({ name: (p.name||'').trim(), url: (p.url||'').trim(), epgUrl: (p.epgUrl||'').trim() }))
      .filter(p => p.url.startsWith('http://') || p.url.startsWith('https://'))
      .slice(0, 3);
    CFG.updatedAt = Math.floor(Date.now()/1000);
    await api('/api/admin/config', {method:'PUT', body:JSON.stringify(CFG)});
    toast('Salvo! As TVs sincronizam automaticamente.');
  }catch(e){
    toast('Erro ao salvar: ' + e.message);
    throw e;
  }
}

async function genPair(){
  try{
    const r = await api('/api/admin/pair-code', {method:'POST'});
    const el = document.getElementById('pairOut');
    el.textContent = r.code;
    el.style.fontSize = '24px';
    el.style.letterSpacing = '4px';
    el.classList.remove('hidden');
    navigator.clipboard?.writeText(r.code).catch(()=>{});
    toast('Código copiado: ' + r.code + ' — digite só ele na TV!');
  }catch(e){
    toast('Erro ao gerar código: ' + e.message);
  }
}

let AV_CATS = [];
let AV_CUR_CAT = 'mine';
let AV_PAGE = 0;
let AV_HAS_MORE = false;

function refreshAvatarTargetSelect(){
  const sel = document.getElementById('avTargetProf');
  if(!sel || !CFG) return;
  const prev = sel.value;
  sel.innerHTML = (CFG.profiles||[]).map((p, i) => '<option value="'+i+'">Aplicar em: '+(p.name||('Perfil '+p.id))+'</option>').join('');
  if(prev && Number(prev) < (CFG.profiles||[]).length) sel.value = prev;
}

async function loadGhGallery(){
  refreshAvatarTargetSelect();
  try{
    const r = await fetch('/api/avatars?cat=list');
    const j = await r.json();
    AV_CATS = j.categories || [];
    renderAvatarTabs();
    await selectAvatarCat(AV_CUR_CAT || 'mine');
  }catch{}
}

function renderAvatarTabs(){
  const el = document.getElementById('avTabs');
  if(!el) return;
  el.innerHTML = AV_CATS.map(c => {
    const act = c.id === AV_CUR_CAT;
    return '<button class="'+(act?'':'sec')+'" style="padding:5px 11px;font-size:12px" onclick="selectAvatarCat('+JSON.stringify(c.id).replace(/"/g,'&quot;')+')">'+c.label+' <small style="opacity:.7">('+c.count+')</small></button>';
  }).join('');
}

async function selectAvatarCat(cat){
  AV_CUR_CAT = cat;
  AV_PAGE = 0;
  renderAvatarTabs();
  const g = document.getElementById('ghGallery');
  g.innerHTML = '<small style="color:var(--muted)">Carregando avatares…</small>';
  await fetchAvatarPage(true);
}

async function loadMoreAvatars(){
  if(!AV_HAS_MORE) return;
  AV_PAGE++;
  await fetchAvatarPage(false);
}

async function fetchAvatarPage(reset){
  try{
    const r = await fetch('/api/avatars?cat='+encodeURIComponent(AV_CUR_CAT)+'&page='+AV_PAGE+'&limit=48');
    const j = await r.json();
    const g = document.getElementById('ghGallery');
    if(reset) g.innerHTML = '';
    AV_HAS_MORE = !!j.hasMore;
    const moreBtn = document.getElementById('avMoreBtn');
    if(moreBtn) moreBtn.classList.toggle('hidden', !AV_HAS_MORE);
    (j.items||[]).forEach(item=>{
      const img = document.createElement('img');
      img.loading = 'lazy';
      img.src = item.url; img.title = item.name;
      img.onclick = ()=>{
        const sel = document.getElementById('avTargetProf');
        const idx = sel ? Number(sel.value) : 0;
        if(CFG && CFG.profiles && CFG.profiles[idx]){
          CFG.profiles[idx].avatar = item.url;
          renderAll();
          refreshAvatarTargetSelect();
          toast('Avatar aplicado em ' + CFG.profiles[idx].name + '! Clique em "Salvar tudo na nuvem" para sincronizar.');
        } else {
          navigator.clipboard?.writeText(item.url).catch(()=>{});
          toast('URL copiada: ' + item.name);
        }
      };
      g.appendChild(img);
    });
    if(reset && !(j.items||[]).length){
      g.innerHTML = '<small style="color:var(--muted)">Nenhum avatar encontrado nesta categoria.</small>';
    }
  }catch{}
}

if(TOKEN){ document.getElementById('adminTok').value = TOKEN; doLogin(); }
{
  const qs = new URLSearchParams(location.search);
  if(qs.get('trakt') === 'ok'){
    const u = qs.get('u') ? ' (@'+qs.get('u')+')' : '';
    toast('✓ Trakt conectado'+u+'! Todas as TVs sincronizam automaticamente.');
    history.replaceState({}, '', '/');
  } else if(qs.get('trakt') === 'err'){
    toast('Erro no Trakt: ' + (qs.get('m') || 'autorização cancelada'));
    history.replaceState({}, '', '/');
  }
}
</script>
</body>
</html>`;
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    try {
      return await handleRequest(request, env);
    } catch (err) {
      const msg = err instanceof Error ? err.message : String(err);
      return jsonResponse({ error: msg || "internal_error" }, 500);
    }
  },
} satisfies ExportedHandler<Env>;

async function handleRequest(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);
    const path = url.pathname;

    // Permanent Downloader short links (zero GitHub API rate limit):
    // /tv & /apk -> latest universal APK (arm64 + armv7, works on ALL TCL/Android/Fire TVs!)
    // /arm64 -> arm64-only APK, /armv7 -> armv7-only APK
    if ((request.method === "GET" || request.method === "HEAD") && (path === "/tv" || path === "/apk" || path === "/arm64" || path === "/armv7")) {
      const suffix = path === "/arm64" ? "android-arm64.apk" : path === "/armv7" ? "android-armv7.apk" : "android.apk";
      try {
        const latest = await fetch("https://github.com/PauloVitorMartins/origin-tv/releases/latest", {
          redirect: "manual",
          headers: { "user-agent": "CinePaulo-CloudSync/1.0" },
        });
        const loc = latest.headers.get("location") || "";
        const m = loc.match(/\/releases\/tag\/v?([0-9]+\.[0-9]+\.[0-9]+[^\s/]*)$/);
        if (m) {
          const ver = m[1];
          return Response.redirect(
            `https://github.com/PauloVitorMartins/origin-tv/releases/download/v${ver}/io.github.paulovitormartins.origin_${ver}_${suffix}`,
            302,
          );
        }
      } catch {
        // fallback below
      }
      return Response.redirect("https://github.com/PauloVitorMartins/origin-tv/releases/latest", 302);
    }

    // Web Admin Panel UI
    if (request.method === "GET" && (path === "/" || path === "/panel")) {
      return new Response(
        renderPanelHtml(env.AVATARS_GITHUB_REPO || "PauloVitorMartins/avatares-streaming"),
        { headers: { "content-type": "text/html; charset=utf-8" } },
      );
    }

    // 1-Click Mobile QR redirect to Trakt PKCE OAuth (no ADMIN_TOKEN needed on phone!)
    const qMatch = path.match(/^\/q\/([A-Za-z0-9_-]{6,24})$/);
    if (request.method === "GET" && qMatch) {
      const qRaw = await storeGet(env, `qtrakt:${qMatch[1]}`);
      if (!qRaw) {
        return new Response(
          `<!doctype html><html lang="pt-BR"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><body style="background:#09090b;color:#f4f4f7;font:16px/1.5 system-ui;display:flex;align-items:center;justify-content:center;min-height:100vh;padding:24px;text-align:center"><div style="max-width:420px"><h2>Link expirado</h2><p style="color:#9898a6">Volte para a TV e aperte OK para gerar um novo QR Code.</p></div></body></html>`,
          { status: 410, headers: { "content-type": "text/html; charset=utf-8" } },
        );
      }
      const qd = JSON.parse(qRaw) as { authUrl: string };
      return Response.redirect(qd.authUrl, 302);
    }

    // Trakt PKCE OAuth Callback: GET /api/trakt/callback?code=...&state=...
    if (request.method === "GET" && path === "/api/trakt/callback") {
      const oauthErr = url.searchParams.get("error") || "";
      const oauthDesc = url.searchParams.get("error_description") || "";
      const code = url.searchParams.get("code") || "";
      const state = url.searchParams.get("state") || "";
      const pkceRaw = state ? await storeGet(env, `pkce:${state}`) : null;
      const pkce = pkceRaw
        ? (JSON.parse(pkceRaw) as { pid: string; verifier: string; redirectUri: string; fromTv?: boolean })
        : null;

      const fail = (msg: string) => {
        if (pkce?.fromTv) {
          const safe = msg.replace(/[<>&"]/g, "");
          return new Response(
            `<!doctype html><html lang="pt-BR"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>CinePaulo · Erro no Trakt</title></head><body style="margin:0;background:radial-gradient(circle at 50% 0%,#261419 0%,#09090b 65%);color:#f4f4f7;font:16px/1.5 -apple-system,system-ui,sans-serif;display:flex;align-items:center;justify-content:center;min-height:100vh;padding:24px;text-align:center"><div style="max-width:440px;background:#111219;border:1px solid rgba(255,255,255,.14);border-radius:24px;padding:32px 24px"><div style="width:60px;height:60px;border-radius:30px;background:#ef4444;color:#fff;font-size:30px;font-weight:800;display:flex;align-items:center;justify-content:center;margin:0 auto 16px">!</div><h1 style="margin:0 0 10px;font-size:22px">Não foi possível conectar o Trakt</h1><p style="margin:0 0 14px;color:#fca5a5;font-size:14px">${safe}</p><p style="margin:0;color:#9898a6;font-size:13px">Se o Trakt disser que o app está em desenvolvimento, adicione o username desta conta em <b>Testers</b> em <a href="https://trakt.tv/oauth/applications" style="color:#fff">trakt.tv/oauth/applications</a> (até 16 pessoas) e tente novamente.</p></div></body></html>`,
            { status: 400, headers: { "content-type": "text/html; charset=utf-8" } },
          );
        }
        return Response.redirect(`${url.origin}/?trakt=err&m=${encodeURIComponent(msg)}`, 302);
      };

      if (oauthErr) {
        if (state) await storeDel(env, `pkce:${state}`);
        return fail(oauthDesc ? `${oauthErr}: ${oauthDesc}` : oauthErr);
      }
      if (!code || !state) {
        return fail("missing_code");
      }
      if (!pkce) {
        return fail("Sessão expirada — tente clicar em Conectar Trakt novamente");
      }
      await storeDel(env, `pkce:${state}`);
      const cfg = await getConfig(env);
      if (!cfg.trakt?.client_id) {
        return fail("no_client_id");
      }
      const form = new URLSearchParams();
      form.set("code", code);
      form.set("client_id", cfg.trakt.client_id);
      form.set("redirect_uri", pkce.redirectUri);
      form.set("grant_type", "authorization_code");
      form.set("code_verifier", pkce.verifier);
      if (cfg.trakt.client_secret) form.set("client_secret", cfg.trakt.client_secret);
      const tr = await fetch("https://auth.trakt.tv/oauth/token", {
        method: "POST",
        headers: {
          "content-type": "application/x-www-form-urlencoded",
          accept: "application/json",
          "user-agent": "CinePaulo-CloudSync/1.0",
        },
        body: form.toString(),
      });
      if (!tr.ok) {
        const errBody = (await tr.json().catch(() => ({}))) as { error?: string; error_description?: string };
        const detail = errBody.error_description || errBody.error || `HTTP ${tr.status}`;
        return fail(`token_http_${tr.status} (${detail})`);
      }
      const tok = (await tr.json().catch(() => ({}))) as {
        access_token?: string;
        refresh_token?: string;
        expires_in?: number;
      };
      if (!tok.access_token) {
        return Response.redirect(`${url.origin}/?trakt=err&m=no_token`, 302);
      }
      let username = "";
      try {
        const me = await fetch("https://api.trakt.tv/users/me", {
          headers: {
            authorization: `Bearer ${tok.access_token}`,
            "trakt-api-version": "2",
            "trakt-api-key": cfg.trakt.client_id,
            "user-agent": "CinePaulo-CloudSync/1.0",
          },
        });
        if (me.ok) {
          const meJson = (await me.json()) as { username?: string };
          username = meJson.username || "";
        }
      } catch {
        // best effort
      }
      const nowSec = Math.floor(Date.now() / 1000);
      let st: Record<string, unknown> = {};
      const prevRaw = await storeGet(env, `profile_state:${pkce.pid}`);
      if (prevRaw) {
        try {
          st = JSON.parse(prevRaw) as Record<string, unknown>;
        } catch {
          st = {};
        }
      }
      const grant: Record<string, unknown> = {
        client: cfg.trakt.client_id,
        service: "trakt",
        token: tok.access_token,
      };
      if (tok.refresh_token) {
        grant.refresh = tok.refresh_token;
        grant.expires = nowSec + (tok.expires_in || 86400);
      }
      st.watchHistoryGrant = grant;
      st.traktUser = username;
      st.traktUpdatedAt = nowSec;
      st.updatedAt = nowSec;
      await storePut(env, `profile_state:${pkce.pid}`, JSON.stringify(st));
      if ((pkce as { fromTv?: boolean }).fromTv) {
        const safeUser = username ? `@${username.replace(/[<>&"]/g, "")}` : `Perfil ${pkce.pid}`;
        return new Response(
          `<!doctype html><html lang="pt-BR"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>CinePaulo · Trakt Conectado</title></head><body style="margin:0;background:radial-gradient(circle at 50% 0%,#171a26 0%,#09090b 65%);color:#f4f4f7;font:16px/1.5 -apple-system,system-ui,sans-serif;display:flex;align-items:center;justify-content:center;min-height:100vh;padding:24px;text-align:center"><div style="max-width:420px;background:#111219;border:1px solid rgba(255,255,255,.14);border-radius:24px;padding:34px 26px"><div style="width:64px;height:64px;border-radius:32px;background:#10b981;color:#052e16;font-size:32px;font-weight:800;display:flex;align-items:center;justify-content:center;margin:0 auto 18px">✓</div><h1 style="margin:0 0 8px;font-size:24px">Trakt conectado!</h1><p style="margin:0 0 14px;color:#a7f3d0;font-weight:600">${safeUser}</p><p style="margin:0;color:#9898a6;font-size:15px">Pode voltar para a TV — o <b>CinePaulo</b> vai liberar automaticamente em poucos segundos e sincronizar todo o seu histórico.</p></div></body></html>`,
          { headers: { "content-type": "text/html; charset=utf-8" } },
        );
      }
      return Response.redirect(`${url.origin}/?trakt=ok&u=${encodeURIComponent(username)}`, 302);
    }

    // TV Pairing exchange: POST /api/pair { "code": "ABCDEF" }
    if (request.method === "POST" && path === "/api/pair") {
      const body = (await request.json().catch(() => null)) as { code?: string } | null;
      const code = (body?.code || "").trim().toUpperCase();
      if (!code || code.length < 4 || code.length > 16) return jsonResponse({ error: "invalid_code" }, 400);
      const valid = await storeGet(env, `pair:${code}`);
      if (!valid) return jsonResponse({ error: "code_expired" }, 401);
      await storeDel(env, `pair:${code}`);
      const token = randomToken();
      await storePut(env, `device:${token}`, JSON.stringify({ createdAt: Date.now() }));
      return jsonResponse({ token });
    }

    // Admin endpoints
    if (path.startsWith("/api/admin/")) {
      if (!(await isAdmin(request, env))) return jsonResponse({ error: "unauthorized" }, 401);

      if (request.method === "GET" && path === "/api/admin/config") {
        const cfg = await getConfig(env);
        const states = await getProfileStates(env, cfg.profiles);
        const traktStatus: Record<
          string,
          {
            connected: boolean;
            username?: string;
            libCount?: number;
            inheritAddons?: boolean;
            profileAddons?: Array<{ id?: string; name?: string; version?: string; transportUrl: string }>;
            savedLbLists?: SavedLbList[];
          }
        > = {};
        for (const p of cfg.profiles) {
          const st = states[String(p.id)] as
            | {
                watchHistoryGrant?: { service?: string; token?: string } | null;
                traktUser?: string;
                lib?: Record<string, unknown>;
                prefs?: Record<string, string>;
                profileAddons?: Array<{ transportUrl?: string; manifest?: { id?: string; name?: string; version?: string } }>;
              }
            | undefined;
          const ok = !!(st?.watchHistoryGrant && st.watchHistoryGrant.service === "trakt" && st.watchHistoryGrant.token);
          const libCount = st?.lib && typeof st.lib === "object" ? Object.keys(st.lib).length : 0;
          const rawInh = st?.prefs?.inheritStremioAddons;
          const inheritAddons = rawInh === "true";
          const profileAddons = Array.isArray(st?.profileAddons)
            ? st.profileAddons
                .filter((a) => a && typeof a.transportUrl === "string")
                .map((a) => ({
                  id: a.manifest?.id || "",
                  name: a.manifest?.name || "",
                  version: a.manifest?.version || "",
                  transportUrl: a.transportUrl as string,
                }))
            : [];
          let savedLbLists: SavedLbList[] = [];
          if (st?.prefs?.letterboxdLists) {
            try {
              const parsed = JSON.parse(st.prefs.letterboxdLists) as SavedLbList[];
              if (Array.isArray(parsed)) savedLbLists = parsed;
            } catch {
              savedLbLists = [];
            }
          }
          traktStatus[String(p.id)] = {
            connected: ok,
            username: ok ? st?.traktUser || "" : "",
            libCount,
            inheritAddons,
            profileAddons,
            savedLbLists,
          };
        }
        const globalAddonsSummary = (Array.isArray(cfg.globalAddons) ? cfg.globalAddons : [])
          .filter((a) => a && typeof a.transportUrl === "string")
          .map((a) => {
            const m = (a.manifest || {}) as { id?: string; name?: string; version?: string };
            return { id: m.id || "", name: m.name || "", version: m.version || "", transportUrl: a.transportUrl };
          });
        return jsonResponse({ ...cfg, globalAddonsSummary, traktStatus });
      }
      if (request.method === "PUT" && path === "/api/admin/config") {
        const curCfg = await getConfig(env);
        const cfg = (await request.json()) as GlobalConfig & { globalAddonsSummary?: unknown };
        if (!Array.isArray(cfg.profiles) || cfg.profiles.length === 0 || cfg.profiles.length > 6) {
          return jsonResponse({ error: "invalid_profiles" }, 400);
        }
        delete cfg.globalAddonsSummary;
        cfg.globalAddons = Array.isArray(curCfg.globalAddons) ? curCfg.globalAddons : [];
        cfg.updatedAt = Math.floor(Date.now() / 1000);
        await storePut(env, "config", JSON.stringify(cfg));
        return jsonResponse({ ok: true, updatedAt: cfg.updatedAt });
      }
      if (path === "/api/admin/global-addons" && (request.method === "POST" || request.method === "DELETE")) {
        const cfg = await getConfig(env);
        const curList = Array.isArray(cfg.globalAddons) ? cfg.globalAddons : [];
        if (request.method === "POST") {
          const body = (await request.json().catch(() => null)) as { url?: string } | null;
          let rawUrl = (body?.url || "").trim();
          if (!rawUrl) return jsonResponse({ error: "Informe a URL do addon" }, 400);
          if (rawUrl.startsWith("stremio://")) rawUrl = "https://" + rawUrl.slice("stremio://".length);
          if (!/^https?:\/\//i.test(rawUrl)) return jsonResponse({ error: "URL inválida (use https:// ou stremio://)" }, 400);
          if (!rawUrl.endsWith("/manifest.json")) rawUrl = rawUrl.replace(/\/+$/, "") + "/manifest.json";
          const mr = await fetch(rawUrl, { headers: { "user-agent": "CinePaulo-CloudSync/1.0" } });
          if (!mr.ok) return jsonResponse({ error: `Falha ao baixar manifest.json (HTTP ${mr.status})` }, 400);
          const manifest = (await mr.json().catch(() => null)) as Record<string, unknown> | null;
          if (!manifest || typeof manifest !== "object" || !manifest.id || !manifest.name) {
            return jsonResponse({ error: "manifest.json inválido (faltando id ou name)" }, 400);
          }
          cfg.globalAddons = curList.filter((a) => a && a.transportUrl !== rawUrl);
          cfg.globalAddons.push({ transportUrl: rawUrl, manifest });
        } else {
          const body = (await request.json().catch(() => null)) as { transportUrl?: string } | null;
          const tu = (body?.transportUrl || "").trim();
          cfg.globalAddons = curList.filter((a) => a && a.transportUrl !== tu);
        }
        cfg.updatedAt = Math.floor(Date.now() / 1000);
        await storePut(env, "config", JSON.stringify(cfg));
        const summary = cfg.globalAddons.map((a) => {
          const m = (a.manifest || {}) as { id?: string; name?: string; version?: string };
          return { id: m.id || "", name: m.name || "", version: m.version || "", transportUrl: a.transportUrl };
        });
        return jsonResponse({ ok: true, globalAddons: summary });
      }
      if (request.method === "POST" && path === "/api/admin/pair-code") {
        const code = randomCode(6);
        await storePut(env, `pair:${code}`, "1", 900);
        return jsonResponse({ code, expiresIn: 900 });
      }

      // Per-profile Trakt PKCE (S256) OAuth start directly from the Web Admin Panel (no Client Secret needed!)
      const tkStart = path.match(/^\/api\/admin\/profile\/([1-6])\/trakt\/start$/);
      if (tkStart && request.method === "POST") {
        const pid = tkStart[1];
        const cfg = await getConfig(env);
        if (!cfg.trakt?.client_id) {
          return jsonResponse({ error: "Configure o Trakt Client ID primeiro" }, 400);
        }
        const verifier = randomVerifier();
        const challenge = await pkceChallenge(verifier);
        const state = randomToken().slice(0, 24);
        const redirectUri = `${url.origin}/api/trakt/callback`;
        await storePut(env, `pkce:${state}`, JSON.stringify({ pid, verifier, redirectUri }), 600);
        const authUrl =
          `https://auth.trakt.tv/oauth/authorize?response_type=code` +
          `&client_id=${encodeURIComponent(cfg.trakt.client_id)}` +
          `&redirect_uri=${encodeURIComponent(redirectUri)}` +
          `&state=${encodeURIComponent(state)}` +
          `&code_challenge=${encodeURIComponent(challenge)}` +
          `&code_challenge_method=S256`;
        return jsonResponse({ authUrl });
      }

      const tkDel = path.match(/^\/api\/admin\/profile\/([1-6])\/trakt$/);
      if (tkDel && request.method === "DELETE") {
        const pid = tkDel[1];
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await storeGet(env, `profile_state:${pid}`);
        if (prevRaw) {
          try {
            st = JSON.parse(prevRaw) as Record<string, unknown>;
          } catch {
            st = {};
          }
        }
        st.watchHistoryGrant = null;
        delete st.traktUser;
        st.traktUpdatedAt = nowSec;
        st.updatedAt = nowSec;
        await storePut(env, `profile_state:${pid}`, JSON.stringify(st));
        return jsonResponse({ ok: true });
      }

      const histDel = path.match(/^\/api\/admin\/profile\/([1-6])\/history$/);
      if (histDel && request.method === "DELETE") {
        const pid = histDel[1];
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await storeGet(env, `profile_state:${pid}`);
        if (prevRaw) {
          try {
            st = JSON.parse(prevRaw) as Record<string, unknown>;
          } catch {
            st = {};
          }
        }
        st.lib = {};
        st.cwDismissed = {};
        st.historyResetAt = nowSec;
        st.updatedAt = nowSec;
        await storePut(env, `profile_state:${pid}`, JSON.stringify(st));
        return jsonResponse({ ok: true });
      }

      const inhMatch = path.match(/^\/api\/admin\/profile\/([1-6])\/addons-inherit$/);
      if (inhMatch && request.method === "PUT") {
        const pid = inhMatch[1];
        const body = (await request.json().catch(() => null)) as { inherit?: boolean } | null;
        const inherit = !!body?.inherit;
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await storeGet(env, `profile_state:${pid}`);
        if (prevRaw) {
          try {
            st = JSON.parse(prevRaw) as Record<string, unknown>;
          } catch {
            st = {};
          }
        }
        const prefs = (st.prefs && typeof st.prefs === "object" ? st.prefs : {}) as Record<string, string>;
        prefs.inheritStremioAddons = inherit ? "true" : "false";
        st.prefs = prefs;
        st.addonsUpdatedAt = nowSec;
        st.updatedAt = nowSec;
        await storePut(env, `profile_state:${pid}`, JSON.stringify(st));
        return jsonResponse({ ok: true, inherit });
      }

      const adMatch = path.match(/^\/api\/admin\/profile\/([1-6])\/addons$/);
      if (adMatch && (request.method === "POST" || request.method === "DELETE")) {
        const pid = adMatch[1];
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await storeGet(env, `profile_state:${pid}`);
        if (prevRaw) {
          try {
            st = JSON.parse(prevRaw) as Record<string, unknown>;
          } catch {
            st = {};
          }
        }
        const curList = (Array.isArray(st.profileAddons) ? st.profileAddons : []) as Array<{
          transportUrl: string;
          manifest: { id?: string; name?: string; version?: string };
        }>;
        if (request.method === "POST") {
          const body = (await request.json().catch(() => null)) as { url?: string } | null;
          let rawUrl = (body?.url || "").trim();
          if (!rawUrl) return jsonResponse({ error: "Informe a URL do addon" }, 400);
          if (rawUrl.startsWith("stremio://")) rawUrl = "https://" + rawUrl.slice("stremio://".length);
          if (!/^https?:\/\//i.test(rawUrl)) return jsonResponse({ error: "URL inválida (use https:// ou stremio://)" }, 400);
          if (!rawUrl.endsWith("/manifest.json")) rawUrl = rawUrl.replace(/\/+$/, "") + "/manifest.json";
          const mr = await fetch(rawUrl, { headers: { "user-agent": "CinePaulo-CloudSync/1.0" } });
          if (!mr.ok) return jsonResponse({ error: `Falha ao baixar manifest.json (HTTP ${mr.status})` }, 400);
          const manifest = (await mr.json().catch(() => null)) as { id?: string; name?: string; version?: string } | null;
          if (!manifest || typeof manifest !== "object" || !manifest.id || !manifest.name) {
            return jsonResponse({ error: "manifest.json inválido (faltando id ou name)" }, 400);
          }
          const filtered = curList.filter((a) => a && a.transportUrl !== rawUrl);
          filtered.push({ transportUrl: rawUrl, manifest });
          st.profileAddons = filtered;
        } else {
          const body = (await request.json().catch(() => null)) as { transportUrl?: string } | null;
          const tu = (body?.transportUrl || "").trim();
          st.profileAddons = curList.filter((a) => a && a.transportUrl !== tu);
        }
        st.addonsUpdatedAt = nowSec;
        st.updatedAt = nowSec;
        await storePut(env, `profile_state:${pid}`, JSON.stringify(st));
        const summary = (st.profileAddons as Array<{ transportUrl: string; manifest?: { id?: string; name?: string; version?: string } }>).map(
          (a) => ({
            id: a.manifest?.id || "",
            name: a.manifest?.name || "",
            version: a.manifest?.version || "",
            transportUrl: a.transportUrl,
          }),
        );
        return jsonResponse({ ok: true, profileAddons: summary });
      }

      // Per-profile Saved Letterboxd Lists (from ANY public user): POST/DELETE /api/admin/profile/:id/letterboxd-lists
      const lbSavedMatch = path.match(/^\/api\/admin\/profile\/([1-6])\/letterboxd-lists$/);
      if (lbSavedMatch && (request.method === "POST" || request.method === "DELETE")) {
        const pid = lbSavedMatch[1];
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await storeGet(env, `profile_state:${pid}`);
        if (prevRaw) {
          try {
            st = JSON.parse(prevRaw) as Record<string, unknown>;
          } catch {
            st = {};
          }
        }
        const prefs = (st.prefs && typeof st.prefs === "object" ? st.prefs : {}) as Record<string, string>;
        let cur: SavedLbList[] = [];
        if (prefs.letterboxdLists) {
          try {
            const p = JSON.parse(prefs.letterboxdLists) as SavedLbList[];
            if (Array.isArray(p)) cur = p;
          } catch {
            cur = [];
          }
        }
        if (request.method === "POST") {
          const body = (await request.json().catch(() => null)) as { url?: string } | null;
          const parsed = parseLetterboxdListInput(body?.url || "");
          if (!parsed) return jsonResponse({ error: "Link inválido — cole https://letterboxd.com/usuario/list/nome/ ou usuario/slug" }, 400);
          const cfg = await getConfig(env);
          let info: { title: string; user: string; slug: string; posters: string[]; backdrop: string; count: number };
          try {
            info = await getLetterboxdListInfo(env, parsed.user, parsed.slug, cfg.tmdbApiKey);
          } catch (e) {
            return jsonResponse({ error: `Lista não encontrada ou privada (${e instanceof Error ? e.message : "erro"})` }, 400);
          }
          const filtered = cur.filter((x) => !(x.u === info.user && x.s === info.slug));
          filtered.unshift({ u: info.user, s: info.slug, t: info.title.slice(0, 96), p: info.posters.slice(0, 4), bg: info.backdrop });
          cur = filtered.slice(0, 24);
        } else {
          const body = (await request.json().catch(() => null)) as { u?: string; s?: string } | null;
          const du = sanitizeLbToken(body?.u || "");
          const ds = sanitizeLbToken(body?.s || "");
          cur = cur.filter((x) => !(x.u === du && x.s === ds));
        }
        prefs.letterboxdLists = JSON.stringify(cur);
        st.prefs = prefs;
        st.lbListsUpdatedAt = nowSec;
        st.updatedAt = nowSec;
        await storePut(env, `profile_state:${pid}`, JSON.stringify(st));
        return jsonResponse({ ok: true, savedLbLists: cur });
      }
      return jsonResponse({ error: "not_found" }, 404);
    }

    // Avatar Hub API: GET /api/avatars?cat=list|<cat>&page=<n>&limit=<m>
    // Public catalog of user's own GitHub avatars (separated first) + curated Netflix/Disney+/Prime/Xbox/PS/Series packs
    if (request.method === "GET" && path === "/api/avatars") {
      const cat = (url.searchParams.get("cat") || "list").trim();
      const force = url.searchParams.get("refresh") === "1";
      const mine = await getMineAvatars(env, force);
      if (cat === "mine") {
        const page = Math.max(0, Number(url.searchParams.get("page") || "0") || 0);
        const limit = Math.min(120, Math.max(12, Number(url.searchParams.get("limit") || "60") || 60));
        const slice = mine.slice(page * limit, (page + 1) * limit);
        return new Response(
          JSON.stringify({ cat: "mine", page, limit, total: mine.length, hasMore: (page + 1) * limit < mine.length, items: slice }),
          { headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=180" } },
        );
      }
      const comm = await getCommunityAvatars(env, force);
      if (cat === "list") {
        const categories = [
          { id: "mine", label: "★ Meus Avatares", group: "mine", count: mine.length },
          ...COMMUNITY_CAT_DEFS.map((d) => ({
            id: d.id,
            label: d.label,
            group: "community",
            count: (comm.cats[d.id] || []).length,
          })).filter((c) => c.count > 0),
        ];
        return new Response(JSON.stringify({ categories }), {
          headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=300" },
        });
      }
      const all = comm.cats[cat] || [];
      const page = Math.max(0, Number(url.searchParams.get("page") || "0") || 0);
      const limit = Math.min(120, Math.max(12, Number(url.searchParams.get("limit") || "60") || 60));
      const slice = all.slice(page * limit, (page + 1) * limit);
      return new Response(
        JSON.stringify({ cat, page, limit, total: all.length, hasMore: (page + 1) * limit < all.length, items: slice }),
        { headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=1800" } },
      );
    }

    // Letterboxd Public Catalog & Per-Profile Watchlist/Diary/Lists API (heavily cached in D1 + Edge)
    if (request.method === "GET" && path === "/api/letterboxd/featured") {
      return new Response(JSON.stringify({ lists: LETTERBOXD_FEATURED_LISTS }), {
        headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=3600" },
      });
    }

    const lbInfoMatch = path.match(/^\/api\/letterboxd\/list-info\/([^/]+)\/([^/]+)$/);
    if (request.method === "GET" && lbInfoMatch) {
      const user = sanitizeLbToken(decodeURIComponent(lbInfoMatch[1]));
      const slug = sanitizeLbToken(decodeURIComponent(lbInfoMatch[2]));
      if (!user || !slug) return jsonResponse({ error: "invalid_list" }, 400);
      try {
        const cfg = await getConfig(env);
        const info = await getLetterboxdListInfo(env, user, slug, cfg.tmdbApiKey);
        return new Response(JSON.stringify(info), {
          headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=1800" },
        });
      } catch (e) {
        return jsonResponse({ error: e instanceof Error ? e.message : "letterboxd_error" }, 404);
      }
    }

    const lbUserMatch = path.match(/^\/api\/letterboxd\/user\/([^/]+)$/);
    if (request.method === "GET" && lbUserMatch) {
      const user = sanitizeLbToken(decodeURIComponent(lbUserMatch[1]));
      if (!user) return jsonResponse({ error: "invalid_username" }, 400);
      try {
        const cfg = await getConfig(env);
        const data = await getLetterboxdUserOverview(env, user, cfg.tmdbApiKey);
        return new Response(JSON.stringify(data), {
          headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=600" },
        });
      } catch (e) {
        const msg = e instanceof Error ? e.message : "letterboxd_error";
        return jsonResponse({ error: msg, username: user, diary: [], lists: [] }, 404);
      }
    }

    const lbWlMatch = path.match(/^\/api\/letterboxd\/watchlist\/([^/]+)$/);
    if (request.method === "GET" && lbWlMatch) {
      const user = sanitizeLbToken(decodeURIComponent(lbWlMatch[1]));
      const page = Math.max(1, Math.min(50, Number(url.searchParams.get("page") || "1") || 1));
      if (!user) return jsonResponse({ error: "invalid_username" }, 400);
      try {
        const cfg = await getConfig(env);
        const data = await getLetterboxdPaged(env, "watchlist", user, "", page, cfg.tmdbApiKey);
        return new Response(JSON.stringify(data), {
          headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=900" },
        });
      } catch (e) {
        const msg = e instanceof Error ? e.message : "letterboxd_error";
        return jsonResponse({ error: msg, title: `Watchlist de @${user}`, page, hasMore: false, items: [] }, 404);
      }
    }

    const lbListMatch = path.match(/^\/api\/letterboxd\/list\/([^/]+)\/([^/]+)$/);
    if (request.method === "GET" && lbListMatch) {
      const user = sanitizeLbToken(decodeURIComponent(lbListMatch[1]));
      const slug = sanitizeLbToken(decodeURIComponent(lbListMatch[2]));
      const page = Math.max(1, Math.min(50, Number(url.searchParams.get("page") || "1") || 1));
      if (!user || !slug) return jsonResponse({ error: "invalid_list" }, 400);
      try {
        const cfg = await getConfig(env);
        const data = await getLetterboxdPaged(env, "list", user, slug, page, cfg.tmdbApiKey);
        return new Response(JSON.stringify(data), {
          headers: { "content-type": "application/json; charset=utf-8", "cache-control": "public, max-age=1800" },
        });
      } catch (e) {
        const msg = e instanceof Error ? e.message : "letterboxd_error";
        return jsonResponse({ error: msg, title: slug, page, hasMore: false, items: [] }, 404);
      }
    }

    // TV-initiated 1-Click Trakt PKCE Quick-Link: POST /api/profile/:id/trakt/quick-link
    const qlMatch = path.match(/^\/api\/profile\/([1-6])\/trakt\/quick-link$/);
    if (qlMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = qlMatch[1];
      const cfg = await getConfig(env);
      if (!cfg.trakt?.client_id) {
        return jsonResponse({ error: "trakt_client_id_missing" }, 400);
      }
      const verifier = randomVerifier();
      const challenge = await pkceChallenge(verifier);
      const state = randomToken().slice(0, 24);
      const shortCode = randomToken().slice(0, 10);
      const redirectUri = `${url.origin}/api/trakt/callback`;
      await storePut(env, `pkce:${state}`, JSON.stringify({ pid, verifier, redirectUri, fromTv: true }), 600);
      const authUrl =
        `https://auth.trakt.tv/oauth/authorize?response_type=code` +
        `&client_id=${encodeURIComponent(cfg.trakt.client_id)}` +
        `&redirect_uri=${encodeURIComponent(redirectUri)}` +
        `&state=${encodeURIComponent(state)}` +
        `&code_challenge=${encodeURIComponent(challenge)}` +
        `&code_challenge_method=S256`;
      await storePut(env, `qtrakt:${shortCode}`, JSON.stringify({ authUrl, pid }), 600);
      return jsonResponse({ url: `${url.origin}/q/${shortCode}`, expiresIn: 600 });
    }

    // Bidirectional TV -> Cloud Sync profile metadata edit: PUT /api/profile/:id/meta
    const metaMatch = path.match(/^\/api\/profile\/([1-6])\/meta$/);
    if (metaMatch && request.method === "PUT") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(metaMatch[1]);
      const body = (await request.json().catch(() => null)) as {
        name?: string;
        color?: string;
        avatar?: string;
        pin?: string | null;
        letterboxd?: string | null;
      } | null;
      if (!body || typeof body !== "object") return jsonResponse({ error: "invalid_body" }, 400);
      const cfg = await getConfig(env);
      const nowSec = Math.floor(Date.now() / 1000);
      let prof = cfg.profiles.find((p) => p.id === pid);
      if (!prof) {
        if (cfg.profiles.length >= 6) return jsonResponse({ error: "max_profiles" }, 400);
        prof = { id: pid, name: `Perfil ${pid}`, color: "#1E88E5", avatar: "", pin: "", letterboxd: "", made: nowSec };
        cfg.profiles.push(prof);
      }
      if (typeof body.name === "string") {
        const nm = body.name.trim().slice(0, 24);
        if (nm) prof.name = nm;
      }
      if (typeof body.color === "string" && /^#?[0-9a-fA-F]{6}$/.test(body.color.trim())) {
        const c = body.color.trim();
        prof.color = c.startsWith("#") ? c.toUpperCase() : `#${c.toUpperCase()}`;
      }
      if (typeof body.avatar === "string") {
        prof.avatar = body.avatar.trim().slice(0, 512);
      }
      if (body.pin !== undefined) {
        prof.pin = body.pin ? String(body.pin).trim().slice(0, 8) : "";
      }
      if (body.letterboxd !== undefined) {
        prof.letterboxd = body.letterboxd ? sanitizeLbToken(String(body.letterboxd)).slice(0, 40) : "";
      }
      cfg.updatedAt = nowSec;
      await storePut(env, "config", JSON.stringify(cfg));
      return jsonResponse({ ok: true, profile: prof, updatedAt: cfg.updatedAt });
    }

    // Device Sync endpoints
    if (path === "/api/state" && request.method === "GET") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const cfg = await getConfig(env);
      const redirectUri = `${url.origin}/api/trakt/callback`;
      const profileStates = await getProfileStates(env, cfg.profiles, cfg, redirectUri);
      for (const p of cfg.profiles) {
        const k = String(p.id);
        const existing = (profileStates[k] && typeof profileStates[k] === "object"
          ? profileStates[k]
          : { updatedAt: p.made || Math.floor(Date.now() / 1000) }) as Record<string, unknown>;
        const prefs = (existing.prefs && typeof existing.prefs === "object" ? existing.prefs : {}) as Record<string, string>;
        let touched = false;
        if (!prefs.inheritStremioAddons) {
          prefs.inheritStremioAddons = "false";
          touched = true;
        }
        // Mirror Web Panel Letterboxd username into profile prefs when newer or missing locally
        const lbFromCfg = sanitizeLbToken(p.letterboxd || "");
        const stTs = typeof existing.updatedAt === "number" ? existing.updatedAt : 0;
        if (lbFromCfg && (!prefs.letterboxdUser || (cfg.updatedAt || 0) > stTs)) {
          prefs.letterboxdUser = lbFromCfg;
          touched = true;
        }
        if (touched) {
          existing.prefs = prefs;
          profileStates[k] = existing;
        }
      }
      return jsonResponse({
        profiles: cfg.profiles,
        theme: cfg.theme,
        trakt: cfg.trakt || null,
        tmdbApiKey: cfg.tmdbApiKey || "",
        iptvPlaylists: Array.isArray(cfg.iptvPlaylists) ? cfg.iptvPlaylists : [],
        globalAddons: Array.isArray(cfg.globalAddons) ? cfg.globalAddons : [],
        updatedAt: cfg.updatedAt,
        profileStates,
      });
    }

    const profMatch = path.match(/^\/api\/profile\/([1-6])\/state$/);
    if (profMatch && request.method === "PUT") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = profMatch[1];
      const text = await request.text();
      if (text.length > 512 * 1024) return jsonResponse({ error: "payload_too_large" }, 413);
      const incoming = JSON.parse(text) as Record<string, unknown>;
      const inTs = typeof incoming.updatedAt === "number" ? incoming.updatedAt : Math.floor(Date.now() / 1000);
      let prev: Record<string, unknown> = {};
      const prevRaw = await storeGet(env, `profile_state:${pid}`);
      if (prevRaw) {
        try {
          prev = JSON.parse(prevRaw) as Record<string, unknown>;
        } catch {
          prev = {};
        }
      }
      // Protect Web Panel Trakt tokens: a TV push with missing/null watchHistoryGrant must NEVER wipe
      // an existing Trakt token on the server! Disconnect happens exclusively via DELETE /api/admin/trakt/:id.
      const prevTraktTs = typeof prev.traktUpdatedAt === "number" ? prev.traktUpdatedAt : 0;
      const prevGrant = prev.watchHistoryGrant as { token?: string; service?: string } | null | undefined;
      const inGrant = incoming.watchHistoryGrant as { token?: string; service?: string } | null | undefined;
      if (prevTraktTs > inTs || (prevGrant?.token && !inGrant?.token)) {
        incoming.watchHistoryGrant = prev.watchHistoryGrant ?? null;
        if (prev.traktUser) incoming.traktUser = prev.traktUser;
        if (prevTraktTs) incoming.traktUpdatedAt = prevTraktTs;
      } else if (prev.traktUser && inGrant?.token && prevGrant?.token === inGrant.token) {
        incoming.traktUser = prev.traktUser;
      }
      // Protect newer Web Panel history reset from a stale TV push
      const prevResetTs = typeof prev.historyResetAt === "number" ? prev.historyResetAt : 0;
      if (prevResetTs > inTs) {
        incoming.lib = {};
        incoming.cwDismissed = {};
        incoming.historyResetAt = prevResetTs;
      }
      // Protect Web Panel exclusive addons: TVs never add/remove profileAddons, so a TV push with missing/empty
      // profileAddons must NEVER wipe existing server profileAddons! Also protect newer inheritStremioAddons toggle.
      const prevAddonsTs = typeof prev.addonsUpdatedAt === "number" ? prev.addonsUpdatedAt : 0;
      const prevCustom = Array.isArray(prev.profileAddons) ? prev.profileAddons : [];
      const inCustom = Array.isArray(incoming.profileAddons) ? incoming.profileAddons : [];
      if (prevAddonsTs > inTs || (prevCustom.length > 0 && inCustom.length === 0)) {
        incoming.profileAddons = prevCustom;
        if (prevAddonsTs) incoming.addonsUpdatedAt = prevAddonsTs;
      }
      if (prevAddonsTs > inTs) {
        const prevPrefs = (prev.prefs && typeof prev.prefs === "object" ? prev.prefs : {}) as Record<string, string>;
        const inPrefs = (incoming.prefs && typeof incoming.prefs === "object" ? incoming.prefs : {}) as Record<string, string>;
        if (prevPrefs.inheritStremioAddons) inPrefs.inheritStremioAddons = prevPrefs.inheritStremioAddons;
        incoming.prefs = inPrefs;
      }
      // Protect newer Web Panel saved Letterboxd lists from a stale TV push
      const prevLbTs = typeof prev.lbListsUpdatedAt === "number" ? prev.lbListsUpdatedAt : 0;
      if (prevLbTs > inTs) {
        const prevPrefs = (prev.prefs && typeof prev.prefs === "object" ? prev.prefs : {}) as Record<string, string>;
        const inPrefs = (incoming.prefs && typeof incoming.prefs === "object" ? incoming.prefs : {}) as Record<string, string>;
        if (prevPrefs.letterboxdLists !== undefined) inPrefs.letterboxdLists = prevPrefs.letterboxdLists;
        incoming.prefs = inPrefs;
        incoming.lbListsUpdatedAt = prevLbTs;
      }
      incoming.updatedAt = Math.max(inTs, prevTraktTs, prevResetTs, prevAddonsTs, prevLbTs);
      // Skip redundant write if content hasn't changed (ignoring updatedAt)
      const cmpPrev = { ...prev, updatedAt: 0 };
      const cmpNext = { ...incoming, updatedAt: 0 };
      if (prevRaw && JSON.stringify(cmpPrev) === JSON.stringify(cmpNext)) {
        const curTs = typeof prev.updatedAt === "number" ? prev.updatedAt : (incoming.updatedAt as number);
        return jsonResponse({ ok: true, profileId: Number(pid), unchanged: true, updatedAt: curTs });
      }
      await storePut(env, `profile_state:${pid}`, JSON.stringify(incoming));
      // Mirror TV-updated letterboxdUser back to GlobalConfig profile card so Web Panel stays in sync
      const inPrefsLb = (incoming.prefs && typeof incoming.prefs === "object"
        ? (incoming.prefs as Record<string, string>).letterboxdUser
        : undefined);
      if (typeof inPrefsLb === "string") {
        const cleanLb = sanitizeLbToken(inPrefsLb).slice(0, 40);
        const cfg = await getConfig(env);
        const p = cfg.profiles.find((x) => x.id === Number(pid));
        if (p && (p.letterboxd || "") !== cleanLb) {
          p.letterboxd = cleanLb;
          await storePut(env, "config", JSON.stringify(cfg));
        }
      }
      return jsonResponse({ ok: true, profileId: Number(pid), updatedAt: incoming.updatedAt });
    }

    // =========================================================================
    // CinePaulo Native Subtitle Translation via Cloudflare Workers AI (m2m100-1.2b)
    // Official Cloudflare AI binding: 10,000 free neurons/day (~10 full movies/day),
    // zero CAPTCHAs, zero scraping blocks, authenticated per paired TV!
    // =========================================================================
    if (path === "/api/translate" && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      if (!env.AI) return jsonResponse({ error: "ai_not_bound" }, 503);
      const body = (await request.json().catch(() => null)) as {
        source?: string;
        target?: string;
        texts?: unknown;
      } | null;
      if (!body || !Array.isArray(body.texts) || body.texts.length === 0) {
        return jsonResponse({ error: "invalid_texts" }, 400);
      }
      const normM2m = (raw: string | undefined, fallback: string): string => {
        const s = (raw || "").trim().toLowerCase().replace("_", "-");
        if (!s || s === "auto" || s === "und") return fallback;
        const map: Record<string, string> = {
          pob: "pt", por: "pt", "pt-br": "pt", "pt-pt": "pt", pt: "pt",
          eng: "en", en: "en",
          spa: "es", es: "es",
          fre: "fr", fra: "fr", fr: "fr",
          ger: "de", deu: "de", de: "de",
          ita: "it", it: "it",
          dut: "nl", nld: "nl", nl: "nl",
          pol: "pl", pl: "pl",
          rus: "ru", ru: "ru",
          tur: "tr", tr: "tr",
          ara: "ar", ar: "ar",
          jpn: "ja", ja: "ja",
          kor: "ko", ko: "ko",
          chi: "zh", zho: "zh", "zh-cn": "zh", "zh-tw": "zh", zh: "zh",
          hin: "hi", hi: "hi",
          swe: "sv", sv: "sv",
          nor: "no", no: "no",
          dan: "da", da: "da",
          fin: "fi", fi: "fi",
          ces: "cs", cze: "cs", cs: "cs",
          ron: "ro", rum: "ro", ro: "ro",
          hun: "hu", hu: "hu",
          ell: "el", gre: "el", el: "el",
          heb: "he", he: "he",
          ukr: "uk", uk: "uk",
          ind: "id", id: "id",
          vie: "vi", vi: "vi",
          tha: "th", th: "th",
        };
        if (map[s]) return map[s];
        const dash = s.indexOf("-");
        if (dash > 0 && map[s.slice(0, dash)]) return map[s.slice(0, dash)];
        return s.length === 2 ? s : fallback;
      };
      const targetLang = normM2m(body.target, "pt");
      const sourceLang = normM2m(body.source, "en");
      const texts = body.texts.slice(0, 16).map((t) => String(t ?? "").slice(0, 600));
      if (sourceLang === targetLang) {
        return jsonResponse({ ok: true, translations: texts });
      }
      try {
        // Translate each cue individually in parallel via Workers AI m2m100-1.2b
        // Guarantees 100% 1-to-1 cue alignment (zero delimiter drift or cue shifting)
        const out = await Promise.all(
          texts.map(async (text) => {
            const trimmed = text.trim();
            if (!trimmed) return text;
            const one = (await env.AI!.run("@cf/meta/m2m100-1.2b", {
              text: trimmed,
              source_lang: sourceLang,
              target_lang: targetLang,
            })) as { translated_text?: string };
            return one?.translated_text ? String(one.translated_text) : text;
          }),
        );
        return jsonResponse({ ok: true, source: sourceLang, target: targetLang, translations: out });
      } catch (err) {
        return jsonResponse({ error: "translate_failed", detail: String(err) }, 502);
      }
    }

    // =========================================================================
    // CinePaulo Native Watch Party + Family Recommendations (D1 Free Tier)
    // =========================================================================
    const normPartyCode = (raw: string): string => {
      const clean = decodeURIComponent(raw || "").toUpperCase().replace(/[^A-Z0-9]/g, "");
      if (clean.startsWith("CP") && clean.length >= 6) return `CP-${clean.slice(2, 6)}`;
      if (clean.length === 4) return `CP-${clean}`;
      return clean.slice(0, 10);
    };
    const genPartyCode = (): string => {
      const chars = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
      let s = "";
      const b = new Uint8Array(4);
      crypto.getRandomValues(b);
      for (let i = 0; i < 4; i++) s += chars[b[i] % chars.length];
      return `CP-${s}`;
    };

    // Unified lightweight inbox poll (Watch Party invite + unseen recommendations + latestRec + quick messages + family activity presence)
    const inboxMatch = path.match(/^\/api\/profile\/([1-6])\/inbox$/);
    if (inboxMatch && request.method === "GET") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(inboxMatch[1]);
      const nowMs = Date.now();
      const nowSec = Math.floor(nowMs / 1000);

      // Update live family presence heartbeat inside the SAME inbox poll (zero extra Worker calls!)
      const actState = (url.searchParams.get("act") || "").slice(0, 16);
      const actTitle = (url.searchParams.get("title") || "").slice(0, 120);
      const actEp = (url.searchParams.get("ep") || "").slice(0, 24);
      const actName = (url.searchParams.get("name") || "").slice(0, 48);
      let presenceMap: Record<string, {
        profileId: number; name: string; state: string; title: string; ep: string; updatedAt: number;
      }> = {};
      // Single batched D1 SELECT for all 4 inbox keys (cuts D1 read queries by 75%!)
      const inboxObj = await storeGetBatch(env, [
        "family_presence",
        `wp_invite:${pid}`,
        `recs_inbox:${pid}`,
        `msg_box:${pid}`,
      ]);
      const presRaw = inboxObj["family_presence"] ?? null;
      if (presRaw) {
        try {
          presenceMap = JSON.parse(presRaw) as typeof presenceMap;
        } catch {
          presenceMap = {};
        }
      }
      if (actState === "menu" || actState === "watching") {
        const key = String(pid);
        const prev = presenceMap[key];
        const changed = !prev || prev.state !== actState || prev.title !== actTitle || prev.ep !== actEp ||
          (actName && prev.name !== actName) || (nowSec - (prev.updatedAt || 0) >= 45);
        if (changed) {
          presenceMap[key] = {
            profileId: pid,
            name: actName || prev?.name || `Perfil ${pid}`,
            state: actState,
            title: actState === "watching" ? actTitle : "",
            ep: actState === "watching" ? actEp : "",
            updatedAt: nowSec,
          };
          await storePut(env, "family_presence", JSON.stringify(presenceMap), 3600);
        }
      }
      const activities: Array<{
        profileId: number; name: string; state: string; title: string; ep: string; agoSec: number;
      }> = [];
      for (const k of Object.keys(presenceMap)) {
        const p = presenceMap[k];
        if (!p || !p.profileId) continue;
        const ago = Math.max(0, nowSec - (p.updatedAt || 0));
        const online = ago <= 75;
        activities.push({
          profileId: p.profileId,
          name: p.name || `Perfil ${p.profileId}`,
          state: online ? p.state : "offline",
          title: online && p.state === "watching" ? (p.title || "") : "",
          ep: online && p.state === "watching" ? (p.ep || "") : "",
          agoSec: ago,
        });
      }

      let invite: Record<string, unknown> | null = null;
      const invRaw = inboxObj[`wp_invite:${pid}`] ?? null;
      if (invRaw) {
        try {
          const inv = JSON.parse(invRaw) as { code?: string; fromName?: string; fromAvatar?: string; fromProfileId?: number; atMs?: number };
          if (inv.code) {
            const roomRaw = await storeGet(env, `wp_room:${inv.code}`);
            if (roomRaw) {
              const room = JSON.parse(roomRaw) as {
                ended?: boolean; code: string; media?: Record<string, unknown>; posMs?: number;
                stateAtMs?: number; paused?: boolean; rate?: number; hostName?: string; members?: unknown[];
              };
              if (!room.ended) {
                const elapsed = room.paused ? 0 : Math.max(0, nowMs - (room.stateAtMs || nowMs)) * (room.rate || 1);
                invite = {
                  code: room.code,
                  fromProfileId: inv.fromProfileId || 0,
                  fromName: inv.fromName || room.hostName || "CinePaulo",
                  fromAvatar: inv.fromAvatar || "",
                  media: room.media || {},
                  posMs: Math.round((room.posMs || 0) + elapsed),
                  paused: !!room.paused,
                  memberCount: Array.isArray(room.members) ? room.members.length : 1,
                  atMs: inv.atMs || nowMs,
                };
              }
            }
          }
        } catch {
          // ignore corrupted invite
        }
      }

      let unseenRecs = 0;
      let recsVersion = 0;
      let latestRec: Record<string, unknown> | null = null;
      const unseenRecList: Array<Record<string, unknown>> = [];
      const recsRaw = inboxObj[`recs_inbox:${pid}`] ?? null;
      if (recsRaw) {
        try {
          const parsed = JSON.parse(recsRaw) as { version?: number; items?: Array<Record<string, unknown>> };
          recsVersion = parsed.version || 0;
          if (Array.isArray(parsed.items)) {
            for (const r of parsed.items) {
              if (!r.seen) {
                unseenRecs++;
                if (!latestRec) latestRec = r;
                if (unseenRecList.length < 16) unseenRecList.push(r);
              }
            }
          }
        } catch {
          // ignore
        }
      }

      let unreadMsgCount = 0;
      let msgBoxVersion = 0;
      let newestMsgId = "";
      let latestUnreadMsg: Record<string, unknown> | null = null;
      const unreadMessages: Array<Record<string, unknown>> = [];
      const boxRaw = inboxObj[`msg_box:${pid}`] ?? null;
      if (boxRaw) {
        try {
          const parsed = JSON.parse(boxRaw) as { version?: number; items?: Array<Record<string, unknown>> };
          msgBoxVersion = parsed.version || 0;
          if (Array.isArray(parsed.items)) {
            if (parsed.items.length > 0 && parsed.items[0]?.id) {
              newestMsgId = String(parsed.items[0].id);
            }
            for (const m of parsed.items) {
              if (!m.read) {
                unreadMsgCount++;
                if (!latestUnreadMsg) latestUnreadMsg = m;
                if (unreadMessages.length < 16) unreadMessages.push(m);
              }
            }
          }
        } catch {
          // ignore
        }
      }

      return jsonResponse({
        ok: true,
        serverNowMs: nowMs,
        serverNowSec: nowSec,
        invite,
        unseenRecs,
        recsVersion,
        latestRec,
        unseenRecList,
        message: latestUnreadMsg,
        unreadMessages,
        newestMsgId,
        unreadMsgCount,
        msgBoxVersion,
        activities,
      });
    }

    // Persistent Family Message Box API (supports offline accumulation without flooding!)
    if (path === "/api/messages/send" && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const fromPid = Number(body.fromProfileId || 1);
      const fromName = String(body.fromName || "CinePaulo").slice(0, 48);
      const fromAvatar = String(body.fromAvatar || "").slice(0, 400);
      const text = String(body.text || "").trim().slice(0, 140);
      const effect = String(body.effect || "greeting").slice(0, 24);
      if (!text) return jsonResponse({ error: "missing_text" }, 400);
      const targets = Array.isArray(body.toProfileIds)
        ? body.toProfileIds.map(Number).filter((x) => x >= 1 && x <= 6 && x !== fromPid)
        : [];
      const nowSec = Math.floor(Date.now() / 1000);
      const msgId = `${Date.now()}-${fromPid}`;
      for (const pid of targets) {
        let box: { version: number; items: Array<Record<string, unknown>> } = { version: 0, items: [] };
        const raw = await storeGet(env, `msg_box:${pid}`);
        if (raw) {
          try {
            const p = JSON.parse(raw) as { version?: number; items?: Array<Record<string, unknown>> };
            box = { version: p.version || 0, items: Array.isArray(p.items) ? p.items : [] };
          } catch {
            // reset
          }
        }
        box.items.unshift({
          id: msgId,
          fromProfileId: fromPid,
          fromName,
          fromAvatar,
          text,
          effect,
          createdAt: nowSec,
          read: false,
        });
        if (box.items.length > 30) box.items = box.items.slice(0, 30);
        box.version = (box.version || 0) + 1;
        await storePut(env, `msg_box:${pid}`, JSON.stringify(box));
      }
      return jsonResponse({ ok: true, id: msgId, sentTo: targets });
    }

    const msgAckMatch = path.match(/^\/api\/profile\/([1-6])\/message(?:\/ack|s\/read)$/);
    if (msgAckMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = msgAckMatch[1];
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const ackId = String(body.id || "");
      const ackIds = Array.isArray(body.ids) && body.ids.length > 0
        ? new Set(body.ids.map((x) => String(x)))
        : null;
      const markAll = body.all === true || (!ackId && !ackIds);
      const raw = await storeGet(env, `msg_box:${pid}`);
      if (raw) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<Record<string, unknown>> };
          if (Array.isArray(p.items)) {
            let changed = false;
            for (const m of p.items) {
              if (!m.read && (markAll || (ackId && m.id === ackId) || (ackIds && m.id && ackIds.has(String(m.id))))) {
                m.read = true;
                changed = true;
              }
            }
            if (changed) {
              await storePut(env, `msg_box:${pid}`, JSON.stringify({ version: (p.version || 0) + 1, items: p.items }));
            }
          }
        } catch {
          // ignore
        }
      }
      await storeDel(env, `msg_inbox:${pid}`);
      return jsonResponse({ ok: true });
    }

    const msgsGetMatch = path.match(/^\/api\/profile\/([1-6])\/messages$/);
    if (msgsGetMatch && request.method === "GET") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = msgsGetMatch[1];
      let box: { version: number; items: Array<Record<string, unknown>> } = { version: 0, items: [] };
      const raw = await storeGet(env, `msg_box:${pid}`);
      if (raw) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<Record<string, unknown>> };
          box = { version: p.version || 0, items: Array.isArray(p.items) ? p.items : [] };
        } catch {
          // ignore
        }
      }
      if (url.searchParams.get("markRead") === "1") {
        let changed = false;
        for (const m of box.items) {
          if (!m.read) {
            m.read = true;
            changed = true;
          }
        }
        if (changed) {
          box.version = (box.version || 0) + 1;
          await storePut(env, `msg_box:${pid}`, JSON.stringify(box));
        }
      }
      const unreadCount = box.items.filter((x) => !x.read).length;
      return jsonResponse({ ok: true, serverNowSec: Math.floor(Date.now() / 1000), version: box.version, unreadCount, items: box.items });
    }

    if (msgsGetMatch && request.method === "DELETE") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = msgsGetMatch[1];
      await storePut(env, `msg_box:${pid}`, JSON.stringify({ version: Math.floor(Date.now() / 1000), items: [] }));
      return jsonResponse({ ok: true });
    }

    const recsSeenMatch = path.match(/^\/api\/profile\/([1-6])\/recs\/seen$/);
    if (recsSeenMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(recsSeenMatch[1]);
      const body = (await request.json().catch(() => ({}))) as { ids?: unknown };
      const idSet = Array.isArray(body?.ids) && body.ids.length > 0
        ? new Set(body.ids.map((x) => String(x)))
        : null;
      const raw = await storeGet(env, `recs_inbox:${pid}`);
      if (raw) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<Record<string, unknown>> };
          if (Array.isArray(p.items)) {
            let changed = false;
            for (const it of p.items) {
              if (!it.seen && (!idSet || (it.id && idSet.has(String(it.id))))) {
                it.seen = true;
                changed = true;
              }
            }
            if (changed) await storePut(env, `recs_inbox:${pid}`, JSON.stringify(p));
          }
        } catch {
          // ignore
        }
      }
      return jsonResponse({ ok: true });
    }

    const recsDelImdbMatch = path.match(/^\/api\/profile\/([1-6])\/recs\/by-imdb\/([^/]+)$/);
    if (recsDelImdbMatch && request.method === "DELETE") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(recsDelImdbMatch[1]);
      const imdb = decodeURIComponent(recsDelImdbMatch[2]);
      const raw = await storeGet(env, `recs_inbox:${pid}`);
      if (raw) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<{ imdb?: string }> };
          const prev = Array.isArray(p.items) ? p.items : [];
          const items = prev.filter((x) => x.imdb !== imdb);
          if (items.length !== prev.length) {
            await storePut(env, `recs_inbox:${pid}`, JSON.stringify({ version: (p.version || 0) + 1, items }));
          }
        } catch {
          // ignore
        }
      }
      return jsonResponse({ ok: true });
    }

    const dismissInvMatch = path.match(/^\/api\/profile\/([1-6])\/invite\/dismiss$/);
    if (dismissInvMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      await storeDel(env, `wp_invite:${dismissInvMatch[1]}`);
      return jsonResponse({ ok: true });
    }

    // Create Watch Party room
    if (path === "/api/party/create" && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const nowMs = Date.now();
      let code = genPartyCode();
      for (let i = 0; i < 4; i++) {
        const exists = await storeGet(env, `wp_room:${code}`);
        if (!exists) break;
        code = genPartyCode();
      }
      const hostProfileId = Number(body.profileId || 1);
      const hostName = String(body.name || "CinePaulo").slice(0, 48);
      const hostAvatar = String(body.avatar || "").slice(0, 400);
      const deviceId = String(body.deviceId || `dev-${hostProfileId}`).slice(0, 64);
      const mediaIn = (body.media && typeof body.media === "object" ? body.media : {}) as Record<string, unknown>;
      const room = {
        code,
        hostProfileId,
        hostDeviceId: deviceId,
        hostName,
        hostAvatar,
        hostOnly: !!body.hostOnly,
        media: {
          type: String(mediaIn.type || "movie").slice(0, 16),
          metaId: String(mediaIn.metaId || "").slice(0, 48),
          videoId: String(mediaIn.videoId || "").slice(0, 64),
          title: String(mediaIn.title || "").slice(0, 140),
          episodeTitle: String(mediaIn.episodeTitle || "").slice(0, 140),
          poster: String(mediaIn.poster || "").slice(0, 320),
          season: Number(mediaIn.season ?? -1),
          episode: Number(mediaIn.episode ?? -1),
        },
        posMs: Math.max(0, Number(body.posMs || 0)),
        stateAtMs: nowMs,
        paused: !!body.paused,
        rate: Number(body.rate || 1) || 1,
        seq: 1,
        lastActor: hostName,
        lastAction: "",
        members: [{ profileId: hostProfileId, deviceId, name: hostName, avatar: hostAvatar, isHost: true, lastSeenMs: nowMs }],
        ended: false,
        createdAtMs: nowMs,
      };
      await storePut(env, `wp_room:${code}`, JSON.stringify(room), 14400);
      const inviteIds = Array.isArray(body.inviteProfileIds) ? body.inviteProfileIds.map(Number).filter((x) => x >= 1 && x <= 6 && x !== hostProfileId) : [];
      for (const targetPid of inviteIds) {
        await storePut(
          env,
          `wp_invite:${targetPid}`,
          JSON.stringify({ code, fromProfileId: hostProfileId, fromName: hostName, fromAvatar: hostAvatar, atMs: nowMs }),
          600,
        );
      }
      return jsonResponse({ ok: true, room, serverNowMs: nowMs });
    }

    const partyInviteMatch = path.match(/^\/api\/party\/([^/]+)\/invite$/);
    if (partyInviteMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const code = normPartyCode(partyInviteMatch[1]);
      const roomRaw = await storeGet(env, `wp_room:${code}`);
      if (!roomRaw) return jsonResponse({ error: "room_not_found" }, 404);
      const room = JSON.parse(roomRaw) as { ended?: boolean; hostProfileId: number; hostName: string; hostAvatar: string };
      if (room.ended) return jsonResponse({ error: "room_ended" }, 410);
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const fromPid = Number(body.profileId || room.hostProfileId);
      const fromName = String(body.name || room.hostName || "CinePaulo").slice(0, 48);
      const fromAvatar = String(body.avatar || room.hostAvatar || "").slice(0, 400);
      const nowMs = Date.now();
      let targets: number[] = [];
      if (body.all === true) {
        const cfg = await getConfig(env);
        targets = cfg.profiles.map((p) => p.id).filter((id) => id !== fromPid);
      } else if (Array.isArray(body.inviteProfileIds)) {
        targets = body.inviteProfileIds.map(Number).filter((x) => x >= 1 && x <= 6 && x !== fromPid);
      }
      for (const pid of targets) {
        await storePut(
          env,
          `wp_invite:${pid}`,
          JSON.stringify({ code, fromProfileId: fromPid, fromName, fromAvatar, atMs: nowMs }),
          600,
        );
      }
      return jsonResponse({ ok: true, invited: targets });
    }

    const partyJoinMatch = path.match(/^\/api\/party\/([^/]+)\/join$/);
    if (partyJoinMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const code = normPartyCode(partyJoinMatch[1]);
      const roomRaw = await storeGet(env, `wp_room:${code}`);
      if (!roomRaw) return jsonResponse({ error: "room_not_found" }, 404);
      const room = JSON.parse(roomRaw) as {
        ended?: boolean; code: string; hostDeviceId?: string;
        members: Array<{ profileId: number; deviceId: string; name: string; avatar: string; isHost?: boolean; lastSeenMs: number }>;
      };
      if (room.ended) return jsonResponse({ error: "room_ended" }, 410);
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const nowMs = Date.now();
      const pid = Number(body.profileId || 1);
      const deviceId = String(body.deviceId || `dev-${pid}`).slice(0, 64);
      const name = String(body.name || "Convidado").slice(0, 48);
      const avatar = String(body.avatar || "").slice(0, 400);
      room.members = (room.members || []).filter((m) => nowMs - m.lastSeenMs < 90000);
      const existing = room.members.find((m) => m.deviceId === deviceId);
      if (existing) {
        existing.name = name;
        existing.avatar = avatar;
        existing.lastSeenMs = nowMs;
      } else if (room.members.length < 8) {
        room.members.push({ profileId: pid, deviceId, name, avatar, isHost: deviceId === room.hostDeviceId, lastSeenMs: nowMs });
      }
      await storePut(env, `wp_room:${code}`, JSON.stringify(room), 14400);
      await storeDel(env, `wp_invite:${pid}`);
      return jsonResponse({ ok: true, room, serverNowMs: nowMs });
    }

    const partyStateMatch = path.match(/^\/api\/party\/([^/]+)\/state$/);
    if (partyStateMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const code = normPartyCode(partyStateMatch[1]);
      const roomRaw = await storeGet(env, `wp_room:${code}`);
      if (!roomRaw) return jsonResponse({ error: "room_not_found" }, 404);
      const room = JSON.parse(roomRaw) as Record<string, unknown>;
      if (room.ended) return jsonResponse({ error: "room_ended" }, 410);
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const nowMs = Date.now();
      const deviceId = String(body.deviceId || "");
      const isHost = deviceId && deviceId === room.hostDeviceId;
      if (room.hostOnly && !isHost && body.heartbeat !== true) {
        return jsonResponse({ ok: true, room, serverNowMs: nowMs, ignored: true });
      }
      const members = Array.isArray(room.members)
        ? (room.members as Array<{ deviceId: string; lastSeenMs: number }>).filter((m) => nowMs - m.lastSeenMs < 90000)
        : [];
      const me = members.find((m) => m.deviceId === deviceId);
      if (me) me.lastSeenMs = nowMs;
      room.members = members;
      if (body.heartbeat !== true) {
        if (typeof body.posMs === "number") {
          room.posMs = Math.max(0, body.posMs);
          room.stateAtMs = nowMs;
        }
        if (typeof body.paused === "boolean") room.paused = body.paused;
        if (typeof body.rate === "number" && body.rate > 0.2 && body.rate < 4) room.rate = body.rate;
        if (typeof body.hostOnly === "boolean" && isHost) room.hostOnly = body.hostOnly;
        if (body.media && typeof body.media === "object" && isHost) {
          room.media = body.media;
        }
        if (typeof body.actor === "string") room.lastActor = body.actor.slice(0, 48);
        if (typeof body.action === "string") room.lastAction = body.action.slice(0, 24);
        room.seq = Number(room.seq || 0) + 1;
      }
      await storePut(env, `wp_room:${code}`, JSON.stringify(room), 14400);
      return jsonResponse({ ok: true, room, serverNowMs: nowMs });
    }

    const partyLeaveMatch = path.match(/^\/api\/party\/([^/]+)\/leave$/);
    if (partyLeaveMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const code = normPartyCode(partyLeaveMatch[1]);
      const roomRaw = await storeGet(env, `wp_room:${code}`);
      if (!roomRaw) return jsonResponse({ ok: true });
      const room = JSON.parse(roomRaw) as Record<string, unknown>;
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const deviceId = String(body.deviceId || "");
      const isHost = deviceId && deviceId === room.hostDeviceId;
      if (body.end === true && isHost) {
        room.ended = true;
        room.seq = Number(room.seq || 0) + 1;
        await storePut(env, `wp_room:${code}`, JSON.stringify(room), 300);
        return jsonResponse({ ok: true, ended: true });
      }
      const members = Array.isArray(room.members)
        ? (room.members as Array<{ deviceId: string }>).filter((m) => m.deviceId !== deviceId)
        : [];
      room.members = members;
      if (members.length === 0) room.ended = true;
      await storePut(env, `wp_room:${code}`, JSON.stringify(room), members.length ? 14400 : 300);
      return jsonResponse({ ok: true });
    }

    const partyReactMatch = path.match(/^\/api\/party\/([^/]+)\/react$/);
    if (partyReactMatch && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const code = normPartyCode(partyReactMatch[1]);
      const roomRaw = await storeGet(env, `wp_room:${code}`);
      if (!roomRaw) return jsonResponse({ error: "room_not_found" }, 404);
      const room = JSON.parse(roomRaw) as Record<string, unknown>;
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const kind = String(body.kind || "love").slice(0, 16);
      const fromName = String(body.fromName || "CinePaulo").slice(0, 48);
      const fromProfileId = Number(body.fromProfileId || 1);
      const nowMs = Date.now();
      room.reaction = {
        id: `${nowMs}-${fromProfileId}`,
        fromProfileId,
        fromName,
        kind,
        atMs: nowMs,
      };
      await storePut(env, `wp_room:${code}`, JSON.stringify(room), 14400);
      return jsonResponse({ ok: true, reaction: room.reaction });
    }

    const partyGetMatch = path.match(/^\/api\/party\/([^/]+)$/);
    if (partyGetMatch && request.method === "GET") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const code = normPartyCode(partyGetMatch[1]);
      const roomRaw = await storeGet(env, `wp_room:${code}`);
      if (!roomRaw) return jsonResponse({ error: "room_not_found" }, 404);
      const room = JSON.parse(roomRaw) as Record<string, unknown>;
      const nowMs = Date.now();
      const dev = url.searchParams.get("dev") || "";
      if (dev && Array.isArray(room.members)) {
        const me = (room.members as Array<{ deviceId: string; lastSeenMs: number }>).find((m) => m.deviceId === dev);
        if (me && nowMs - me.lastSeenMs >= 15000) {
          me.lastSeenMs = nowMs;
          await storePut(env, `wp_room:${code}`, JSON.stringify(room), 14400);
        }
      }
      return jsonResponse({ ok: true, room, serverNowMs: nowMs });
    }

    // Family Recommendations API
    if (path === "/api/recs/send" && request.method === "POST") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const body = (await request.json().catch(() => ({}))) as Record<string, unknown>;
      const fromPid = Number(body.fromProfileId || 1);
      const fromName = String(body.fromName || "CinePaulo").slice(0, 48);
      const fromAvatar = String(body.fromAvatar || "").slice(0, 400);
      const imdb = String(body.imdb || "").trim().slice(0, 32);
      const type = String(body.type || "movie").slice(0, 16);
      const title = String(body.title || "").trim().slice(0, 160);
      const year = String(body.year || "").slice(0, 12);
      const poster = String(body.poster || "").slice(0, 360);
      const backdrop = String(body.backdrop || "").slice(0, 360);
      const tag = String(body.tag || "").slice(0, 40);
      if (!imdb || !title) return jsonResponse({ error: "missing_item" }, 400);
      const targets = Array.isArray(body.toProfileIds)
        ? body.toProfileIds.map(Number).filter((x) => x >= 1 && x <= 6 && x !== fromPid)
        : [];
      const nowSec = Math.floor(Date.now() / 1000);
      for (const pid of targets) {
        let box: { version: number; items: Array<Record<string, unknown>> } = { version: 0, items: [] };
        const raw = await storeGet(env, `recs_inbox:${pid}`);
        if (raw) {
          try {
            const p = JSON.parse(raw) as { version?: number; items?: Array<Record<string, unknown>> };
            box = { version: p.version || 0, items: Array.isArray(p.items) ? p.items : [] };
          } catch {
            // reset
          }
        }
        box.items = box.items.filter((x) => !(x.imdb === imdb && Number(x.fromProfileId) === fromPid));
        box.items.unshift({
          id: `${nowSec}-${fromPid}-${imdb}`,
          fromProfileId: fromPid,
          fromName,
          fromAvatar,
          toProfileId: pid,
          imdb,
          type,
          title,
          year,
          poster,
          backdrop,
          tag,
          createdAt: nowSec,
          seen: false,
        });
        if (box.items.length > 120) box.items = box.items.slice(0, 120);
        box.version = (box.version || 0) + 1;
        await storePut(env, `recs_inbox:${pid}`, JSON.stringify(box));
      }
      return jsonResponse({ ok: true, sentTo: targets });
    }

    const recsGetMatch = path.match(/^\/api\/profile\/([1-6])\/recs$/);
    if (recsGetMatch && request.method === "GET") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(recsGetMatch[1]);
      let box: { version: number; items: Array<Record<string, unknown>> } = { version: 0, items: [] };
      const raw = await storeGet(env, `recs_inbox:${pid}`);
      if (raw) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<Record<string, unknown>> };
          box = { version: p.version || 0, items: Array.isArray(p.items) ? p.items : [] };
        } catch {
          // ignore
        }
      }
      if (url.searchParams.get("markSeen") === "1") {
        let changed = false;
        for (const it of box.items) {
          if (!it.seen) {
            it.seen = true;
            changed = true;
          }
        }
        if (changed) await storePut(env, `recs_inbox:${pid}`, JSON.stringify(box));
      }
      const unseenCount = box.items.filter((x) => !x.seen).length;
      return jsonResponse({ ok: true, version: box.version, unseenCount, items: box.items });
    }

    const recsOrderMatch = path.match(/^\/api\/profile\/([1-6])\/recs\/order$/);
    if (recsOrderMatch && request.method === "PUT") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(recsOrderMatch[1]);
      const body = await readJson<{ ids?: string[] }>(request);
      const ids = Array.isArray(body?.ids) ? body.ids.filter((x) => typeof x === "string" && x.length > 0) : [];
      const raw = await storeGet(env, `recs_inbox:${pid}`);
      if (raw && ids.length > 0) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<{ id?: string }> };
          const cur = Array.isArray(p.items) ? p.items : [];
          const byId = new Map<string, { id?: string }>();
          for (const it of cur) if (it.id) byId.set(it.id, it);
          const next: Array<{ id?: string }> = [];
          const used = new Set<string>();
          for (const id of ids) {
            const it = byId.get(id);
            if (it && !used.has(id)) {
              used.add(id);
              next.push(it);
            }
          }
          for (const it of cur) {
            if (!it.id || !used.has(it.id)) next.push(it);
          }
          const nextVer = (p.version || 0) + 1;
          await storePut(env, `recs_inbox:${pid}`, JSON.stringify({ version: nextVer, items: next }));
          return jsonResponse({ ok: true, version: nextVer });
        } catch {
          // ignore
        }
      }
      return jsonResponse({ ok: true });
    }

    const recsDelMatch = path.match(/^\/api\/profile\/([1-6])\/recs\/([^/]+)$/);
    if (recsDelMatch && request.method === "DELETE") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const pid = Number(recsDelMatch[1]);
      const recId = decodeURIComponent(recsDelMatch[2]);
      const raw = await storeGet(env, `recs_inbox:${pid}`);
      if (raw) {
        try {
          const p = JSON.parse(raw) as { version?: number; items?: Array<{ id?: string }> };
          const items = Array.isArray(p.items) ? p.items.filter((x) => x.id !== recId) : [];
          await storePut(env, `recs_inbox:${pid}`, JSON.stringify({ version: (p.version || 0) + 1, items }));
        } catch {
          // ignore
        }
      }
      return jsonResponse({ ok: true });
    }

    return jsonResponse({ error: "not_found" }, 404);
}
