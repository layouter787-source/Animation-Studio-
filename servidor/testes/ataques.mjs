// A função da nuvem e as tabelas dela, atacadas de fora numa cópia do servidor: node ataques.mjs http://127.0.0.1:7100
import { createHash, randomBytes } from "node:crypto";
const S = process.argv[2], FN = S + "/functions/v1/nuvem";
let bad = 0, good = 0;
const ok = (c, what) => { if (c) ++good; else { ++bad; console.log("FALHOU:", what); } };
const post = (p, b) => fetch(S + p, { method: "POST", body: typeof b === "string" ? b : JSON.stringify(b) }).then((r) => r.json());
const sql = (q) => post("/teste/sql", q);
const ask = async (who, b, raw) => { const r = await fetch(FN, { method: "POST", headers: who ? { authorization: "Bearer " + who.token } : {}, body: raw ?? JSON.stringify(b) }); let v = {}; try { v = await r.json(); } catch { /**/ } return { code: r.status, ...v }; };
const piece = (n = 1000) => { const b = randomBytes(n); return { b, h: createHash("sha256").update(b).digest("hex"), n }; };
const put = (u, b, h = {}) => fetch(u, { method: "PUT", body: b, headers: h }).then((r) => r.status);
let serial = 0; const pid = () => "p" + (0x6000 + ++serial).toString(16) + "-abcd";
/** Uma versão inteira, como a app faz. */
async function save(who, project, base, parts, card = { name: "Boneco" }) {
  const man = piece(200), all = [...parts, man];
  for (let i = 0; i < all.length; i += 64) {
    const some = all.slice(i, i + 64), r = await ask(who, { do: "enviar", project, pieces: some.map((x) => x.h), sizes: some.map((x) => x.n) });
    if (r.code !== 200) return r;
    await Promise.all(r.pieces.map((x, k) => x.put && put(x.put, some[k].b)));
    const c = await ask(who, { do: "chegou", pieces: some.map((x) => x.h) }); if (!/^1+$/.test(c.have ?? "")) return { code: -1 };
  }
  return { ...await ask(who, { do: "guardar", project, base, manifest: man.h, pieces: parts.map((x) => x.h), card }), man };
}
const A = await post("/teste/pessoa", { email: "ana@exemplo.com" }), B = await post("/teste/pessoa", { email: "rui@exemplo.com" });

// ---- sem sessão, ou com uma inventada
ok((await ask(null, { do: "estado" })).code === 401, "sem sessão");
ok((await ask({ token: "x".repeat(40) }, { do: "estado" })).code === 401, "sessão inventada");
ok((await fetch(FN, { headers: { authorization: "Bearer " + A.token } })).status === 405, "GET");
const out = await post("/teste/pessoa", { id: B.id }); await post("/teste/sair", out.token); ok((await ask(out, { do: "estado" })).code === 401, "sessão terminada");

// ---- pedidos estragados: nunca um 500
for (const b of [null, [], 1, "x", {}, { do: "constructor" }, { do: "__proto__" }, { do: 1 }, { do: "enviar" }, { do: "enviar", project: "../../x", pieces: ["a"], sizes: [1] }, { do: "enviar", project: pid(), pieces: [piece().h], sizes: [0] },
  { do: "enviar", project: pid(), pieces: [piece().h], sizes: [5e9] }, { do: "enviar", project: pid(), pieces: [piece().h], sizes: [1.5] }, { do: "enviar", project: pid(), pieces: [piece().h], sizes: [1], more: -5 }, { do: "enviar", project: pid(), pieces: Array(65).fill(0).map(() => piece(1).h), sizes: Array(65).fill(1) },
  { do: "guardar", project: pid(), base: -1, manifest: piece().h, pieces: [piece().h], card: {} }, { do: "guardar", project: pid(), base: 0, manifest: piece().h, pieces: [piece().h], card: { name: 5 } }, { do: "guardar", project: pid(), base: 0, manifest: "'; drop table x;--", pieces: [], card: {} },
  { do: "trazer", project: pid(), version: "1" }, { do: "trazer", project: pid() + "' or 1=1" }, { do: "pecas", pieces: ["%"] }, { do: "apagar", project: pid() }, { do: "esvaziar", project: 7 }])
  { const r = await ask(A, b); ok(r.code >= 400 && r.code < 500, "pedido estragado " + JSON.stringify(b)?.slice(0, 80) + " -> " + r.code); }
