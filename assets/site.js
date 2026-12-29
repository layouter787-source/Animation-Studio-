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

  function cartao(a, i) {
    const grande = i === 0;
    return `<a class="card rv ${grande ? "card-xl" : ""}" href="#app-${a.id}" style="--c:${a.cor};--d:${i * 90}ms" data-tilt>
      <span class="brilho" aria-hidden="true"></span>
      <div class="card-top"><div class="ico">${a.icone}</div><div class="marcas">${grande ? `<span class="selo">${esc(t("destaque_app"))}</span>` : ""}${etiqueta(a.id)}</div></div>
      ${grande ? `<div class="card-arte">${BOLA}</div>` : ""}
      <div class="card-txt"><h3>${esc(a.nome)}</h3><p>${esc(tr(a.resumo))}</p></div>
      <span class="card-ir">${esc(t("ver"))} <b aria-hidden="true">→</b></span></a>`;
  }

  function precos(id, comBanner) {
    const ps = planosDe(id), teste = (cfg(id).pro || {}).teste;
    if (!ps.length) return `<p class="mini">${esc(t("pro_breve"))}</p>`;
    return `<div class="planos">${ps.map((p, i) => `<a class="plano rv ${i === ps.length - 1 ? "plano-top" : ""}" style="--d:${i * 100}ms" href="${esc(linkSeguro(p.link))}" rel="noopener">
        <span class="plano-n">${esc(nomePlano(p.id))}</span><b>${esc(p.preco)}</b><em>${esc(t("comprar"))} <i aria-hidden="true">→</i></em></a>`).join("")}</div>
      <p class="mini">${esc(t("pagamento_polar"))}</p>${teste && comBanner !== false ? `<p class="teste">${esc(t("modo_teste"))}</p>` : ""}`;
  }

  function inicio() {
    const as = C.find(a => a.id === "animation-studio");
    const ps = planosDe("animation-studio"), destaquePreco = ps.find(p => p.id === "vitalicio") || ps[0];
    return `<section class="hero"><div class="aurora" aria-hidden="true"><span></span><span></span><span></span></div>
      <div class="wrap hero-g">
        <div class="hero-txt">
          <span class="pill rv"><i></i>${esc(t("pill"))}</span>
          <h1 class="rv" style="--d:80ms">${esc(tr(L.slogan))}</h1>
          <p class="lead rv" style="--d:160ms">${esc(t("hero_sub"))}</p>
          <div class="btns rv" style="--d:240ms"><a class="btn pri" href="#apps">${esc(t("hero_cta"))} <i aria-hidden="true">→</i></a><a class="btn ghost" href="#instalar">${esc(t("hero_cta2"))}</a></div>
        </div>
        <div class="hero-art rv" style="--d:200ms">
          <div class="tel"><div class="tel-ecra"><div class="tel-bar"><span class="ico">${as.icone}</span><b>${esc(as.nome)}</b></div>${BOLA}<div class="tel-bt">↓ APK</div></div></div>
          <div class="flut f1">${C[1].icone}<span>${esc(C[1].nome)}</span></div>
          <div class="flut f2">${C[2].icone}<span>${esc(C[2].nome)}</span></div>
          ${destaquePreco ? `<div class="flut f3"><b>${esc(destaquePreco.preco)}</b><span>${esc(nomePlano(destaquePreco.id))}</span></div>` : ""}
        </div>
      </div>
      <div class="wrap"><div class="faixa">${t("destaques").map((d, i) => `<div class="rv" style="--d:${300 + i * 70}ms"><b>${esc(d[0])}</b><span>${esc(d[1])}</span></div>`).join("")}</div></div>
    </section>
    <section class="band" id="apps-sec"><div class="wrap">
      <div class="cab rv"><h2>${esc(t("apps_titulo"))}</h2><p class="sub">${esc(t("apps_intro"))}</p></div>
      <div class="bento">${C.map(cartao).join("")}</div>
    </div></section>
    <section class="band pro" id="pro-sec"><div class="wrap">
      <div class="cab rv"><h2>${esc(t("pro_titulo"))}</h2></div>
      <ol class="passos">${t("pro_passos").map((p, i) => `<li class="rv" style="--d:${i * 120}ms"><span class="n">${i + 1}</span><h3>${esc(p[0])}</h3><p>${esc(p[1])}</p></li>`).join("")}</ol>
      <p class="mini rv">${esc(t("pro_nota"))}</p>
      ${planosDe("animation-studio").length ? `<div class="precos rv"><div><h3>${esc(t("precos_titulo"))}</h3><p>${esc(t("precos_sub"))}</p></div>${precos("animation-studio")}</div>` : ""}
    </div></section>
    <section class="band fim"><div class="wrap fim-g rv">
      <div class="ico big">${as.icone}</div>
      <div><h2>${esc(t("cta_final"))}</h2><p class="sub">${esc(t("cta_final_sub"))}</p></div>
      <a class="btn pri" href="#app-animation-studio">${esc(t("ver"))} <i aria-hidden="true">→</i></a>
    </div></section>`;
  }

  function paginaApp(a) {
    const c = cfg(a.id), apk = c.apk || {};
    const url = linkSeguro(apk.url);
    const dl = url
      ? `<a class="btn pri big" href="${esc(url)}" rel="noopener">↓ ${esc(t("descarregar"))}</a>`
      : `<span class="btn big off" aria-disabled="true">${esc(t("download_breve"))}</span>`;
    const factos = [
      apk.versao && [t("versao"), apk.versao],
      apk.tamanho && [t("tamanho"), apk.tamanho],
      apk.android && [t("android"), `${apk.android}+`]
    ].filter(Boolean);
    const nota = a.nota ? `<p class="nota rv">${esc(tr(a.nota))}</p>` : "";
    const sha = apk.sha256 ? `<div class="sha"><span>${esc(t("sha"))}</span><code id="sha">${esc(apk.sha256)}</code><button type="button" id="copiar">${esc(t("copiar"))}</button><p class="mini">${esc(t("sha_ajuda"))}</p></div>` : "";
    return `<section class="app-top" style="--c:${a.cor}"><div class="aurora so" aria-hidden="true"><span></span><span></span></div><div class="wrap">
        <a class="voltar" href="#apps">← ${esc(t("voltar"))}</a>
        <div class="app-head">
          <div class="ico huge rv">${a.icone}</div>
          <div class="rv" style="--d:100ms">${etiqueta(a.id)}<h1>${esc(a.nome)}</h1><p class="lead">${esc(tr(a.resumo))}</p>
            <div class="acoes">${dl}<a class="lk" href="#instalar">${esc(t("instalar_link"))}</a></div>
            ${factos.length ? `<dl class="factos">${factos.map(f => `<div><dt>${esc(f[0])}</dt><dd>${esc(f[1])}</dd></div>`).join("")}</dl>` : ""}
          </div>
        </div>
      </div></section>
      <section class="band" style="--c:${a.cor}"><div class="wrap cols">
        <div>
          <p class="sobre rv">${esc(tr(a.sobre))}</p>${nota}
          <h2 class="rv">${esc(t("funcoes"))}</h2>
          <div class="feats">${tr(a.funcoes).map((f, i) => `<div class="feat rv" style="--d:${i * 60}ms" data-tilt><span class="fi" aria-hidden="true">${String(i + 1).padStart(2, "0")}</span><p>${esc(f)}</p></div>`).join("")}</div>
        </div>
        <aside class="caixa pro-caixa rv"><h2>Pro</h2>${precos(a.id)}${sha}</aside>
      </div></section>`;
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
      <nav><a href="#apps">${esc(t("nav_apps"))}</a><a href="#instalar">${esc(t("nav_instalar"))}</a><a href="#pro">${esc(t("nav_pro"))}</a><a href="#contacto">${esc(t("nav_contacto"))}</a></nav>
      <div class="lng" role="group" aria-label="Língua / Language">${["pt", "en"].map(l => `<button type="button" data-l="${l}" aria-pressed="${l === lingua}">${l.toUpperCase()}</button>`).join("")}</div>
    </div>`;
    $("#rodape").innerHTML = `<div class="wrap foot">
      <div class="foot-top"><a class="marca" href="#inicio"><span class="logo" aria-hidden="true"></span>${esc(L.nome)}</a>
      <div class="links"><a href="#apps">${esc(t("nav_apps"))}</a><a href="#instalar">${esc(t("nav_instalar"))}</a><a href="#termos">${esc(t("termos_titulo"))}</a><a href="#privacidade">${esc(t("priv_titulo"))}</a><a href="#contacto">${esc(t("nav_contacto"))}</a></div></div>
      <p class="mini">© ${new Date().getFullYear()} ${esc(L.nome)}. ${esc(t("rodape_polar"))} ${esc(t("rodape_google"))}</p></div>`;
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
    cabecalho();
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
    revelar(); inclinar();
    if (manterPosicao) return;
    if (alvo) document.getElementById(alvo)?.scrollIntoView({ behavior: calmo ? "auto" : "smooth" }); else window.scrollTo(0, 0);
  }

  addEventListener("scroll", () => document.body.classList.toggle("rolou", scrollY > 8), { passive: true });
  addEventListener("hashchange", () => mostrar());
  mostrar();
}
