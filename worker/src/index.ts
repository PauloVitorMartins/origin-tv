export interface Env {
  SYNC_KV: KVNamespace;
  ADMIN_TOKEN: string; // Set via `wrangler secret put ADMIN_TOKEN`
  AVATARS_GITHUB_REPO?: string;
}

interface ProfileRecord {
  id: number;
  name: string;
  color: string;
  avatar?: string;
  pin?: string;
  made: number;
}

interface GlobalConfig {
  profiles: ProfileRecord[];
  theme: "auto" | "off" | "christmas" | "newyear" | "halloween";
  trakt?: {
    client_id: string;
    client_secret: string;
  };
  tmdbApiKey?: string;
  updatedAt: number;
}

const DEFAULT_CONFIG: GlobalConfig = {
  profiles: [
    {
      id: 1,
      name: "Paulo",
      color: "#1E88E5",
      avatar: "",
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
  const found = await env.SYNC_KV.get(`device:${token}`);
  return found !== null;
}

async function getConfig(env: Env): Promise<GlobalConfig> {
  const raw = await env.SYNC_KV.get("config");
  if (!raw) return structuredClone(DEFAULT_CONFIG);
  try {
    return JSON.parse(raw) as GlobalConfig;
  } catch {
    return structuredClone(DEFAULT_CONFIG);
  }
}

async function getProfileStates(env: Env, profiles: ProfileRecord[]): Promise<Record<string, unknown>> {
  const out: Record<string, unknown> = {};
  await Promise.all(
    profiles.map(async (p) => {
      const raw = await env.SYNC_KV.get(`profile_state:${p.id}`);
      if (raw) {
        try {
          out[String(p.id)] = JSON.parse(raw);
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
<title>Origin+ Cloud Sync — Painel</title>
<style>
  :root{--bg:#0d0e14;--card:#171923;--line:#272a3a;--txt:#f3f4f6;--muted:#9ca3af;--acc:#3b82f6;--ok:#10b981;--err:#ef4444}
  *{box-sizing:border-box} body{margin:0;background:var(--bg);color:var(--txt);font:15px/1.5 system-ui,-apple-system,sans-serif;padding:20px}
  .wrap{max-width:860px;margin:0 auto} h1{margin:0 0 6px;font-size:24px} .sub{color:var(--muted);margin:0 0 20px}
  .card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:18px;margin-bottom:16px}
  .row{display:flex;gap:12px;flex-wrap:wrap;align-items:center} .col{flex:1;min-width:180px}
  label{display:block;font-size:12px;color:var(--muted);margin:8px 0 4px}
  input,select{width:100%;padding:10px 12px;border-radius:9px;border:1px solid var(--line);background:#0f1119;color:var(--txt);font-size:14px}
  button{background:var(--acc);color:#fff;border:0;border-radius:9px;padding:10px 16px;font-weight:600;cursor:pointer}
  button.sec{background:#262a3b} button.del{background:#7f1d1d} button.ok{background:#065f46}
  .prof{display:grid;grid-template-columns:72px 1fr;gap:14px;padding:14px;border:1px solid var(--line);border-radius:12px;margin-bottom:12px;background:#11131c}
  .av{width:72px;height:72px;border-radius:14px;object-fit:cover;background:#262a3b;display:flex;align-items:center;justify-content:center;font-weight:700;font-size:26px}
  .gallery{display:flex;gap:10px;flex-wrap:wrap;margin-top:8px}
  .gallery img{width:56px;height:56px;border-radius:10px;object-fit:cover;cursor:pointer;border:2px solid transparent}
  .gallery img:hover{border-color:var(--acc)}
  .pill{display:inline-block;padding:6px 12px;border-radius:8px;background:#1e293b;font-family:monospace;font-size:15px;word-break:break-all}
  .badge{display:inline-flex;align-items:center;gap:6px;padding:5px 10px;border-radius:8px;font-size:12px;font-weight:600}
  .badge.on{background:#064e3b;color:#6ee7b7} .badge.off{background:#1f2937;color:#9ca3af}
  .trakt-box{margin-top:10px;padding:12px;border-radius:10px;background:#0d1322;border:1px solid #1e3a8a}
  .hidden{display:none} #msg{position:fixed;bottom:18px;right:18px;background:#111827;border:1px solid var(--acc);padding:10px 16px;border-radius:10px;display:none}
</style>
</head>
<body>
<div class="wrap">
  <h1>Origin+ Cloud Sync</h1>
  <p class="sub">Gerencie perfis, avatares do GitHub, Trakt e temas sazonais para suas TVs Android.</p>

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
      <p class="sub" style="margin:8px 0 0">No Origin+ da TV, clique em <b>Conectar Cloud Sync</b> na tela <b>Quem está assistindo?</b> (ou em <b>Configurações &gt; Trakt e Cloud Sync</b>) e digite apenas esse <b>código de 6 dígitos</b>.</p>
    </div>

    <div class="card">
      <div class="row" style="justify-content:space-between;margin-bottom:10px">
        <h2 style="margin:0">Perfis (até 6)</h2>
        <button class="sec" onclick="addProfile()">+ Novo perfil</button>
      </div>
      <div id="profilesList"></div>
      <div style="margin-top:10px">
        <small style="color:var(--muted)">Galeria automática do seu GitHub (<code>${repo}</code>) — clique num avatar para copiar a URL:</small>
        <div id="ghGallery" class="gallery"></div>
      </div>
    </div>

    <div class="card">
      <h2 style="margin-top:0">Tema Sazonal & Integrações (Trakt / TMDB)</h2>
      <div class="row">
        <div class="col">
          <label>Tema sazonal nas TVs</label>
          <select id="themeSel">
            <option value="auto">Automático (Natal / Ano Novo / Halloween)</option>
            <option value="off">Desligado (Origin padrão)</option>
            <option value="christmas">Natal (neve + brilho festivo)</option>
            <option value="newyear">Ano Novo (dourado + brilhos)</option>
            <option value="halloween">Halloween</option>
          </select>
        </div>
        <div class="col">
          <label>TMDB API Key (opcional, recomendações)</label>
          <input id="tmdbKey" placeholder="Chave v3 do TMDB" />
        </div>
      </div>
      <div class="row">
        <div class="col">
          <label>Trakt Client ID (chave do app em trakt.tv/oauth/applications)</label>
          <input id="traktId" placeholder="Client ID do seu app Trakt" />
        </div>
        <div class="col">
          <label>Trakt Client Secret (enviado só para TVs pareadas)</label>
          <input id="traktSec" type="password" placeholder="Client Secret do seu app Trakt" />
        </div>
      </div>
      <p class="sub" style="margin:8px 0 0;font-size:12px">
        Essas chaves identificam apenas o app <b>Origin+</b> (Redirect URI: <code>urn:ietf:wg:oauth:2.0:oob</code>).
        O login pessoal do Trakt de cada pessoa fica <b>100% separado</b> — conecte cada perfil individualmente nos cards acima e todas as TVs já recebem logado automaticamente!
      </p>
      <div style="margin-top:16px">
        <button onclick="saveAll()">Salvar tudo na nuvem</button>
      </div>
    </div>
  </div>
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
    div.innerHTML = \`
      <div>\${p.avatar ? '<img class="av" src="'+p.avatar+'" />' : '<div class="av" style="background:'+(p.color||'#1E88E5')+'">'+(p.name||'?')[0].toUpperCase()+'</div>'}</div>
      <div>
        <div class="row">
          <div class="col"><label>Nome</label><input value="\${p.name||''}" onchange="CFG.profiles[\${idx}].name=this.value" /></div>
          <div style="width:110px"><label>Cor</label><input type="color" value="\${p.color||'#1E88E5'}" onchange="CFG.profiles[\${idx}].color=this.value" style="height:40px;padding:4px" /></div>
          <div style="width:120px"><label>PIN (opcional)</label><input value="\${p.pin||''}" maxlength="4" placeholder="4 dígitos" onchange="CFG.profiles[\${idx}].pin=this.value.trim()" /></div>
        </div>
        <div class="row" style="margin-top:6px">
          <div class="col"><label>URL do Avatar (PNG/JPG ou Gravatar)</label><input value="\${p.avatar||''}" placeholder="https://..." onchange="CFG.profiles[\${idx}].avatar=this.value.trim();renderAll()" /></div>
          \${idx>0 ? '<button class="del" style="align-self:end" onclick="CFG.profiles.splice('+idx+',1);renderAll()">Remover</button>' : ''}
        </div>
        <div class="row" style="margin-top:10px;justify-content:space-between">
          <div class="row" style="gap:8px">\${traktHtml}</div>
        </div>
        <div id="traktBox_\${p.id}" class="trakt-box hidden"></div>
      </div>\`;
    list.appendChild(div);
  });
}

async function startTrakt(pid){
  if(TRAKT_POLL){ clearInterval(TRAKT_POLL); TRAKT_POLL = null; }
  const cid = document.getElementById('traktId').value.trim();
  const sec = document.getElementById('traktSec').value.trim();
  if(!cid || !sec){
    toast('Primeiro preencha o Trakt Client ID e Client Secret abaixo e clique em Salvar!');
    document.getElementById('traktId').focus();
    return;
  }
  if(!CFG.trakt || CFG.trakt.client_id !== cid || CFG.trakt.client_secret !== sec){
    await saveAll();
  }
  const box = document.getElementById('traktBox_'+pid);
  box.classList.remove('hidden');
  box.innerHTML = 'Gerando código do Trakt…';
  try{
    const r = await api('/api/admin/profile/'+pid+'/trakt/start', {method:'POST'});
    const url = r.verification_url || 'https://trakt.tv/activate';
    navigator.clipboard?.writeText(r.user_code).catch(()=>{});
    box.innerHTML = \`
      <div class="row" style="justify-content:space-between">
        <div>
          <div style="font-size:13px;color:var(--muted)">1. Copie o código (já copiado!) e faça login na conta Trakt <b>deste perfil</b>:</div>
          <div style="margin:8px 0;display:flex;gap:10px;align-items:center;flex-wrap:wrap">
            <span class="pill" style="font-size:22px;letter-spacing:3px;font-weight:700">\${r.user_code}</span>
            <a href="\${url}" target="_blank" rel="noopener" style="background:var(--acc);color:#fff;text-decoration:none;padding:9px 14px;border-radius:9px;font-weight:600">Abrir trakt.tv/activate ↗</a>
          </div>
          <div id="traktWait_\${pid}" style="font-size:12px;color:#93c5fd">Aguardando aprovação no Trakt…</div>
        </div>
        <button class="sec" onclick="cancelTrakt(\${pid})">Cancelar</button>
      </div>\`;
    const ivMs = Math.max(5, r.interval || 5) * 1000;
    const deadline = Date.now() + (r.expires_in || 600) * 1000;
    TRAKT_POLL = setInterval(async ()=>{
      if(Date.now() > deadline){
        cancelTrakt(pid);
        toast('Código do Trakt expirou. Tente novamente.');
        return;
      }
      try{
        const p = await api('/api/admin/profile/'+pid+'/trakt/poll', {
          method:'POST',
          body: JSON.stringify({ device_code: r.device_code })
        });
        if(p.status === 'connected'){
          clearInterval(TRAKT_POLL); TRAKT_POLL = null;
          TRAKT_STATUS[String(pid)] = { connected: true, username: p.username || '' };
          renderAll();
          toast('Trakt conectado neste perfil! Todas as TVs sincronizam automaticamente.');
        } else if(p.status === 'expired' || p.status === 'denied'){
          cancelTrakt(pid);
          toast(p.status === 'denied' ? 'Autorização negada no Trakt.' : 'Código expirado.');
        }
      }catch{}
    }, ivMs);
  }catch(e){
    box.innerHTML = '<span style="color:#fca5a5">Erro ao iniciar Trakt: '+e.message+'</span>';
  }
}

function cancelTrakt(pid){
  if(TRAKT_POLL){ clearInterval(TRAKT_POLL); TRAKT_POLL = null; }
  const box = document.getElementById('traktBox_'+pid);
  if(box) box.classList.add('hidden');
}

async function disconnectTrakt(pid){
  if(!confirm('Desconectar o Trakt deste perfil em todas as TVs?')) return;
  try{
    await api('/api/admin/profile/'+pid+'/trakt', {method:'DELETE'});
    TRAKT_STATUS[String(pid)] = { connected: false };
    renderAll();
    toast('Trakt desconectado deste perfil.');
  }catch(e){
    toast('Erro: '+e.message);
  }
}

function addProfile(){
  if(CFG.profiles.length>=6) return toast('Máximo de 6 perfis');
  const used = new Set(CFG.profiles.map(p=>p.id));
  let id=1; while(used.has(id)) id++;
  CFG.profiles.push({id, name:'Perfil '+id, color:'#43A047', avatar:'', pin:'', made:Math.floor(Date.now()/1000)});
  renderAll();
}

async function saveAll(){
  CFG.theme = document.getElementById('themeSel').value;
  CFG.tmdbApiKey = document.getElementById('tmdbKey').value.trim();
  const cid = document.getElementById('traktId').value.trim();
  const sec = document.getElementById('traktSec').value.trim();
  CFG.trakt = cid && sec ? {client_id:cid, client_secret:sec} : undefined;
  CFG.updatedAt = Math.floor(Date.now()/1000);
  await api('/api/admin/config', {method:'PUT', body:JSON.stringify(CFG)});
  toast('Salvo! As TVs sincronizam automaticamente.');
}

async function genPair(){
  const r = await api('/api/admin/pair-code', {method:'POST'});
  const el = document.getElementById('pairOut');
  el.textContent = r.code;
  el.style.fontSize = '24px';
  el.style.letterSpacing = '4px';
  el.classList.remove('hidden');
  navigator.clipboard?.writeText(r.code).catch(()=>{});
  toast('Código copiado: ' + r.code + ' — digite só ele na TV!');
}

async function loadGhGallery(){
  try{
    const r = await fetch('https://api.github.com/repos/'+REPO+'/git/trees/main?recursive=1');
    const j = await r.json();
    const g = document.getElementById('ghGallery');
    g.innerHTML = '';
    (j.tree||[]).filter(x=>/\\.(png|jpe?g|webp)$/i.test(x.path)).forEach(x=>{
      const url = 'https://raw.githubusercontent.com/'+REPO+'/main/'+x.path;
      const img = document.createElement('img');
      img.src = url; img.title = x.path;
      img.onclick = ()=>{ navigator.clipboard?.writeText(url); toast('URL copiada: '+x.path); };
      g.appendChild(img);
    });
  }catch{}
}

if(TOKEN){ document.getElementById('adminTok').value = TOKEN; doLogin(); }
</script>
</body>
</html>`;
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);
    const path = url.pathname;

    // Web Admin Panel UI
    if (request.method === "GET" && (path === "/" || path === "/panel")) {
      return new Response(
        renderPanelHtml(env.AVATARS_GITHUB_REPO || "PauloVitorMartins/avatares-streaming"),
        { headers: { "content-type": "text/html; charset=utf-8" } },
      );
    }

    // TV Pairing exchange: POST /api/pair { "code": "ABCDEF" }
    if (request.method === "POST" && path === "/api/pair") {
      const body = (await request.json().catch(() => null)) as { code?: string } | null;
      const code = (body?.code || "").trim().toUpperCase();
      if (!code || code.length < 4 || code.length > 16) return jsonResponse({ error: "invalid_code" }, 400);
      const valid = await env.SYNC_KV.get(`pair:${code}`);
      if (!valid) return jsonResponse({ error: "code_expired" }, 401);
      await env.SYNC_KV.delete(`pair:${code}`);
      const token = randomToken();
      await env.SYNC_KV.put(`device:${token}`, JSON.stringify({ createdAt: Date.now() }));
      return jsonResponse({ token });
    }

    // Admin endpoints
    if (path.startsWith("/api/admin/")) {
      if (!(await isAdmin(request, env))) return jsonResponse({ error: "unauthorized" }, 401);

      if (request.method === "GET" && path === "/api/admin/config") {
        const cfg = await getConfig(env);
        const states = await getProfileStates(env, cfg.profiles);
        const traktStatus: Record<string, { connected: boolean; username?: string }> = {};
        for (const p of cfg.profiles) {
          const st = states[String(p.id)] as { watchHistoryGrant?: { service?: string; token?: string } | null; traktUser?: string } | undefined;
          const ok = !!(st?.watchHistoryGrant && st.watchHistoryGrant.service === "trakt" && st.watchHistoryGrant.token);
          traktStatus[String(p.id)] = { connected: ok, username: ok ? st?.traktUser || "" : "" };
        }
        return jsonResponse({ ...cfg, traktStatus });
      }
      if (request.method === "PUT" && path === "/api/admin/config") {
        const cfg = (await request.json()) as GlobalConfig;
        if (!Array.isArray(cfg.profiles) || cfg.profiles.length === 0 || cfg.profiles.length > 6) {
          return jsonResponse({ error: "invalid_profiles" }, 400);
        }
        cfg.updatedAt = Math.floor(Date.now() / 1000);
        await env.SYNC_KV.put("config", JSON.stringify(cfg));
        return jsonResponse({ ok: true, updatedAt: cfg.updatedAt });
      }
      if (request.method === "POST" && path === "/api/admin/pair-code") {
        const code = randomCode(6);
        await env.SYNC_KV.put(`pair:${code}`, "1", { expirationTtl: 900 });
        return jsonResponse({ code, expiresIn: 900 });
      }

      // Per-profile Trakt Device OAuth directly from the Web Admin Panel!
      const tkStart = path.match(/^\/api\/admin\/profile\/([1-6])\/trakt\/start$/);
      if (tkStart && request.method === "POST") {
        const cfg = await getConfig(env);
        if (!cfg.trakt?.client_id || !cfg.trakt?.client_secret) {
          return jsonResponse({ error: "Configure Trakt Client ID e Client Secret primeiro" }, 400);
        }
        const tr = await fetch("https://auth.trakt.tv/oauth/device/code", {
          method: "POST",
          headers: { "content-type": "application/json", "user-agent": "OriginPlus-CloudSync/1.0" },
          body: JSON.stringify({ client_id: cfg.trakt.client_id }),
        });
        const data = (await tr.json().catch(() => ({}))) as Record<string, unknown>;
        if (!tr.ok || !data.device_code || !data.user_code) {
          return jsonResponse({ error: "Trakt rejeitou o Client ID (HTTP " + tr.status + ")" }, 502);
        }
        return jsonResponse(data);
      }

      const tkPoll = path.match(/^\/api\/admin\/profile\/([1-6])\/trakt\/poll$/);
      if (tkPoll && request.method === "POST") {
        const pid = tkPoll[1];
        const cfg = await getConfig(env);
        if (!cfg.trakt?.client_id || !cfg.trakt?.client_secret) {
          return jsonResponse({ error: "missing_trakt_app" }, 400);
        }
        const body = (await request.json().catch(() => ({}))) as { device_code?: string };
        if (!body.device_code) return jsonResponse({ error: "missing_device_code" }, 400);
        const tr = await fetch("https://auth.trakt.tv/oauth/device/token", {
          method: "POST",
          headers: { "content-type": "application/json", "user-agent": "OriginPlus-CloudSync/1.0" },
          body: JSON.stringify({
            code: body.device_code,
            client_id: cfg.trakt.client_id,
            client_secret: cfg.trakt.client_secret,
          }),
        });
        if (tr.status === 400 || tr.status === 429) return jsonResponse({ status: "pending" });
        if (tr.status === 418) return jsonResponse({ status: "denied" });
        if (tr.status === 404 || tr.status === 409 || tr.status === 410) return jsonResponse({ status: "expired" });
        if (!tr.ok) return jsonResponse({ status: "pending" });

        const tok = (await tr.json().catch(() => ({}))) as {
          access_token?: string;
          refresh_token?: string;
          expires_in?: number;
        };
        if (!tok.access_token) return jsonResponse({ status: "pending" });

        // Fetch Trakt username for friendly badge display (best effort)
        let username = "";
        try {
          const me = await fetch("https://api.trakt.tv/users/me", {
            headers: {
              authorization: `Bearer ${tok.access_token}`,
              "trakt-api-version": "2",
              "trakt-api-key": cfg.trakt.client_id,
              "user-agent": "OriginPlus-CloudSync/1.0",
            },
          });
          if (me.ok) {
            const meJson = (await me.json()) as { username?: string };
            username = meJson.username || "";
          }
        } catch {
          // ignore
        }

        // Save watchHistoryGrant in exact src/core/history.c format inside profile_state:<pid>
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await env.SYNC_KV.get(`profile_state:${pid}`);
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
        st.updatedAt = nowSec;
        await env.SYNC_KV.put(`profile_state:${pid}`, JSON.stringify(st));
        return jsonResponse({ status: "connected", username });
      }

      const tkDel = path.match(/^\/api\/admin\/profile\/([1-6])\/trakt$/);
      if (tkDel && request.method === "DELETE") {
        const pid = tkDel[1];
        const nowSec = Math.floor(Date.now() / 1000);
        let st: Record<string, unknown> = {};
        const prevRaw = await env.SYNC_KV.get(`profile_state:${pid}`);
        if (prevRaw) {
          try {
            st = JSON.parse(prevRaw) as Record<string, unknown>;
          } catch {
            st = {};
          }
        }
        st.watchHistoryGrant = null;
        delete st.traktUser;
        st.updatedAt = nowSec;
        await env.SYNC_KV.put(`profile_state:${pid}`, JSON.stringify(st));
        return jsonResponse({ ok: true });
      }
      return jsonResponse({ error: "not_found" }, 404);
    }

    // Device Sync endpoints
    if (path === "/api/state" && request.method === "GET") {
      if (!(await isAuthorizedDevice(request, env))) return jsonResponse({ error: "unauthorized" }, 401);
      const cfg = await getConfig(env);
      const profileStates = await getProfileStates(env, cfg.profiles);
      return jsonResponse({
        profiles: cfg.profiles,
        theme: cfg.theme,
        trakt: cfg.trakt || null,
        tmdbApiKey: cfg.tmdbApiKey || "",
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
      JSON.parse(text); // validate JSON
      await env.SYNC_KV.put(`profile_state:${pid}`, text);
      return jsonResponse({ ok: true, profileId: Number(pid) });
    }

    return jsonResponse({ error: "not_found" }, 404);
  },
} satisfies ExportedHandler<Env>;
