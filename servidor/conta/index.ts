// A conta e o Pro. É a única porta para as tabelas: a app não lê nem escreve nenhuma. Quem diz se está pago é sempre a loja, perguntada daqui.
// A resposta que abre o Pro vai assinada, com prazo, e só serve no telemóvel que a pediu. Os segredos ficam no Supabase, nunca neste ficheiro.
const BASE = Deno.env.get("SUPABASE_URL")!;
const SERVICE = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY")!;
const PUBLIC = Deno.env.get("SUPABASE_ANON_KEY")!;
const TOKEN = Deno.env.get("POLAR_TOKEN") ?? "";
const SHOP = Deno.env.get("POLAR_API") ?? "https://sandbox-api.polar.sh";

const ORG = "5ef809e9-3b2e-4f99-aff2-6af66c988594";
const PRO = "750a2977-beb0-4274-b0f4-74f2d0880f8d"; // o benefício que os dois planos dão
const LIFE = "ea7ac80f-7e7b-4f7b-92d5-c5de91c8e70a";
const MONTH = "e37b8a41-4429-441c-a15d-791e5245681a";

const SEATS = 3, SWAPS = 8;            // telemóveis ao mesmo tempo; telemóveis novos em 30 dias
const FRESH = 10 * 60, STALE = 3 * 86400; // segundos: até quando não se torna a perguntar; até quando vale se a loja não responder
const REFUNDS = 2;                     // com tantos reembolsos, a conta deixa de poder comprar
const PASS = 14 * 86400;               // quanto dura uma autorização sem internet

class Stop extends Error { constructor(public code: number, public why: string) { super(why); } }
const answer = (code: number, body: unknown) =>
  new Response(JSON.stringify(body), { status: code, headers: { "Content-Type": "application/json", "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff" } });

async function table(method: string, path: string, body?: unknown, prefer = "return=representation") {
  const r = await fetch(`${BASE}/rest/v1/${path}`, {
    method, headers: { apikey: SERVICE, Authorization: `Bearer ${SERVICE}`, "Content-Type": "application/json", Prefer: prefer },
    body: body === undefined ? undefined : JSON.stringify(body),
  });
  const text = await r.text();
  if (!r.ok) { console.error("base", method, path.split("?")[0], r.status); throw new Stop(500, "servidor"); }
  return text ? JSON.parse(text) : null;
}
const call = (fn: string, args: unknown) => table("POST", `rpc/${fn}`, args);

async function shop(method: string, path: string, body?: unknown) {
  if (!TOKEN) throw new Stop(503, "loja");
  let r: Response;
  try {
    r = await fetch(SHOP + path, {
      method, redirect: "error", signal: AbortSignal.timeout(9000),
      headers: { Authorization: `Bearer ${TOKEN}`, "Content-Type": "application/json", "Polar-Version": "2027-01" },
      body: body === undefined ? undefined : JSON.stringify(body),
    });
  } catch { throw new Stop(503, "loja"); }
  const text = await r.text();
  if (!r.ok) { console.error("loja", method, path.split("?")[0], r.status); throw new Stop(r.status === 422 ? 422 : 503, "loja"); }
  return text ? JSON.parse(text) : null;
}

interface Person { id: string; email: string }
/** Quem pede. Pergunta-se ao serviço de contas, que sabe se a sessão ainda existe; não basta o bilhete estar bem assinado. */
async function person(req: Request): Promise<Person> {
  const m = /^Bearer ([A-Za-z0-9_.-]{20,4096})$/.exec(req.headers.get("Authorization") ?? "");
  if (!m) throw new Stop(401, "entrar");
  const r = await fetch(`${BASE}/auth/v1/user`, { headers: { apikey: PUBLIC, Authorization: `Bearer ${m[1]}` } });
  if (!r.ok) { await r.body?.cancel(); throw new Stop(r.status >= 500 ? 503 : 401, r.status >= 500 ? "servidor" : "entrar"); }
  const u = await r.json();
  if (typeof u.id !== "string" || typeof u.email !== "string" || !u.email || !u.email_confirmed_at || u.is_anonymous) throw new Stop(401, "entrar");
  return { id: u.id, email: u.email.toLowerCase() };
}
async function ask(p: Person, what: string, most: number, secs: number) {
  if (await call("may_ask", { who: p.id, kind: what, most, secs }) !== true) throw new Stop(429, "devagar");
}

