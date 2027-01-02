// Nuvem e cópias: os projetos de cada pessoa, guardados no R2 (Cloudflare). NÃO ESTÁ NO AR.
// Os ficheiros nunca passam por aqui: a app recebe um endereço para cada pedaço, que só serve para esse pedaço, com esse tamanho, durante 15 minutos.
// Quem pede é sempre quem diz a sessão; nenhum pedido traz o nome de outra pessoa, e o endereço de um ficheiro sai sempre das linhas dela.
// As regras (espaço, versões, dois aparelhos ao mesmo tempo) estão na base de dados, numa só transação: servidor/migracoes/*_nuvem.sql.
const BASE = Deno.env.get("SUPABASE_URL")!;
const SERVICE = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY")!;
const PUBLIC = Deno.env.get("SUPABASE_ANON_KEY")!;
// Do R2: uma chave que só lê e escreve neste balde. Ficam nos segredos do Supabase.
const KEY = Deno.env.get("R2_KEY") ?? "", SECRET = Deno.env.get("R2_SECRET") ?? "";
const BUCKET = Deno.env.get("R2_BUCKET") ?? "projetos";
const STORE = Deno.env.get("R2_URL") ?? ""; // https://<conta>.r2.cloudflarestorage.com

const LIVES = 15 * 60;       // segundos que um endereço vale
const BATCH = 64;            // pedaços por pedido
const ALL = 24000;           // pedaços num projeto
const BIGGEST = 4300000;     // bytes num pedaço
const PUTS = 30000;          // pedaços que uma conta pode pedir para enviar num dia

class Stop extends Error { constructor(public code: number, public why: string, public more: Record<string, unknown> = {}) { super(why); } }
const answer = (code: number, body: unknown) =>
  new Response(JSON.stringify(body), { status: code, headers: { "Content-Type": "application/json", "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff" } });

async function call(fn: string, args: unknown) {
  const r = await fetch(`${BASE}/rest/v1/rpc/${fn}`, {
    method: "POST", headers: { apikey: SERVICE, Authorization: `Bearer ${SERVICE}`, "Content-Type": "application/json" }, body: JSON.stringify(args),
  });
  const text = await r.text();
  if (!r.ok) {
    if (r.status === 400 && /"code"\s*:\s*"P0001"/.test(text)) throw new Stop(507, "cheio");
    console.error("base", fn, r.status);
    throw new Stop(500, "servidor");
  }
  return text ? JSON.parse(text) : null;
}

/** Quem pede. Pergunta-se ao serviço de contas, que sabe se a sessão ainda existe; não basta o bilhete estar bem assinado. */
async function person(req: Request): Promise<string> {
  const m = /^Bearer ([A-Za-z0-9_.-]{20,4096})$/.exec(req.headers.get("Authorization") ?? "");
  if (!m) throw new Stop(401, "entrar");
  const r = await fetch(`${BASE}/auth/v1/user`, { headers: { apikey: PUBLIC, Authorization: `Bearer ${m[1]}` } });
  if (!r.ok) { await r.body?.cancel(); throw new Stop(r.status >= 500 ? 503 : 401, r.status >= 500 ? "servidor" : "entrar"); }
  const u = await r.json();
  if (typeof u.id !== "string" || !/^[0-9a-f-]{36}$/.test(u.id) || !u.email || !u.email_confirmed_at || u.is_anonymous) throw new Stop(401, "entrar");
  return u.id;
}

