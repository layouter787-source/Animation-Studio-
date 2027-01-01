// Uma cópia do servidor nesta máquina, para testar sem tocar no verdadeiro: a base de dados é um PostgreSQL com as migrações do repositório, a função
// `nuvem` é a do repositório, e o serviço de contas e o R2 são a fingir. O R2 a fingir confere cada assinatura, o prazo e o tamanho, como o verdadeiro.
// node copia.mjs <porta> <pasta dos ficheiros> ; DATABASE=postgres://… ; DENO=<caminho>
import http from "node:http"; import fs from "node:fs"; import path from "node:path"; import { createHash, createHmac, timingSafeEqual } from "node:crypto"; import { spawn } from "node:child_process";
import { createRequire } from "node:module";
const pg = createRequire(process.env.MODULES ?? import.meta.url)("pg");
const PORT = +process.argv[2], DIR = process.argv[3], HERE = `http://127.0.0.1:${PORT}`;
const KEY = "chave-de-teste", SECRET = "segredo-de-teste", BUCKET = "projetos";
fs.mkdirSync(DIR, { recursive: true });
const db = new pg.Pool({ connectionString: process.env.DATABASE, max: 12 });
const sessions = new Map();                       // bilhete -> pessoa
export const faults = { cut: 0, fail: 0, slow: 0, lose: 0, offline: false }; // avarias pedidas pelos testes
const count = { put: 0, get: 0, head: 0, del: 0, putBytes: 0, getBytes: 0, fn: 0 };
const body = (q) => new Promise((ok, no) => { const a = []; q.on("data", (b) => a.push(b)); q.on("end", () => ok(Buffer.concat(a))); q.on("error", no); q.on("aborted", () => no(new Error("cortado"))); });
const say = (r, code, v, h = {}) => { const b = v === undefined ? "" : typeof v === "string" ? v : JSON.stringify(v); r.writeHead(code, { "content-type": "application/json", "content-length": Buffer.byteLength(b), ...h }); r.end(b); };