/** O cliente desta conta na loja. O email já foi confirmado com um código, por isso quem comprou com ele é a mesma pessoa. */
async function customer(p: Person, make: boolean): Promise<string | null> {
  const mine = await table("GET", `customers?user_id=eq.${p.id}&select=polar_id`);
  if (mine.length) return mine[0].polar_id;
  const find = async () => {
    const r = await shop("GET", `/v1/customers/?organization_id=${ORG}&limit=10&email=${encodeURIComponent(p.email)}`);
    return r.items.find((c: { email: string | null; id: string }) => (c.email ?? "").toLowerCase() === p.email)?.id ?? null;
  };
  let id: string | null = await find();
  if (!id && make) {
    try { id = (await shop("POST", "/v1/customers/", { email: p.email })).id; }
    catch (e) { if (!(e instanceof Stop) || e.code !== 422) throw e; id = await find(); } // dois pedidos ao mesmo tempo
  }
  if (!id) return null;
  await table("POST", "customers?on_conflict=user_id", { user_id: p.id, polar_id: id }, "resolution=ignore-duplicates,return=minimal");
  return (await table("GET", `customers?user_id=eq.${p.id}&select=polar_id`))[0].polar_id;
}

interface Order { product_id: string; status: string; refunded_amount: number }
/** Os pedidos deste cliente, do mais novo para o mais antigo. */
const orders = async (id: string): Promise<Order[]> => (await shop("GET", `/v1/orders/?organization_id=${ORG}&customer_id=${encodeURIComponent(id)}&sorting=-created_at&limit=100`)).items;

interface Plan { pro: boolean; kind: string; ends: string | null; checked: string }
async function plan(p: Person, now: boolean): Promise<Plan> {
  const had: Plan | undefined = (await table("GET", `plans?user_id=eq.${p.id}&select=pro,kind,ends,checked`))[0];
  const age = had ? (Date.now() - Date.parse(had.checked)) / 1000 : Infinity;
  if (had && age < (now ? 5 : FRESH)) return had;
  try {
    const next: Plan = { pro: false, kind: "", ends: null, checked: new Date().toISOString() };
    const id = await customer(p, false);
    if (id) {
      const s = await shop("GET", `/v1/customers/${encodeURIComponent(id)}/state`);
      if (s.organization_id !== ORG) throw new Stop(500, "servidor");
      if (s.granted_benefits.some((b: { benefit_id: string }) => b.benefit_id === PRO)) {
        // Devolver o dinheiro não fecha sozinho o benefício na loja (no mensal nunca fecha): quem foi reembolsado perde o Pro por esta conta.
        const mine = await orders(id);
        const life = mine.some((o) => o.product_id === LIFE && (o.status === "paid" || o.status === "partially_refunded"));
        const month = s.active_subscriptions.find((b: { product_id: string }) => b.product_id === MONTH);
        const back = mine.find((o) => o.product_id === MONTH)?.status === "refunded"; // o último mês pago foi devolvido
        next.pro = life || (!!month && !back);
        if (next.pro) next.kind = life ? "vitalicio" : "mensal";
        if (next.kind === "mensal" && month.cancel_at_period_end) next.ends = month.ends_at ?? month.current_period_end;
        if (month && back) await shop("DELETE", `/v1/subscriptions/${encodeURIComponent(month.id)}`).catch(() => null); // já se devolveu: não se torna a cobrar; se falhar, o Pro fecha na mesma e tenta-se na próxima
        // comprou para sempre e ainda tinha o mensal: deixa de se lhe cobrar
        else if (life && month && !month.cancel_at_period_end) await shop("PATCH", `/v1/subscriptions/${encodeURIComponent(month.id)}`, { cancel_at_period_end: true });
      }
    }
    await table("POST", "plans?on_conflict=user_id", { user_id: p.id, ...next }, "resolution=merge-duplicates,return=minimal");
    return next;
  } catch (e) {
    if (had && age < STALE && e instanceof Stop && e.code === 503) return had; // a loja caiu: vale o que ela disse há pouco
    throw e;
  }
}

const b64 = (b: Uint8Array) => btoa(String.fromCharCode(...b)).replaceAll("+", "-").replaceAll("/", "_").replaceAll("=", "");
const raw = (s: string) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
/** A chave que assina nasce aqui, na primeira vez, e nunca sai. */
async function signer(): Promise<CryptoKey> {
  let row = (await table("GET", "signer?id=eq.1&select=private_key"))[0];
  if (!row) {
    const k = await crypto.subtle.generateKey("Ed25519", true, ["sign", "verify"]) as CryptoKeyPair;
    const out = async (f: "pkcs8" | "raw", key: CryptoKey) => btoa(String.fromCharCode(...new Uint8Array(await crypto.subtle.exportKey(f, key) as ArrayBuffer)));
    await table("POST", "signer?on_conflict=id", { id: 1, private_key: await out("pkcs8", k.privateKey), public_key: await out("raw", k.publicKey) }, "resolution=ignore-duplicates,return=minimal");
    row = (await table("GET", "signer?id=eq.1&select=private_key"))[0];
  }
  return await crypto.subtle.importKey("pkcs8", raw(row.private_key), "Ed25519", false, ["sign"]);
}
async function pass(p: Person, device: string, l: Plan) {
  const now = Math.floor(Date.now() / 1000);
  const end = l.ends ? Math.floor(Date.parse(l.ends) / 1000) : Infinity;
  const text = b64(new TextEncoder().encode(JSON.stringify({ v: 1, u: p.id, d: device, k: l.kind, t: now, e: Math.min(now + PASS, end) })));
  const sig = await crypto.subtle.sign("Ed25519", await signer(), new TextEncoder().encode(text));
  return `${text}.${b64(new Uint8Array(sig))}`;
}