// ---------- os endereços do R2 (assinatura AWS, versão 4) ----------
const enc = new TextEncoder();
const hex = (b: ArrayBuffer) => Array.from(new Uint8Array(b), (x) => x.toString(16).padStart(2, "0")).join("");
async function mac(key: BufferSource, text: string) {
  return await crypto.subtle.sign("HMAC", await crypto.subtle.importKey("raw", key, { name: "HMAC", hash: "SHA-256" }, false, ["sign"]), enc.encode(text));
}
let daily: { day: string; key: ArrayBuffer } | null = null;
async function signing(day: string) {
  if (daily?.day === day) return daily.key;
  let k: ArrayBuffer = await mac(enc.encode("AWS4" + SECRET), day);
  for (const part of ["auto", "s3", "aws4_request"]) k = await mac(k, part);
  daily = { day, key: k };
  return k;
}
/** Um endereço que só serve para isto. Com [size], o R2 recusa o que não tiver exatamente esse tamanho. */
async function pass(method: string, object: string, size?: number, lives = LIVES): Promise<string> {
  const at = new Date().toISOString().replace(/[-:]|\.\d{3}/g, ""), day = at.slice(0, 8);
  const host = new URL(STORE).host, path = `/${BUCKET}/${object}`; // só letras, números, "-" e "/": não há nada a escapar
  const signed = size === undefined ? "host" : "content-length;host";
  const q = [["X-Amz-Algorithm", "AWS4-HMAC-SHA256"], ["X-Amz-Credential", `${KEY}/${day}/auto/s3/aws4_request`], ["X-Amz-Date", at], ["X-Amz-Expires", String(lives)], ["X-Amz-SignedHeaders", signed]]
    .map(([k, v]) => `${k}=${encodeURIComponent(v)}`).join("&");
  const heads = (size === undefined ? "" : `content-length:${size}\n`) + `host:${host}\n`;
  const text = ["AWS4-HMAC-SHA256", at, `${day}/auto/s3/aws4_request`, hex(await crypto.subtle.digest("SHA-256", enc.encode([method, path, q, heads, signed, "UNSIGNED-PAYLOAD"].join("\n"))))].join("\n");
  return `${STORE}${path}?${q}&X-Amz-Signature=${hex(await mac(await signing(day), text))}`;
}
const where = (who: string, id: number) => `u/${who}/${id}`;
/** Chegou ao R2, e com o tamanho que se disse? */
async function landed(who: string, id: number, size: number): Promise<boolean> {
  const r = await fetch(await pass("HEAD", where(who, id), undefined, 60), { method: "HEAD", signal: AbortSignal.timeout(9000) });
  await r.body?.cancel();
  if (r.status === 404) return false;
  if (!r.ok) { console.error("r2 HEAD", r.status); throw new Stop(503, "servidor"); }
  return Number(r.headers.get("content-length")) === size;
}
/** Apaga no R2 o que já saiu da lista. Faz-se de caminho, depois de responder, uns poucos de cada vez. */
async function sweep() {
  try {
    const all: string[] = await call("cloud_sweep", { most: 100 });
    const gone: string[] = [];
    for (let i = 0; i < all.length; i += 20) await Promise.all(all.slice(i, i + 20).map(async (o) => {
      const r = await fetch(await pass("DELETE", o, undefined, 60), { method: "DELETE", signal: AbortSignal.timeout(9000) });
      await r.body?.cancel();
      if (r.ok || r.status === 404) gone.push(o); else console.error("r2 DELETE", r.status);
    }));
    if (gone.length) await call("cloud_swept", { objects: gone });
  } catch { /* fica para a próxima */ }
}

// ---------- o que se aceita ----------
type Ask = Record<string, unknown>;
const bad = () => new Stop(400, "pedido");
const project = (v: unknown) => { if (typeof v !== "string" || !/^p[0-9a-f]{1,16}-[0-9a-f]{4}$/.test(v)) throw bad(); return v; };
const whole = (v: unknown, lo: number, hi: number) => { if (typeof v !== "number" || !Number.isInteger(v) || v < lo || v > hi) throw bad(); return v; };
const hashes = (v: unknown, most: number): string[] => {
  if (!Array.isArray(v) || v.length < 1 || v.length > most || !v.every((h) => typeof h === "string" && /^[0-9a-f]{64}$/.test(h))) throw bad();
  return v;
};
/** O que se mostra de um projeto antes de o trazer: só o que se conhece, e curto. */
function card(v: unknown): Ask {
  if (typeof v !== "object" || v === null || Array.isArray(v)) throw bad();
  const c = v as Ask, out: Ask = {};
  for (const k of ["name", "folder"]) if (c[k] !== undefined) {
    if (typeof c[k] !== "string") throw bad();
    out[k] = (c[k] as string).replace(/[\u0000-\u001f\u007f]/g, " ").slice(0, 120);
  }
  if (c.kind !== undefined) { if (!["2d", "3d", "video", "photo"].includes(c.kind as string)) throw bad(); out.kind = c.kind; }
  for (const k of ["w", "h", "fps", "frames"]) if (c[k] !== undefined) out[k] = whole(c[k], 0, 1 << 30);
  if (c.edited !== undefined) out.edited = whole(c.edited, 0, 4102444800); // quando a pessoa o mexeu, para a lista ficar pela mesma ordem
  if (c.cover !== undefined) out.cover = hashes([c.cover], 1)[0];
  return out;
}

interface Piece { id: number; size: number; kept: boolean; again?: boolean }
const LIMIT: Record<string, number> = { estado: 300, faltam: 600, enviar: 900, chegou: 900, guardar: 300, trazer: 300, pecas: 900, versoes: 120, apagar: 300, recuperar: 120, esvaziar: 60 }; // por hora

