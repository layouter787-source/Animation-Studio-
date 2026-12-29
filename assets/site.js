/* Mostra as páginas da loja. Rotas: #inicio, #apps, #pro, #app-<id>, #instalar, #termos, #privacidade, #contacto */
{
  const L = window.LOJA, C = window.CATALOGO, T = window.TEXTOS;
  const DATA_TERMOS = "2026-12-29";
  const $ = s => document.querySelector(s);
  const esc = v => String(v ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  const linkSeguro = u => /^https:\/\//i.test(u || "") ? u : "";
  const calmo = matchMedia("(prefers-reduced-motion: reduce)").matches;
  const fino = matchMedia("(hover: hover) and (pointer: fine)").matches;

  let lingua = "pt";
  try { lingua = localStorage.getItem("loja-lingua") || (navigator.language || "pt").slice(0, 2); } catch (e) {}
  if (!T[lingua]) lingua = "pt";
  const t = k => T[lingua][k] ?? T.pt[k] ?? k;
  const tr = o => (o && (o[lingua] ?? o.pt)) || "";
  const cfg = id => (L.apps && L.apps[id]) || { estado: "breve", apk: {}, pro: { planos: [] } };
  const nomePlano = id => T[lingua]["plano_" + id] || id;
  const planosDe = id => ((cfg(id).pro || {}).planos || []).filter(p => linkSeguro(p.link));

  const etiqueta = id => {
    const e = cfg(id).estado || "breve";
    return `<span class="tag tag-${esc(e)}"><i></i>${esc(t("estado_" + e))}</span>`;
  };

  /* Pequena animação de uma bola a saltar, com papel vegetal e linha do tempo. */
  const BOLA = `<svg class="bola" viewBox="0 0 300 240" aria-hidden="true">
    <rect x="8" y="8" width="284" height="186" rx="14" class="folha"/>
    <path d="M40 170 Q150 10 260 170" class="arco"/>
    <circle cx="70" cy="118" r="13" class="eco e1"/><circle cx="105" cy="78" r="13" class="eco e2"/><circle cx="140" cy="64" r="13" class="eco e3"/>
    <g class="bx"><ellipse cx="0" cy="180" rx="16" ry="4" class="sombra"/><g class="by"><ellipse class="bb" cx="0" cy="0" rx="15" ry="15"/></g></g>
    <g class="fita">${[0, 1, 2, 3, 4, 5, 6, 7].map(i => `<rect x="${12 + i * 35}" y="206" width="29" height="26" rx="5" style="--i:${i}"/>`).join("")}</g>
  </svg>`;

  let filtro = "todas", busca = "";
  const cats = ["todas", ...new Set(C.map(a => a.categoria))];
  const nomeCat = c => t("cat_" + c);
  const dataSafety = a => (t("privacidade").find(p => p[0] === a.nome) || [])[1] || "";

  function botaoInstalar(a, grande) {
    const url = linkSeguro((cfg(a.id).apk || {}).url);
    return url
      ? `<a class="btn pri ${grande ? "big largo" : "peq"}" href="${esc(url)}" rel="noopener">${esc(t("instalar"))}</a>`
      : `<span class="btn ${grande ? "big largo" : "peq"} off" aria-disabled="true">${esc(grande ? t("download_breve") : t("estado_" + (cfg(a.id).estado || "breve")))}</span>`;
  }

  function precos(id) {
    const ps = planosDe(id), teste = (cfg(id).pro || {}).teste;
    if (!ps.length) return `<p class="mini">${esc(t("pro_breve"))}</p>`;
    return `<div class="planos">${ps.map((p, i) => `<a class="plano ${i === ps.length - 1 ? "plano-top" : ""}" href="${esc(linkSeguro(p.link))}" rel="noopener">
        <span class="plano-n">${esc(nomePlano(p.id))}</span><b>${esc(p.preco)}</b><em>${esc(t("comprar"))} <i aria-hidden="true">→</i></em></a>`).join("")}</div>
      <p class="mini">${esc(t("pagamento_polar"))}</p>${teste ? `<p class="teste">${esc(t("modo_teste"))}</p>` : ""}`;
  }

  const tile = (a, i) => `<a class="tile rv" style="--c:${a.cor};--d:${i * 70}ms" href="#app-${a.id}">
      <div class="ico">${a.icone}</div><b>${esc(a.nome)}</b><span>${esc(nomeCat(a.categoria))}</span>${etiqueta(a.id)}</a>`;

  const linha = (a, i) => `<div class="linha rv" style="--c:${a.cor};--d:${i * 60}ms">
      <a class="linha-l" href="#app-${a.id}"><div class="ico">${a.icone}</div>
        <div class="linha-t"><b>${esc(a.nome)}</b><span>${esc(tr(a.resumo))}</span><small>${esc(t("programador"))} · ${esc(nomeCat(a.categoria))}</small></div></a>
      <a class="btn peq" href="#app-${a.id}">${esc(t("obter"))}</a></div>`;

  function listaFiltrada() {
    const q = busca.trim().toLowerCase();
    return C.filter(a => (filtro === "todas" || a.categoria === filtro) &&
      (!q || [a.nome, tr(a.resumo), tr(a.sobre), nomeCat(a.categoria), ...tr(a.funcoes)].join(" ").toLowerCase().includes(q)));
  }

  function resultados() {
    const l = listaFiltrada();
    return l.length ? l.map(linha).join("") : `<p class="vazio">${esc(t("sem_resultados"))}</p>`;
  }

  function inicio() {
    const d = C[0];
    const ps = planosDe(d.id), dp = ps.find(p => p.id === "vitalicio") || ps[0];
    return `<section class="loja"><div class="wrap">
      <div class="chips" role="group" aria-label="${esc(t("info_categoria"))}">${cats.map(c => `<button type="button" class="chip" data-cat="${c}" aria-pressed="${c === filtro}">${esc(nomeCat(c))}</button>`).join("")}</div>
      <div id="vista-destaque" ${busca || filtro !== "todas" ? "hidden" : ""}>
        <h2 class="sec rv">${esc(t("em_destaque"))}</h2>
        <a class="banner rv" style="--c:${d.cor}" href="#app-${d.id}">
          <div class="aurora so" aria-hidden="true"><span></span><span></span></div>
          <div class="banner-txt"><div class="ico">${d.icone}</div><h1>${esc(d.nome)}</h1><p>${esc(tr(d.resumo))}</p>
            <div class="banner-meta">${etiqueta(d.id)}${dp ? `<span class="tag">Pro · ${esc(dp.preco)}</span>` : ""}</div></div>
          <div class="banner-arte">${BOLA}</div>
        </a>
        <h2 class="sec rv">${esc(t("apps_titulo"))}</h2>
        <div class="tiras">${C.map(tile).join("")}</div>
      </div>
      <h2 class="sec rv" id="apps-sec">${esc(t("todas_apps"))}</h2>
      <div class="lista-apps" id="resultados">${resultados()}</div>
    </div></section>
    <section class="band pro" id="pro-sec"><div class="wrap">
      <h2 class="rv">${esc(t("pro_titulo"))}</h2>
      <ol class="passos">${t("pro_passos").map((p, i) => `<li class="rv" style="--d:${i * 120}ms"><span class="n">${i + 1}</span><h3>${esc(p[0])}</h3><p>${esc(p[1])}</p></li>`).join("")}</ol>
      <p class="mini rv">${esc(t("pro_nota"))}</p>
    </div></section>`;
  }

  function paginaApp(a) {
    const c = cfg(a.id), apk = c.apk || {}, caps = (c.capturas || []).filter(x => typeof x === "string" && /^[\w./-]+\.(png|jpe?g|webp)$/i.test(x));
    const stats = [
      [t("info_estado"), t("estado_" + (c.estado || "breve"))],
      [t("tamanho"), apk.tamanho || "—"],
      [t("versao"), apk.versao || "—"],
      [t("android"), apk.android ? apk.android + "+" : "—"]
    ];
    const capt = caps.length
      ? caps.map((src, i) => `<figure class="cap"><img src="${esc(src)}" alt="${esc(a.nome)} ${i + 1}" loading="lazy"></figure>`).join("")
      : [0, 1, 2, 3].map(i => `<figure class="cap vazia" style="--i:${i}"><div class="ico">${a.icone}</div><figcaption>${esc(t("capturas_breve"))}</figcaption></figure>`).join("");
    const nov = a.novidades ? `<section class="bloco rv"><h2>${esc(t("novidades"))}</h2><p class="mini">${esc(t("novidades_dev"))}</p><ul class="pontos">${tr(a.novidades).map(n => `<li>${esc(n)}</li>`).join("")}</ul></section>` : "";
    const sha = apk.sha256 ? `<div class="sha"><span>${esc(t("sha"))}</span><code id="sha">${esc(apk.sha256)}</code><button type="button" id="copiar">${esc(t("copiar"))}</button><p class="mini">${esc(t("sha_ajuda"))}</p></div>` : "";
    const temPro = planosDe(a.id).length;
    return `<section class="ficha" style="--c:${a.cor}"><div class="aurora so" aria-hidden="true"><span></span><span></span></div><div class="wrap estreito">
        <a class="voltar" href="#inicio">← ${esc(t("voltar"))}</a>
        <div class="ficha-cab rv"><div class="ico huge">${a.icone}</div>
          <div><h1>${esc(a.nome)}</h1><a class="dev" href="#contacto">${esc(t("programador"))}</a><p class="mini">${esc(nomeCat(a.categoria))} · ${esc(temPro ? t("info_preco_v") : t("info_preco_g"))}</p></div></div>
        <dl class="stats rv">${stats.map(s => `<div><dd>${esc(s[1])}</dd><dt>${esc(s[0])}</dt></div>`).join("")}</dl>
        <div class="ficha-acoes rv">${botaoInstalar(a, true)}${temPro ? `<a class="btn big largo" href="#pro-app">${esc(t("comprar"))}</a>` : ""}</div>
        <a class="lk rv" href="#instalar">${esc(t("instalar_link"))}</a>
      </div></section>
      <div class="wrap estreito corpo" style="--c:${a.cor}">
        <section class="bloco rv"><div class="bloco-cab"><h2>${esc(t("capturas"))}</h2>
          <div class="setas"><button type="button" data-s="-1" aria-label="${esc(t("anterior"))}">←</button><button type="button" data-s="1" aria-label="${esc(t("seguinte"))}">→</button></div></div>
          <div class="caps" id="caps" tabindex="0">${capt}</div></section>
        <section class="bloco rv"><h2>${esc(t("acerca"))}</h2><p class="sobre">${esc(tr(a.sobre))}</p>
          ${a.nota ? `<p class="nota">${esc(tr(a.nota))}</p>` : ""}
          <ul class="pontos">${tr(a.funcoes).map(f => `<li>${esc(f)}</li>`).join("")}</ul>
          <div class="chips mini-chips"><span class="chip">${esc(nomeCat(a.categoria))}</span><span class="chip">Android</span></div></section>
        ${nov}
        <section class="bloco rv" id="pro-app"><h2>Pro</h2>${precos(a.id)}${sha}</section>
        <section class="bloco rv"><h2>${esc(t("seguranca"))}</h2><div class="caixa seg"><p>${esc(dataSafety(a))}</p><a href="#privacidade">${esc(t("seguranca_link"))} →</a></div></section>
        <section class="bloco rv"><h2>${esc(t("info"))}</h2><dl class="info">
          ${[[t("versao"), apk.versao || t("desconhecido")], [t("tamanho"), apk.tamanho || t("desconhecido")], [t("info_requisitos"), apk.android ? `${apk.android} ${t("android_min")}` : t("desconhecido")], [t("info_linguas"), a.linguas || "—"], [t("info_preco"), temPro ? t("info_preco_v") : t("info_preco_g")], [t("info_categoria"), nomeCat(a.categoria)], [t("info_programador"), t("programador")]].map(r => `<div><dt>${esc(r[0])}</dt><dd>${esc(r[1])}</dd></div>`).join("")}
        </dl></section>
      </div>`;
  }

  function ligarLoja() {
    document.querySelectorAll(".chip[data-cat]").forEach(b => b.addEventListener("click", () => {
      filtro = b.dataset.cat;
      document.querySelectorAll(".chip[data-cat]").forEach(x => x.setAttribute("aria-pressed", x === b));
      atualizarLista();
    }));
    const cx = $("#caps");
    document.querySelectorAll(".setas button").forEach(b => b.addEventListener("click", () => cx && cx.scrollBy({ left: Number(b.dataset.s) * cx.clientWidth * 0.8, behavior: calmo ? "auto" : "smooth" })));
    if (cx) cx.addEventListener("keydown", e => { if (e.key === "ArrowRight" || e.key === "ArrowLeft") { e.preventDefault(); cx.scrollBy({ left: (e.key === "ArrowRight" ? 1 : -1) * cx.clientWidth * 0.8, behavior: calmo ? "auto" : "smooth" }); } });
  }

  function atualizarLista() {
    const r = $("#resultados"), d = $("#vista-destaque");
    if (!r) return;
    r.innerHTML = resultados();
    r.querySelectorAll(".rv").forEach(e => e.classList.add("in"));
    if (d) d.hidden = !!busca.trim() || filtro !== "todas";
  }

  function instalar() {
    return `<section class="band topo-pag"><div class="wrap texto">
      <h1 class="rv">${esc(t("inst_titulo"))}</h1><p class="lead rv" style="--d:80ms">${esc(t("inst_intro"))}</p>
      <ol class="guia">${t("inst_passos").map((p, i) => `<li class="rv" style="--d:${i * 80}ms"><span class="n">${i + 1}</span><div><h3>${esc(p[0])}</h3><p>${esc(p[1])}</p></div></li>`).join("")}</ol>
      <div class="duas">
        <div class="caixa rv"><h2>${esc(t("inst_atualizar_t"))}</h2><p>${esc(t("inst_atualizar"))}</p></div>
        <div class="caixa rv" style="--d:100ms"><h2>${esc(t("inst_seguro_t"))}</h2><p>${esc(t("inst_seguro"))}</p></div>
      </div>
    </div></section>`;
  }

  function legal(titulo, itens) {
    return `<section class="band topo-pag"><div class="wrap texto">
      <h1 class="rv">${esc(titulo)}</h1><p class="mini rv">${esc(t("atualizado"))} ${esc(DATA_TERMOS)}</p>
      <div class="legal">${itens.map((p, i) => `<div class="rv" style="--d:${Math.min(i, 5) * 50}ms"><h2>${esc(p[0])}</h2><p>${esc(p[1])}</p></div>`).join("")}</div>
    </div></section>`;
  }

  function contacto() {
    const e = (L.contacto && L.contacto.email) || "";
    const yt = linkSeguro(L.contacto && L.contacto.youtube), gh = linkSeguro(L.contacto && L.contacto.github);
    return `<section class="band topo-pag"><div class="wrap texto">
      <h1 class="rv">${esc(t("contacto_titulo"))}</h1><p class="lead rv">${esc(t("contacto_intro"))}</p>
      <div class="caixa rv">${e ? `<p><b>${esc(t("contacto_email"))}:</b> <a href="mailto:${esc(e)}">${esc(e)}</a></p>` : `<p>${esc(t("contacto_sem"))}</p>`}
      ${yt ? `<p><b>YouTube:</b> <a href="${esc(yt)}" rel="noopener">${esc(yt)}</a></p>` : ""}
      ${gh ? `<p><b>GitHub:</b> <a href="${esc(gh)}" rel="noopener">${esc(gh)}</a></p>` : ""}</div>
      <p class="rv">${esc(t("contacto_compra"))}</p>
    </div></section>`;
  }

  function cabecalho() {
    $("#topo").innerHTML = `<div class="wrap bar">
      <a class="marca" href="#inicio"><span class="logo" aria-hidden="true"></span>${esc(L.nome)}</a>
      <label class="busca"><span class="lupa" aria-hidden="true"></span><input id="busca" type="search" placeholder="${esc(t("pesquisar"))}" aria-label="${esc(t("pesquisar"))}" value="${esc(busca)}" autocomplete="off"></label>
      <nav><a href="#inicio">${esc(t("nav_apps"))}</a><a href="#instalar">${esc(t("nav_instalar"))}</a><a href="#pro">${esc(t("nav_pro"))}</a><a href="#contacto">${esc(t("nav_contacto"))}</a></nav>
      <div class="lng" role="group" aria-label="Língua / Language">${["pt", "en"].map(l => `<button type="button" data-l="${l}" aria-pressed="${l === lingua}">${l.toUpperCase()}</button>`).join("")}</div>
    </div>`;
    $("#rodape").innerHTML = `<div class="wrap foot">
      <div class="foot-top"><a class="marca" href="#inicio"><span class="logo" aria-hidden="true"></span>${esc(L.nome)}</a>
      <div class="links"><a href="#apps">${esc(t("nav_apps"))}</a><a href="#instalar">${esc(t("nav_instalar"))}</a><a href="#termos">${esc(t("termos_titulo"))}</a><a href="#privacidade">${esc(t("priv_titulo"))}</a><a href="#contacto">${esc(t("nav_contacto"))}</a></div></div>
      <p class="mini">© ${new Date().getFullYear()} ${esc(L.nome)}. ${esc(t("rodape_polar"))} ${esc(t("rodape_google"))}</p></div>`;
    const bi = $("#busca");
    bi.addEventListener("input", () => {
      busca = bi.value;
      if ($("#resultados")) atualizarLista();
      else { location.hash = "#inicio"; }
    });
    document.querySelectorAll(".lng button").forEach(b => b.addEventListener("click", () => {
      lingua = b.dataset.l;
      try { localStorage.setItem("loja-lingua", lingua); } catch (e) {}
      mostrar(true);
    }));
  }

  let io = null;
  function revelar() {
    const els = document.querySelectorAll(".rv:not(.in)");
    if (calmo || !("IntersectionObserver" in window)) { els.forEach(e => e.classList.add("in")); return; }
    if (!io) io = new IntersectionObserver(es => es.forEach(e => { if (e.isIntersecting) { e.target.classList.add("in"); io.unobserve(e.target); } }), { rootMargin: "0px 0px -8% 0px", threshold: 0.08 });
    els.forEach(e => io.observe(e));
  }

  function inclinar() {
    if (calmo || !fino) return;
    document.querySelectorAll("[data-tilt]").forEach(el => {
      el.addEventListener("pointermove", ev => {
        const r = el.getBoundingClientRect(), x = (ev.clientX - r.left) / r.width, y = (ev.clientY - r.top) / r.height;
        el.style.setProperty("--rx", ((0.5 - y) * 6).toFixed(2) + "deg");
        el.style.setProperty("--ry", ((x - 0.5) * 8).toFixed(2) + "deg");
        el.style.setProperty("--mx", (x * 100).toFixed(1) + "%");
        el.style.setProperty("--my", (y * 100).toFixed(1) + "%");
      });
      el.addEventListener("pointerleave", () => { el.style.setProperty("--rx", "0deg"); el.style.setProperty("--ry", "0deg"); });
    });
  }

  function mostrar(manterPosicao) {
    document.documentElement.lang = lingua === "pt" ? "pt" : "en";
    const tinhaFoco = document.activeElement && document.activeElement.id === "busca";
    cabecalho();
    if (tinhaFoco) { const bi = $("#busca"); bi.focus(); bi.setSelectionRange(bi.value.length, bi.value.length); }
    const h = (location.hash || "#inicio").slice(1);
    let html, alvo = null, titulo = L.nome;
    const app = h.startsWith("app-") && C.find(a => a.id === h.slice(4));
    if (h === "inicio" || h === "") html = inicio();
    else if (h === "apps" || h === "pro") { html = inicio(); alvo = h === "apps" ? "apps-sec" : "pro-sec"; }
    else if (app) { html = paginaApp(app); titulo = `${app.nome} · ${L.nome}`; }
    else if (h === "instalar") { html = instalar(); titulo = `${t("nav_instalar")} · ${L.nome}`; }
    else if (h === "termos") { html = legal(t("termos_titulo"), t("termos")); titulo = `${t("termos_titulo")} · ${L.nome}`; }
    else if (h === "privacidade") { html = legal(t("priv_titulo"), t("privacidade")); titulo = `${t("priv_titulo")} · ${L.nome}`; }
    else if (h === "contacto") { html = contacto(); titulo = `${t("contacto_titulo")} · ${L.nome}`; }
    else html = `<section class="band topo-pag"><div class="wrap texto"><h1>404</h1><p>${esc(t("pagina_nao"))}</p><a class="btn pri" href="#inicio">${esc(L.nome)}</a></div></section>`;
    const m = $("#conteudo");
    m.classList.remove("entra"); void m.offsetWidth; m.classList.add("entra");
    m.innerHTML = html;
    document.title = titulo;
    document.querySelectorAll("nav a").forEach(a => a.classList.toggle("ativo", a.getAttribute("href") === "#" + h));
    const b = $("#copiar");
    if (b) b.addEventListener("click", async () => {
      try { await navigator.clipboard.writeText($("#sha").textContent); b.textContent = t("copiado"); } catch (e) {}
    });
    revelar(); inclinar(); ligarLoja();
    if (manterPosicao) return;
    if (tinhaFoco) return;
    if (alvo) document.getElementById(alvo)?.scrollIntoView({ behavior: calmo ? "auto" : "smooth" }); else window.scrollTo(0, 0);
  }

  addEventListener("scroll", () => document.body.classList.toggle("rolou", scrollY > 8), { passive: true });
  addEventListener("hashchange", () => mostrar());
  mostrar();
}