async function serve(req: Request): Promise<Response> {
  if (req.method !== "POST") throw new Stop(405, "pedido");
  const p = await person(req);
  await ask(p, "tudo", 120, 3600);
  const text = await req.text();
  if (text.length > 1000) throw new Stop(413, "pedido");
  let q: Record<string, unknown>;
  try { q = JSON.parse(text); } catch { throw new Stop(400, "pedido"); }
  if (typeof q !== "object" || q === null || Array.isArray(q)) throw new Stop(400, "pedido");

  if (q.do === "plano") {
    const device = q.device, name = q.name ?? "";
    if (typeof device !== "string" || !/^[0-9a-f]{64}$/.test(device) || typeof name !== "string") throw new Stop(400, "pedido");
    const l = await plan(p, q.now === true);
    if (!l.pro) return answer(200, { pro: false, email: p.email });
    const seat = await call("take_seat", { who: p.id, dev: device, label: name.replace(/[^\p{L}\p{N} ._-]/gu, "").slice(0, 60), most: SEATS, monthly: SWAPS });
    if (seat !== "ok") throw new Stop(409, "partilhada");
    return answer(200, { pro: true, kind: l.kind, ends: l.ends, email: p.email, pass: await pass(p, device, l) });
  }
  if (q.do === "comprar") {
    if (q.plan !== "mensal" && q.plan !== "vitalicio") throw new Stop(400, "pedido");
    await ask(p, "comprar", 12, 3600);
    const l = await plan(p, true);
    if (l.kind === "vitalicio" || (l.pro && q.plan === "mensal")) return answer(200, { pro: true }); // já é seu: não se cobra duas vezes
    const lang = ["pt-PT", "pt-BR", "en", "es"].includes(q.lang as string) ? q.lang : "en";
    const who = await customer(p, true) as string;
    if ((await orders(who)).filter((o) => o.status === "refunded" && o.refunded_amount > 0).length >= REFUNDS) throw new Stop(403, "reembolsos");
    const c = await shop("POST", "/v1/checkouts/", { products: [q.plan === "mensal" ? MONTH : LIFE], customer_id: who, metadata: { conta: p.id }, locale: lang });
    const u = new URL(c.url);
    u.searchParams.set("theme", q.dark === true ? "dark" : "light");
    return answer(200, { url: u.toString(), secret: c.client_secret });
  }
  if (q.do === "recibos") {
    await ask(p, "recibos", 12, 3600);
    const id = await customer(p, false);
    if (!id) throw new Stop(404, "nada");
    return answer(200, { url: (await shop("POST", "/v1/customer-sessions/", { customer_id: id })).customer_portal_url });
  }
  if (q.do === "apagar") {
    // Quem ainda paga por mês deixa de pagar antes de a conta desaparecer.
    const mine = await table("GET", `customers?user_id=eq.${p.id}&select=polar_id`);
    if (mine.length) {
      const s = await shop("GET", `/v1/customers/${encodeURIComponent(mine[0].polar_id)}/state`);
      for (const b of s.active_subscriptions) await shop("DELETE", `/v1/subscriptions/${encodeURIComponent(b.id)}`);
    }
    const r = await fetch(`${BASE}/auth/v1/admin/users/${p.id}`, { method: "DELETE", headers: { apikey: SERVICE, Authorization: `Bearer ${SERVICE}` } });
    await r.body?.cancel();
    if (!r.ok) throw new Stop(500, "servidor");
    return answer(200, { gone: true });
  }
  throw new Stop(400, "pedido");
}

Deno.serve(async (req) => {
  try { return await serve(req); }
  catch (e) {
    if (e instanceof Stop) return answer(e.code === 422 ? 503 : e.code, { error: e.why });
    console.error("inesperado", e instanceof Error ? e.name : "");
    return answer(500, { error: "servidor" });
  }
});