ok((await ask(A, 0, "{")).code === 400, "JSON partido");
ok((await ask(A, 0, "x".repeat(2_100_000))).code === 413, "pedido enorme");

// ---- o caminho certo
const P = pid(), one = [piece(), piece(5000)], first = await save(A, P, 0, one);
ok(first.code === 200 && first.version === 1, "guardar a primeira versão");
let st = await ask(A, { do: "estado" });
ok(st.quota === 200000000 && st.used === 6200 && st.projects.length === 1 && st.projects[0].version === 1 && st.projects[0].card.name === "Boneco", "estado " + JSON.stringify(st));
const got = await ask(A, { do: "pecas", pieces: [one[1].h] });
ok(Buffer.from(await (await fetch(got.pieces[0].get)).arrayBuffer()).equals(one[1].b), "trazer o mesmo que se enviou");

// ---- a Ana é a Ana, o Rui é o Rui
ok((await ask(B, { do: "estado" })).projects.length === 0, "o Rui não vê os projetos da Ana");
ok((await ask(B, { do: "trazer", project: P })).code === 404, "nem os abre");
ok((await ask(B, { do: "versoes", project: P })).versions.length === 0, "nem as versões");
ok(!(await ask(B, { do: "pecas", pieces: [one[1].h] })).pieces[0].get, "nem traz um pedaço, sabendo o nome dele");
ok((await ask(B, { do: "faltam", pieces: [one[0].h] })).have === "0", "nem fica a saber que existe");
ok((await ask(B, { do: "guardar", project: P, base: 1, manifest: first.man.h, pieces: one.map((x) => x.h), card: {} })).code >= 400, "nem guarda por cima");
ok((await ask(B, { do: "guardar", project: pid(), base: 0, manifest: first.man.h, pieces: one.map((x) => x.h), card: {} })).code === 412, "nem faz um projeto com os pedaços dela");
await ask(B, { do: "apagar", project: P, base: 1 }); await ask(B, { do: "esvaziar", project: P }); await ask(B, { do: "esvaziar" });
ok((await ask(A, { do: "estado" })).projects[0].deleted === null, "nem apaga");
for (const extra of [{ who: A.id }, { user_id: A.id }, { user: A.id }]) ok((await ask(B, { do: "estado", ...extra })).projects.length === 0, "nem dizendo que é ela");

