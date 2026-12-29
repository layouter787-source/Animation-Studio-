# AMATCH Store (nome provisório)

Site estático da loja onde só o AMATCH publica as suas apps Android: página de cada app, download direto do APK,
compra do Pro pela Polar, guia para instalar APKs, termos, privacidade e contacto. Português e inglês.

Não tem passo de compilação: são ficheiros HTML, CSS e JS que qualquer alojamento estático serve
(GitHub Pages, Cloudflare Pages, Netlify).

## O que mudar no dia a dia

Só `assets/config.js`:

- `nome`: o nome da loja.
- `apps.<id>.estado`: `dev` (em desenvolvimento), `breve` (em breve) ou `disponivel`.
- `apps.<id>.apk`: link do APK, versão, tamanho, SHA-256 e Android mínimo. Sem `url`, o botão diz "Download em breve".
- `apps.<id>.pro.planos`: os planos com o link de checkout da Polar. Sem planos, não aparece botão de compra.
- `contacto.email`: o email de suporte (fica público no site).

Os textos das apps estão em `assets/catalogo.js`; os do site em `assets/textos.js`.

## Páginas

Tudo vive em `index.html`, com endereços por `#`:
`#inicio`, `#app-animation-studio`, `#app-amatch-studio-code`, `#app-civil-calc`, `#instalar`, `#termos`, `#privacidade`, `#contacto`.

## Mais

- `docs/POLAR.md`: criar os produtos na Polar e ligar a chave de licença à app.
- `docs/PUBLICAR.md`: pôr o site no ar, onde guardar os APKs e o registo de programador Android de 2027.

Os termos e a política de privacidade são um modelo simples, não aconselhamento jurídico.
