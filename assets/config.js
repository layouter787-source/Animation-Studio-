/*
 * Configuração da loja. É o único ficheiro que precisas de mudar no dia a dia.
 *
 * - Enquanto "apk.url" estiver vazio, o botão Descarregar mostra "Em breve".
 * - Enquanto "pro.planos" estiver vazio, a página não mostra botão de compra.
 * - Os links de compra são "Checkout Links" da Polar (Polar > Catalog > Checkout Links).
 */
window.LOJA = {
  nome: "AMATCH Store",            // nome provisório: muda à vontade
  slogan: {
    pt: "As apps do AMATCH, direto de quem as faz.",
    en: "AMATCH's apps, straight from the person who makes them."
  },
  contacto: {
    email: "",                      // ex.: "suporte@oteudominio.com" (fica visível no site)
    youtube: "",                    // link do teu canal, se quiseres mostrar
    github: "https://github.com/layouter787-source"
  },
  // Organização da Polar (Polar > Settings). Só é usada pelas apps para validar chaves.
  polarOrganizationId: "",

  apps: {
    "animation-studio": {
      estado: "dev",                // "dev" = em desenvolvimento, "breve" = em breve, "disponivel"
      apk: { url: "", versao: "", tamanho: "", sha256: "", android: "9" },
      // Capturas de ecrã: caminhos de imagens (ex.: "img/as-1.webp"). Vazio = mostra "em breve".
      capturas: [],
      pro: {
        // teste: true mostra o aviso de modo de teste. Põe false quando trocares para os links reais da Polar.
        teste: true,
        planos: [
          { id: "mensal",    preco: "US$ 2,99 / mês", link: "https://sandbox-api.polar.sh/v1/checkout-links/polar_cl_QP6gevjuUbTSGTvU1tqfBcdOzfqnfCwgwZZWH3h3Bhq/redirect" },
          { id: "vitalicio", preco: "US$ 19,99",      link: "https://sandbox-api.polar.sh/v1/checkout-links/polar_cl_WqRIrevFBRsQ6tChrLrYaea87GRM4jMIpyXKf40Gy13/redirect" }
        ]
      }
    },
    "amatch-studio-code": {
      estado: "dev",
      apk: { url: "", versao: "", tamanho: "", sha256: "", android: "" },
      capturas: [],
      pro: { planos: [] }
    },
    "civil-calc": {
      estado: "breve",
      apk: { url: "", versao: "", tamanho: "", sha256: "", android: "" },
      capturas: [],
      pro: { planos: [] }
    }
  }
};