// ---- o endereço só serve para o que se pediu
const x = piece(700), y = piece(700), long = piece(900), m = await ask(A, { do: "enviar", project: P, pieces: [x.h], sizes: [x.n] }), url = m.pieces[0].put;
ok(await put(url, long.b) === 403, "outro tamanho");
ok(await put(url.replace(/\/u\/[^/]+\//, `/u/${B.id}/`), x.b) === 403, "a pasta de outra pessoa");
ok(await put(url.replace(/\/(\d+)\?/, (_, n) => `/${+n + 1}?`), x.b) === 403, "outro ficheiro");
ok((await fetch(url)).status === 403, "ler com um endereço de enviar");
ok((await fetch(url, { method: "DELETE" })).status === 403, "apagar com um endereço de enviar");
ok(await put(url.replace("Expires=900", "Expires=90000"), x.b) === 403, "esticar o prazo");
ok(await put(got.pieces[0].get, one[1].b) === 403, "escrever com um endereço de ler");
ok(await put(url.split("?")[0], x.b) === 403, "sem assinatura");
ok((await ask(A, { do: "chegou", pieces: [x.h] })).have === "0", "não chegou: não conta");
ok((await ask(A, { do: "guardar", project: pid(), base: 0, manifest: first.man.h, pieces: [x.h], card: {} })).code === 412, "guardar com um pedaço que não chegou");
ok((await ask(A, { do: "pecas", pieces: [x.h] })).pieces[0].get === undefined, "ler um pedaço que não chegou");
ok(await put(url, x.b) === 200 && (await ask(A, { do: "chegou", pieces: [x.h] })).have === "1", "e com o certo chega");

// ---- as tabelas não se tocam de fora
for (const fn of ["cloud_state", "cloud_ask", "cloud_commit", "cloud_empty", "cloud_sweep", "cloud_quota"]) for (const h of [{}, { authorization: "Bearer " + B.token, apikey: "publica" }])
  { const r = await fetch(S + "/rest/v1/rpc/" + fn, { method: "POST", headers: h, body: JSON.stringify(fn === "cloud_sweep" ? { most: 1 } : { who: A.id }) }); ok(r.status >= 400, "função da base de fora: " + fn); }
ok((await sql("select count(*)::int n from pg_proc where proname like 'cloud%' and pronamespace = 'public'::regnamespace and (has_function_privilege('anon', oid, 'execute') or has_function_privilege('authenticated', oid, 'execute'))"))[0].n === 0, "funções fechadas a quem está de fora");
const open = await sql("select count(*)::int n from information_schema.role_table_grants where table_name like 'cloud%' and grantee in ('anon','authenticated','PUBLIC')"); ok(open[0].n === 0, "permissões nas tabelas");
ok((await sql("select count(*)::int n from pg_class where relname like 'cloud%' and relkind='r' and not relrowsecurity"))[0].n === 0, "regras por linha ligadas");

// ---- dois aparelhos: o segundo não passa por cima do primeiro
const two = await save(A, P, 1, [one[0], piece(6000)]); ok(two.version === 2, "segunda versão");
const late = await save(A, P, 1, [one[0], piece(6100)]); ok(late.code === 409 && late.version === 2, "quem vinha da versão 1 é avisado");
ok((await ask(A, { do: "trazer", project: P })).version === 2 && (await ask(A, { do: "trazer", project: P, version: 1 })).version === 1, "e as duas versões estão lá");
ok((await ask(A, { do: "apagar", project: P, base: 1 })).code === 409, "nem apaga o que não viu");
ok((await ask(A, { do: "guardar", project: P, base: 1, manifest: two.man.h, pieces: [one[0].h], card: { name: "Boneco" } })).version === 2, "repetir um pedido cuja resposta se perdeu não faz outra versão");
const race = await Promise.all(Array(12).fill(0).map(() => save(A, P, 2, [piece()])));
ok(race.filter((r) => r.code === 200).length === 1 && race.filter((r) => r.code === 409).length === 11, "doze ao mesmo tempo: entra um só " + race.map((r) => r.code));

// ---- apagar só põe de lado
ok((await ask(A, { do: "apagar", project: P, base: 3 })).ok && (await ask(A, { do: "estado" })).projects[0].deleted > 0, "apagado");
ok((await ask(A, { do: "trazer", project: P })).code === 200, "ainda se pode trazer");
ok((await ask(A, { do: "recuperar", project: P })).ok && (await ask(A, { do: "estado" })).projects[0].deleted === null, "recuperado");
await ask(A, { do: "apagar", project: P, base: 3 }); await sql("update public.cloud_projects set deleted = now() - interval '29 days'"); ok((await ask(A, { do: "estado" })).projects.length === 1, "29 dias: fica");
await sql("update public.cloud_projects set deleted = now() - interval '31 days'"); st = await ask(A, { do: "estado" }); ok(st.projects.length === 0, "31 dias: sai");

// ---- versões anteriores
const V = pid(); for (let i = 0; i < 12; ++i) await save(A, V, i, [piece(100 + i)]);
ok((await ask(A, { do: "versoes", project: V })).versions.length === 6, "a atual e cinco anteriores");
await sql(`update public.cloud_versions set made = now() - make_interval(days => 12 - n) where project = '${V}'`); await save(A, V, 12, [piece(99)]);
const left = (await ask(A, { do: "versoes", project: V })).versions.map((v) => v.n); ok(left.length === 7, "uma por dia fica " + left);

// ---- o espaço (com uma conta de 40 KB para não demorar)
await sql("create or replace function public.cloud_quota(who uuid) returns bigint language sql stable set search_path='' as $$ select case when exists (select 1 from public.plans where user_id = who and pro and (ends is null or ends > now())) then 400000 else 40000 end $$");
const C = await post("/teste/pessoa", { email: "bia@exemplo.com" }), big = pid(), other = pid();
ok((await save(C, big, 0, [piece(30000)])).version === 1, "cabe");
ok((await save(C, other, 0, [piece(20000)])).code === 507, "não cabe: diz que não");
ok((await ask(C, { do: "estado" })).projects.length === 1, "e o que lá estava continua");
ok((await save(C, big, 1, [piece(35000)])).version === 2 && (await ask(C, { do: "versoes", project: big })).versions.length === 1, "mudar um projeto grande cabe: sai a versão anterior, não um projeto");
const grab = await Promise.all(Array(20).fill(0).map(() => { const p = piece(4000); return ask(C, { do: "enviar", project: other, pieces: [p.h], sizes: [p.n] }); }));
ok(grab.filter((r) => r.code === 200).length <= 1, "vinte pedidos ao mesmo tempo não passam do limite " + grab.map((r) => r.code));
ok((await ask(C, { do: "enviar", project: other, pieces: [piece(10).h], sizes: [10], more: 30000 })).code === 507, "diz logo que o projeto todo não cabe");
// teve Pro, encheu, e deixou de ter
const D = await post("/teste/pessoa", { email: "leo@exemplo.com" }); await sql(`insert into public.plans (user_id, pro, kind) values ('${D.id}', true, 'mensal')`);
const pro = [pid(), pid(), pid()], full = [piece(90000), piece(90000), piece(90000)]; for (let i = 0; i < 3; ++i) ok((await save(D, pro[i], 0, [full[i]])).version === 1, "com Pro cabe");
await sql(`update public.plans set pro = false where user_id = '${D.id}'`);
st = await ask(D, { do: "estado" }); ok(st.projects.length === 3 && st.used > st.quota, "sem Pro: está tudo lá");
ok(Buffer.from(await (await fetch((await ask(D, { do: "pecas", pieces: [full[2].h] })).pieces[0].get)).arrayBuffer()).equals(full[2].b), "e descarrega-se tudo");
ok((await save(D, pid(), 0, [piece(100)])).code === 507, "novos não entram");
ok((await save(D, pro[0], 1, [full[0], piece(5000)])).code === 507, "nem um que cresça");
ok((await save(D, pro[0], 1, [piece(80000)])).version === 2, "um que encolha entra");
await ask(D, { do: "apagar", project: pro[1], base: 1 }); ok((await ask(D, { do: "esvaziar" })).ok && (await ask(D, { do: "estado" })).projects.length === 2, "libertar espaço");
await sql(`update public.plans set pro = true, ends = now() - interval '1 minute' where user_id = '${D.id}'`); ok((await ask(D, { do: "estado" })).quota === 40000, "um mensal acabado já não é Pro");

// ---- apagar a conta leva tudo, e os ficheiros saem do R2
const before = (await (await fetch(S + "/teste/contas")).json()).files;
await sql(`set role supabase_auth_admin; delete from auth.users where id = '${D.id}'; reset role`);
ok((await ask(D, { do: "estado" })).code === 401, "a sessão de uma conta apagada não serve");
ok((await sql(`select count(*)::int n from public.cloud_pieces where user_id = '${D.id}'`))[0].n === 0 && (await sql(`select count(*)::int n from public.cloud_gone where object like 'u/${D.id}/%'`))[0].n > 0, "as linhas saíram e os ficheiros estão na lista");
for (let i = 0; i < 90 && (await sql("select count(*)::int n from public.cloud_gone"))[0].n; ++i) { const r = await ask(B, { do: "estado" }); if (r.code === 429) { await sql("delete from public.hits"); } }
await new Promise((k) => setTimeout(k, 500));
ok((await sql("select count(*)::int n from public.cloud_gone"))[0].n === 0 && (await (await fetch(S + "/teste/contas")).json()).files < before, "apagados no R2");
const lost = (await (await fetch(S + "/teste/contas")).json()).files, rows = (await sql("select count(*)::int n from public.cloud_pieces where kept"))[0].n; ok(lost >= rows, "nenhum pedaço em uso se apagou");

// ---- pedidos a mais
await sql("delete from public.hits"); let slow = 0; for (let i = 0; i < 305; ++i) if ((await ask(B, { do: "estado" })).code === 429) ++slow; ok(slow === 5, "300 por hora " + slow);
ok((await ask(A, { do: "estado" })).code === 200, "e só trava quem exagera");
await sql(`insert into public.cloud_puts (user_id, many) values ('${B.id}', 30000)`); ok((await ask(B, { do: "enviar", project: pid(), pieces: [piece().h], sizes: [1000] })).code === 429, "limite de envios por dia");
console.log(`${good} passaram, ${bad} falharam`); process.exit(bad ? 1 : 0);