async function serve(req: Request): Promise<Response> {
  if (req.method !== "POST") throw new Stop(405, "pedido");
  if (!KEY || !SECRET || !STORE) throw new Stop(503, "desligada");
  if (Number(req.headers.get("content-length") ?? 0) > 2_000_000) throw new Stop(413, "pedido");
  const who = await person(req);
  const text = await req.text();
  if (text.length > 2_000_000) throw new Stop(413, "pedido");
  let q: Ask;
  try { q = JSON.parse(text); } catch { throw bad(); }
  if (typeof q !== "object" || q === null || Array.isArray(q)) throw bad();
  const what = q.do as string;
  if (typeof what !== "string" || !Object.hasOwn(LIMIT, what)) throw bad();
  if (await call("may_ask", { who, kind: "nuvem " + what, most: LIMIT[what], secs: 3600 }) !== true) throw new Stop(429, "devagar");

  if (what === "estado") return answer(200, await call("cloud_state", { who }));
  if (what === "faltam") return answer(200, { have: await call("cloud_have", { who, hashes: hashes(q.pieces, 8000) }) });
  if (what === "enviar") {
    const h = hashes(q.pieces, BATCH), s = q.sizes;
    if (!Array.isArray(s) || s.length !== h.length || new Set(h).size !== h.length) throw bad();
    const sizes = s.map((n) => whole(n, 1, BIGGEST));
    const r = await call("cloud_ask", { who, pid: project(q.project), hashes: h, sizes, more: whole(q.more ?? 0, 0, 1e13), puts: PUTS });
    if (r.full) throw new Stop(507, "cheio", { quota: r.quota, used: r.used, need: r.need });
    if (r.slow) throw new Stop(429, "devagar");
    // o que já se tinha pedido pode ter chegado antes de um corte: nesse caso não se envia outra vez
    const there = await Promise.all(r.pieces.map(async (p: Piece) => p.kept || (!!p.again && await landed(who, p.id, p.size))));
    const ids = r.pieces.filter((p: Piece, i: number) => !p.kept && there[i]).map((p: Piece) => p.id);
    if (ids.length) await call("cloud_arrived", { who, ids });
    return answer(200, { pieces: await Promise.all(r.pieces.map(async (p: Piece, i: number) => there[i] ? {} : { put: await pass("PUT", where(who, p.id), p.size), size: p.size })) });
  }
  if (what === "chegou") {
    const h = hashes(q.pieces, BATCH);
    const all: (Piece | null)[] = await call("cloud_find", { who, hashes: h });
    const ok = await Promise.all(all.map(async (p) => !!p && (p.kept || await landed(who, p.id, p.size))));
    const ids = all.filter((p, i) => p && !p.kept && ok[i]).map((p) => p!.id);
    if (ids.length) await call("cloud_arrived", { who, ids });
    return answer(200, { have: ok.map((b) => b ? "1" : "0").join("") });
  }
  if (what === "guardar") {
    const r = await call("cloud_commit", { who, pid: project(q.project), base: whole(q.base, 0, 1 << 30), manifest: hashes([q.manifest], 1)[0], hashes: hashes(q.pieces, ALL), about: card(q.card) });
    if (r.full) throw new Stop(507, "cheio");
    if (r.missing) throw new Stop(412, "faltam");
    if (r.changed !== undefined) throw new Stop(409, "mudou", { version: r.changed });
    return answer(200, r);
  }
  if (what === "trazer") {
    const r = await call("cloud_open", { who, pid: project(q.project), want: whole(q.version ?? 0, 0, 1 << 30) });
    if (!r) throw new Stop(404, "nada");
    return answer(200, { version: r.version, hash: r.hash, size: r.size, get: await pass("GET", where(who, r.id)) });
  }
  if (what === "pecas") {
    const all: (Piece | null)[] = await call("cloud_find", { who, hashes: hashes(q.pieces, BATCH) });
    return answer(200, { pieces: await Promise.all(all.map(async (p) => p?.kept ? { get: await pass("GET", where(who, p.id)), size: p.size } : {})) });
  }
  if (what === "versoes") return answer(200, { versions: await call("cloud_history", { who, pid: project(q.project) }) });
  if (what === "apagar") {
    if (await call("cloud_delete", { who, pid: project(q.project), base: whole(q.base, 0, 1 << 30) }) !== "ok") throw new Stop(409, "mudou");
    return answer(200, { ok: true });
  }
  if (what === "recuperar") { if (await call("cloud_revive", { who, pid: project(q.project) }) !== true) throw new Stop(404, "nada"); return answer(200, { ok: true }); }
  await call("cloud_empty", { who, pid: q.project === undefined ? null : project(q.project) }); // esvaziar
  return answer(200, { ok: true });
}

Deno.serve(async (req) => {
  let r: Response;
  try { r = await serve(req); }
  catch (e) {
    if (e instanceof Stop) r = answer(e.code, { error: e.why, ...e.more });
    else { console.error("inesperado", e instanceof Error ? e.name : ""); r = answer(500, { error: "servidor" }); }
  }
  if (r.ok && KEY && Math.random() < 0.2) {
    const job = sweep();
    // deno-lint-ignore no-explicit-any
    const runtime = (globalThis as any).EdgeRuntime;
    if (runtime) runtime.waitUntil(job);
  }
  return r;
});
