# Pôr o site no ar

## Onde alojar

- **GitHub Pages** (grátis): repositório > Settings > Pages > Deploy from a branch > `main` / raiz.
  Num repositório privado, o Pages exige plano pago do GitHub; num repositório público é grátis.
- **Cloudflare Pages** (grátis, também com repositório privado): Create > Pages > ligar o repositório,
  sem comando de build, pasta de saída `/`.
- Domínio próprio (opcional): por exemplo `loja.oteudominio.com`, nas definições de qualquer um dos dois.

## Onde guardar os APKs

Nos **Releases** do GitHub de cada app (o repositório da app tem de ser público para o link funcionar sem login),
ou junto ao site numa pasta `apk/` se o ficheiro tiver menos de 100 MB. Põe em `config.js` o link, a versão,
o tamanho e o SHA-256 (`sha256sum app-release.apk`).

Publica só APKs assinados com a tua chave de release. A mesma chave em todas as versões, senão os utilizadores
não conseguem atualizar por cima.

## Registo de programador Android (antes de 2027)

O Google está a exigir que os programadores se registem e verifiquem a identidade para que as suas apps se
instalem em telemóveis Android certificados, também fora da Play. Começou em setembro de 2026 em alguns países e
passa a ser global em 2027. Quem já tem conta na Play Console verifica-se por lá; quem distribui só fora da Play
usa a Android Developer Console (conta de distribuição completa: US$ 25). Sem isso, os APKs da loja podem deixar
de instalar normalmente.

Fonte: https://support.google.com/android-developer-console/answer/16561738
