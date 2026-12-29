/* Mostra as páginas da loja. Rotas: #inicio, #app-<id>, #instalar, #termos, #privacidade, #contacto */
{
  const L = window.LOJA, C = window.CATALOGO, T = window.TEXTOS;
  const DATA_TERMOS = "2026-12-29";
  const $ = s => document.querySelector(s);
  const esc = v => String(v ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  const linkSeguro = u => /^https:\/\//i.test(u || "") ? u : "";

  let lingua = "pt";
  try { lingua = localStorage.getItem("loja-lingua") || (navigator.language || "pt").slice(0, 2); } catch (e) {}
  if (!T[lingua]) lingua = "pt";
  const t = k => T[lingua][k] ?? T.pt[k] ?? k;
  const tr = o => (o && (o[lingua] ?? o.pt)) || "";
  const cfg = id => (L.apps && L.apps[id]) || { estado: "breve", apk: {}, pro: { planos: [] } };

  const etiqueta = id => {
    const e = cfg(id).estado || "breve";
    return `<span class="tag tag-${esc(e)}">${esc(t("estado_" + e))}</span>`;
  };

  function cartao(a) {
    return `<a class="card" href="#app-${a.id}" style="--c:${a.cor}">
      <div class="ico">${a.icone}</div>
      <div class="card-txt"><h3>${esc(a.nome)}</h3><p>${esc(tr(a.resumo))}</p>${etiqueta(a.id)}</div>
      <span class="seta" aria-hidden="true">→</span></a>`;
  }

  function proPassos() {
    return `<section class="band pro" id="pro-sec"><div class="wrap">
      <h2>${esc(t("pro_titulo"))}</h2>
      <ol class="passos">${t("pro_passos").map((p, i) => `<li><span class="n">${i + 1}</span><h3>${esc(p[0])}</h3><p>${esc(p[1])}</p></li>`).join("")}</ol>
      <p class="mini">${esc(t("pro_nota"))}</p></div></section>`;
  }

  function inicio() {
    return `<section class="hero"><div class="wrap hero-g">
        <div class="hero-txt">
          <h1>${esc(tr(L.slogan))}</h1>
          <p class="lead">${esc(t("hero_sub"))}</p>
          <div class="btns"><a class="btn pri" href="#apps">${esc(t("hero_cta"))}</a><a class="btn" href="#instalar">${esc(t("hero_cta2"))}</a></div>
        </div>
        <div class="hero-art">${ARTE}</div>
      </div></section>
      <section class="band" id="apps-sec"><div class="wrap">
        <h2>${esc(t("apps_titulo"))}</h2><p class="sub">${esc(t("apps_intro"))}</p>
        <div class="grid">${C.map(cartao).join("")}</div>
      </div></section>
      ${proPassos()}`;
  }

  function nomePlano(id) {
    return t("plano_" + id) !== "plano_" + id ? t("plano_" + id) : id;
  }

  function paginaApp(a) {
    const c = cfg(a.id), apk = c.apk || {}, planos = (c.pro && c.pro.planos) || [];
    const url = linkSeguro(apk.url);
    const dl = url
      ? `<a class="btn pri big" href="${esc(url)}" rel="noopener">${esc(t("descarregar"))}</a>`
      : `<span class="btn big off" aria-disabled="true">${esc(t("download_breve"))}</span>`;
    const validos = planos.filter(p => linkSeguro(p.link));
    const compra = validos.length
      ? `<div class="planos">${validos.map(p => `<a class="plano" href="${esc(linkSeguro(p.link))}" rel="noopener"><span>${esc(nomePlano(p.id))}</span><b>${esc(p.preco)}</b><em>${esc(t("comprar"))} →</em></a>`).join("")}</div><p class="mini">${esc(t("pagamento_polar"))}</p>${c.pro.teste ? `<p class="teste">${esc(t("modo_teste"))}</p>` : ""}`
      : `<p class="mini">${esc(t("pro_breve"))}</p>`;
    const factos = [
      apk.versao && [t("versao"), apk.versao],
      apk.tamanho && [t("tamanho"), apk.tamanho],
      apk.android && [t("android"), `${apk.android} ${t("android_min")}`]
    ].filter(Boolean);
    const nota = a.nota ? `<p class="nota">${esc(tr(a.nota))}</p>` : "";
    const sha = apk.sha256 ? `<div class="sha"><span>${esc(t("sha"))}</span><code id="sha">${esc(apk.sha256)}</code><button type="button" id="copiar">${esc(t("copiar"))}</button><p class="mini">${esc(t("sha_ajuda"))}</p></div>` : "";
    return `<section class="band app-top" style="--c:${a.cor}"><div class="wrap">
        <a class="voltar" href="#apps">← ${esc(t("voltar"))}</a>
        <div class="app-head"><div class="ico big">${a.icone}</div>
          <div><h1>${esc(a.nome)}</h1><p class="lead">${esc(tr(a.resumo))}</p>${etiqueta(a.id)}</div></div>
        <div class="acoes">${dl}<a class="mini lk" href="#instalar">${esc(t("instalar_link"))}</a></div>
        ${factos.length ? `<dl class="factos">${factos.map(f => `<div><dt>${esc(f[0])}</dt><dd>${esc(f[1])}</dd></div>`).join("")}</dl>` : ""}
      </div></section>
      <section class="band"><div class="wrap cols">
        <div><p class="sobre">${esc(tr(a.sobre))}</p>${nota}
          <h2>${esc(t("funcoes"))}</h2><ul class="lista">${tr(a.funcoes).map(f => `<li>${esc(f)}</li>`).join("")}</ul></div>
        <aside class="caixa"><h2>Pro</h2>${compra}${sha}</aside>
      </div></section>`;
  }

  function instalar() {
    return `<section class="band"><div class="wrap texto">
      <h1>${esc(t("inst_titulo"))}</h1><p class="lead">${esc(t("inst_intro"))}</p>
      <ol class="guia">${t("inst_passos").map((p, i) => `<li><span class="n">${i + 1}</span><div><h3>${esc(p[0])}</h3><p>${esc(p[1])}</p></div></li>`).join("")}</ol>
      <h2>${esc(t("inst_atualizar_t"))}</h2><p>${esc(t("inst_atualizar"))}</p>
      <h2>${esc(t("inst_seguro_t"))}</h2><p>${esc(t("inst_seguro"))}</p>
    </div></section>`;
  }

  function legal(titulo, itens) {
    return `<section class="band"><div class="wrap texto">
      <h1>${esc(titulo)}</h1><p class="mini">${esc(t("atualizado"))} ${esc(DATA_TERMOS)}</p>
      ${itens.map(p => `<h2>${esc(p[0])}</h2><p>${esc(p[1])}</p>`).join("")}
    </div></section>`;
  }

  function contacto() {
    const e = (L.contacto && L.contacto.email) || "";
    const yt = linkSeguro(L.contacto && L.contacto.youtube), gh = linkSeguro(L.contacto && L.contacto.github);
    return `<section class="band"><div class="wrap texto">
      <h1>${esc(t("contacto_titulo"))}</h1><p class="lead">${esc(t("contacto_intro"))}</p>
      <div class="caixa">${e ? `<p><b>${esc(t("contacto_email"))}:</b> <a href="mailto:${esc(e)}">${esc(e)}</a></p>` : `<p>${esc(t("contacto_sem"))}</p>`}
      ${yt ? `<p><b>YouTube:</b> <a href="${esc(yt)}" rel="noopener">${esc(yt)}</a></p>` : ""}
      ${gh ? `<p><b>GitHub:</b> <a href="${esc(gh)}" rel="noopener">${esc(gh)}</a></p>` : ""}</div>
      <p>${esc(t("contacto_compra"))}</p>
    </div></section>`;
  }

  function cabecalho() {
    $("#topo").innerHTML = `<div class="wrap bar">
      <a class="marca" href="#inicio"><span class="logo" aria-hidden="true"></span>${esc(L.nome)}</a>
      <nav><a href="#apps">${esc(t("nav_apps"))}</a><a href="#instalar">${esc(t("nav_instalar"))}</a><a href="#pro">${esc(t("nav_pro"))}</a><a href="#contacto">${esc(t("nav_contacto"))}</a></nav>
      <div class="lng" role="group" aria-label="Língua / Language">${["pt", "en"].map(l => `<button type="button" data-l="${l}" aria-pressed="${l === lingua}">${l.toUpperCase()}</button>`).join("")}</div>
    </div>`;
    $("#rodape").innerHTML = `<div class="wrap foot">
      <div><b>${esc(L.nome)}</b> · © ${new Date().getFullYear()}</div>
      <div class="links"><a href="#termos">${esc(t("termos_titulo"))}</a><a href="#privacidade">${esc(t("priv_titulo"))}</a><a href="#contacto">${esc(t("nav_contacto"))}</a></div>
      <p class="mini">${esc(t("rodape_polar"))} ${esc(t("rodape_google"))}</p></div>`;
    document.querySelectorAll(".lng button").forEach(b => b.addEventListener("click", () => {
      lingua = b.dataset.l;
      try { localStorage.setItem("loja-lingua", lingua); } catch (e) {}
      mostrar();
    }));
  }

  function mostrar() {
    document.documentElement.lang = lingua === "pt" ? "pt" : "en";
    cabecalho();
    const h = (location.hash || "#inicio").slice(1);
    let html, alvo = null, titulo = L.nome;
    if (h === "inicio" || h === "") html = inicio();
    else if (h === "apps" || h === "pro") { html = inicio(); alvo = h === "apps" ? "apps-sec" : "pro-sec"; }
    else if (h.startsWith("app-") && C.find(a => a.id === h.slice(4))) { const a = C.find(a => a.id === h.slice(4)); html = paginaApp(a); titulo = `${a.nome} · ${L.nome}`; }
    else if (h === "instalar") { html = instalar(); titulo = `${t("nav_instalar")} · ${L.nome}`; }
    else if (h === "termos") { html = legal(t("termos_titulo"), t("termos")); titulo = `${t("termos_titulo")} · ${L.nome}`; }
    else if (h === "privacidade") { html = legal(t("priv_titulo"), t("privacidade")); titulo = `${t("priv_titulo")} · ${L.nome}`; }
    else if (h === "contacto") { html = contacto(); titulo = `${t("contacto_titulo")} · ${L.nome}`; }
    else html = `<section class="band"><div class="wrap texto"><h1>404</h1><p>${esc(t("pagina_nao"))}</p><a class="btn pri" href="#inicio">${esc(L.nome)}</a></div></section>`;
    $("#conteudo").innerHTML = html;
    document.title = titulo;
    const b = $("#copiar");
    if (b) b.addEventListener("click", async () => {
      try { await navigator.clipboard.writeText($("#sha").textContent); b.textContent = t("copiado"); } catch (e) {}
    });
    if (alvo) document.getElementById(alvo)?.scrollIntoView(); else window.scrollTo(0, 0);
  }

  const ARTE = `<svg viewBox="0 0 520 440" role="img" aria-label="Telemóvel com uma animação, um editor de código e uma parede de tijolos">
    <defs><linearGradient id="g1" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#1C263B"/><stop offset="1" stop-color="#131B2C"/></linearGradient></defs>
    <circle cx="300" cy="215" r="190" fill="#FF8A4C" opacity=".10"/><circle cx="300" cy="215" r="130" fill="#FF8A4C" opacity=".10"/>
    <g transform="translate(30 70) rotate(-8)"><rect width="170" height="150" rx="14" fill="#131B2C" stroke="#2C3A57"/>
      <circle cx="18" cy="18" r="4" fill="#FF6F85"/><circle cx="32" cy="18" r="4" fill="#FFCB57"/><circle cx="46" cy="18" r="4" fill="#3FD6A2"/>
      <g stroke-width="7" stroke-linecap="round"><path d="M20 48h40" stroke="#FF8A4C"/><path d="M68 48h60" stroke="#5B6B8C"/><path d="M34 70h50" stroke="#3FD6A2"/><path d="M92 70h40" stroke="#5B6B8C"/><path d="M34 92h80" stroke="#8EA2C8"/><path d="M20 114h30" stroke="#FF8A4C"/><path d="M58 114h22" stroke="#5B6B8C"/></g>
      <rect x="86" y="106" width="3" height="16" fill="#FF8A4C"/></g>
    <g transform="translate(190 20)"><rect width="190" height="390" rx="30" fill="#080D18" stroke="#2C3A57" stroke-width="2"/>
      <rect x="10" y="14" width="170" height="362" rx="22" fill="url(#g1)"/>
      <rect x="24" y="40" width="142" height="200" rx="6" fill="#FFF4EC"/>
      <path d="M40 210 Q95 60 150 210" stroke="#FF8A4C" stroke-width="2" stroke-dasharray="4 6" fill="none" opacity=".6"/>
      <circle cx="52" cy="176" r="12" fill="#0C1220" opacity=".12"/><circle cx="72" cy="128" r="12" fill="#0C1220" opacity=".22"/><circle cx="95" cy="110" r="12" fill="#0C1220" opacity=".4"/>
      <ellipse cx="120" cy="134" rx="13" ry="12" fill="#0C1220"/><ellipse cx="148" cy="208" rx="16" ry="9" fill="#0C1220"/>
      <g transform="translate(24 258)">${[0,1,2,3,4,5].map(i => `<rect x="${i*24}" y="0" width="20" height="30" rx="3" fill="${i===3?"#FF8A4C":"#2C3A57"}"/>`).join("")}
        <rect x="0" y="40" width="142" height="6" rx="3" fill="#2C3A57"/><rect x="0" y="40" width="88" height="6" rx="3" fill="#FF8A4C"/></g>
      <rect x="24" y="320" width="142" height="40" rx="12" fill="#FF8A4C"/><path d="M95 330v14m-7-6 7 7 7-7" stroke="#0C1220" stroke-width="3.5" fill="none" stroke-linecap="round" stroke-linejoin="round"/></g>
    <g transform="translate(370 250) rotate(7)"><rect width="130" height="110" rx="14" fill="#FFCB57"/>
      <g fill="#0C1220" opacity=".85"><rect x="14" y="66" width="48" height="16" rx="2"/><rect x="66" y="66" width="50" height="16" rx="2"/><rect x="14" y="46" width="22" height="16" rx="2"/><rect x="40" y="46" width="48" height="16" rx="2"/><rect x="92" y="46" width="24" height="16" rx="2"/></g>
      <text x="14" y="30" font-family="Red Hat Display,sans-serif" font-weight="700" font-size="18" fill="#0C1220">2,4 m²</text></g>
  </svg>`;

  addEventListener("hashchange", mostrar);
  mostrar();
}