// --- R2
function signed(q, url) {
  const p = url.searchParams, get = (k) => p.get("X-Amz-" + k) ?? "";
  const [key, day, region, service, last] = get("Credential").split("/");
  if (get("Algorithm") !== "AWS4-HMAC-SHA256" || key !== KEY || region !== "auto" || service !== "s3" || last !== "aws4_request") return "InvalidRequest";
  const d = get("Date"), t = Date.parse(d.replace(/^(....)(..)(..T..)(..)(..Z)$/, "$1-$2-$3:$4:$5"));
  if (!(t > 0) || !d.startsWith(day) || Date.now() > t + 1000 * +get("Expires") || t > Date.now() + 900000) return "AccessDenied";
  const names = get("SignedHeaders").split(";");
  if (!names.includes("host")) return "AccessDenied";
  const list = [...p.entries()].filter(([k]) => k !== "X-Amz-Signature").map(([k, v]) => [encodeURIComponent(k), encodeURIComponent(v)]).sort((a, b) => (a[0] < b[0] ? -1 : 1)).map((x) => x.join("=")).join("&");
  const canon = [q.method, url.pathname, list, ...names.map((n) => `${n}:${(q.headers[n] ?? "").trim()}`), "", names.join(";"), "UNSIGNED-PAYLOAD"].join("\n");
  const to = `AWS4-HMAC-SHA256\n${d}\n${day}/auto/s3/aws4_request\n${createHash("sha256").update(canon).digest("hex")}`;
  const k = [day, "auto", "s3", "aws4_request"].reduce((a, b) => createHmac("sha256", a).update(b).digest(), "AWS4" + SECRET);
  const want = Buffer.from(createHmac("sha256", k).update(to).digest("hex")), got = Buffer.from(get("Signature"));
  return want.length === got.length && timingSafeEqual(want, got) ? "" : "SignatureDoesNotMatch";
}
async function store(q, r, url) {
  const bad = signed(q, url), file = path.join(DIR, url.pathname.slice(BUCKET.length + 2).replaceAll("/", "_"));
  if (bad) { q.resume(); return say(r, 403, `<Error><Code>${bad}</Code></Error>`); }
  if (!/^\/projetos\/u\/[0-9a-f-]{36}\/\d+$/.test(url.pathname)) return say(r, 400);
  if (faults.slow) await new Promise((k) => setTimeout(k, faults.slow));
  if (q.method !== "HEAD" && faults.fail > 0) { --faults.fail; q.resume(); return say(r, 503, "SlowDown"); }
  if (q.method !== "HEAD" && faults.cut > 0) { --faults.cut; return q.socket.destroy(); }
  if (q.method === "PUT") {
    if (q.headers["content-length"] === undefined) return say(r, 411);
    const b = await body(q); ++count.put; count.putBytes += b.length;
    fs.writeFileSync(file + ".x", b); fs.renameSync(file + ".x", file);
    if (faults.lose > 0) { --faults.lose; return q.socket.destroy(); }  // chegou, mas a resposta perdeu-se
    return say(r, 200);
  }
  if (q.method === "DELETE") { ++count.del; fs.rmSync(file, { force: true }); return say(r, 204); }
  if (!fs.existsSync(file)) return say(r, 404);
  const b = fs.readFileSync(file);
  if (q.method === "HEAD") { ++count.head; r.writeHead(200, { "content-length": b.length }); return r.end(); }
  ++count.get; count.getBytes += b.length; r.writeHead(200, { "content-length": b.length }); r.end(b);
}
// --- as funções da base, como o PostgREST as chama: pelo nome, com os argumentos em JSON, no papel de quem traz a chave
async function rpc(q, r, fn) {
  const role = q.headers.apikey === "servico" && q.headers.authorization === "Bearer servico" ? "service_role" : sessions.has((q.headers.authorization ?? "").slice(7)) ? "authenticated" : "anon";
  const a = JSON.parse((await body(q)).toString() || "{}"), c = await db.connect();
  try {
    const t = Object.fromEntries((await c.query("select unnest(proargnames) n, unnest(proargtypes::oid[])::regtype::text t from pg_proc where proname=$1 and pronamespace='public'::regnamespace", [fn])).rows.map((x) => [x.n, x.t]));
    await c.query("begin"); await c.query(`set local role ${role}`);
    const names = Object.keys(a), v = names.map((k) => t[k] === "jsonb" ? JSON.stringify(a[k]) : a[k]);
    const o = await c.query(`select public."${fn}"(${names.map((k, i) => `"${k}" => $${i + 1}::${t[k] ?? "text"}`).join(",")}) as v`, v);
    await c.query("commit"); say(r, 200, JSON.stringify(o.rows[0].v) ?? "null");
  } catch (e) { await c.query("rollback").catch(() => 0); if (e.code !== "P0001" && e.code !== "42501") console.error(fn, e.message); say(r, e.code === "42501" ? 403 : 400, { code: e.code, message: e.message }); } finally { c.release(); }
}
let deno;
const edge = http.createServer();
http.createServer(async (q, r) => {
  const url = new URL(q.url, HERE), p = url.pathname;
  try {
    if (p === "/teste/avaria") { Object.assign(faults, JSON.parse(await body(q))); return say(r, 200, faults); }
    if (p === "/teste/contas") return say(r, 200, { ...count, files: fs.readdirSync(DIR).length });
    if (p === "/teste/zero") { for (const k in count) count[k] = 0; return say(r, 200, {}); }
    if (p === "/teste/pessoa") { // uma conta nova, ou mais uma sessão (outro aparelho) de uma que já há
      const a = JSON.parse(await body(q)), id = a.id ?? (await db.query("insert into auth.users (email) values ($1) returning id", [a.email ?? "a@exemplo.com"])).rows[0].id;
      const token = "sessao-" + createHash("sha256").update(id + Math.random()).digest("hex"); sessions.set(token, id); return say(r, 200, { id, token });
    }
    if (p === "/teste/sair") { sessions.delete((await body(q)).toString()); return say(r, 200, {}); }
    if (p === "/teste/sql") { const o = await db.query((await body(q)).toString()); return say(r, 200, (Array.isArray(o) ? o.at(-1) : o).rows); }
    if (faults.offline) return q.socket.destroy();
    if (p.startsWith("/" + BUCKET + "/")) return await store(q, r, url);
    if (p === "/auth/v1/user") {
      const id = sessions.get((q.headers.authorization ?? "").slice(7)); if (!id) return say(r, 401, {});
      const u = (await db.query("select * from auth.users where id=$1", [id])).rows[0]; return u ? say(r, 200, u) : say(r, 403, {});
    }
    if (p.startsWith("/rest/v1/rpc/")) return await rpc(q, r, p.slice(13));
    if (p.startsWith("/rest/v1/")) return say(r, 403, {});
    if (p === "/functions/v1/nuvem") {
      ++count.fn; const b = await body(q);
      const o = await fetch(`http://127.0.0.1:${PORT + 1}/`, { method: q.method, headers: { authorization: q.headers.authorization ?? "", "content-type": "application/json" }, body: q.method === "POST" ? b : undefined });
      return say(r, o.status, await o.text());
    }
    say(r, 404, {});
  } catch (e) { if (e.message !== "cortado") console.error(p, e.message); if (!r.headersSent) say(r, 500, {}); }
}).listen(PORT, "127.0.0.1", () => {
  deno = spawn(process.env.DENO, ["run", "--allow-net", "--allow-env", new URL("../nuvem/index.ts", import.meta.url).pathname], { stdio: ["ignore", "ignore", "inherit"], env: { ...process.env, DENO_SERVE_ADDRESS: `tcp:127.0.0.1:${PORT + 1}`,
    SUPABASE_URL: HERE, SUPABASE_SERVICE_ROLE_KEY: "servico", SUPABASE_ANON_KEY: "publica", R2_KEY: KEY, R2_SECRET: SECRET, R2_URL: HERE, R2_BUCKET: BUCKET, NO_COLOR: "1" } });
  deno.on("exit", (c) => { if (c) process.exit(1); });
});
for (const s of ["SIGINT", "SIGTERM"]) process.on(s, () => { deno?.kill(); process.exit(0); });
