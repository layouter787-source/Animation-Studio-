# Servidor das contas (Supabase)

Projeto Supabase **animation-studio** (`okrutfbrtqizigzjszzv`). A app só fala com:

- o serviço de contas do Supabase (`/auth/v1/...`): criar conta, confirmar o email, entrar com email e senha ou com o Google, recuperar a senha,
  renovar a sessão, sair. A senha vai só para lá; a app nunca a guarda.
- a função **`conta`** (`servidor/conta/index.ts`), a única porta para as tabelas: `plano`, `comprar`, `recibos`, `apagar`.

As tabelas (`servidor/migracoes/`) não se leem nem escrevem de fora: só a função lá chega.

O que está no ar (31/12): a função `conta` na versão 3 e as migrações deste ramo. Desde a v3, quem foi reembolsado perde o Pro, o mensal
devolvido deixa de se cobrar, e uma conta com 2 reembolsos já não pode comprar (`comprar` responde 403 `reembolsos`; a app diz-o).
A migração `senhas_ligadas` (31/12) tirou o gatilho `no_passwords`, que vinha do tempo do código por email e apagava todas as senhas:
antes dela, nenhuma conta conseguia entrar com senha. Quem diz se o Pro está pago é sempre a loja (Polar),
perguntada pela função. O Pro vai para a app numa autorização assinada (Ed25519) com prazo de 14 dias e presa à instalação; a app confere-a com
a chave pública (`studio_account.hpp`, `kSigner`). A chave que assina nasceu no servidor e nunca sai de lá.

Nenhum segredo está neste repositório nem na app. A chave pública do Supabase (`sb_publishable_...`) pode estar à vista: não abre nenhuma tabela.

## O que só o dono pode fazer (no painel do Supabase e na conta Google dele)

1. **Loja**: em Edge Functions → Secrets, o segredo `POLAR_TOKEN` (token de acesso da organização na Polar; de testes enquanto for a loja de
   testes). Sem ele, "comprar" responde que a loja não está disponível.
2. **Email e senha**, em Authentication → Sign In / Providers → Email: deixar o Email ligado. "Confirm email" ligado é o mais seguro (a conta só
   entra depois de abrir o email); desligado, a conta entra logo ao ser criada. Em "Minimum password length" pôr **8** (a app já pede 8).
3. **Emails** (confirmar a conta e recuperar a senha), em Authentication → Emails:
   - Os modelos **"Confirm signup"** e **"Reset password"** têm de ter o código, `{{ .Token }}`, além do link `{{ .ConfirmationURL }}` que já lá
     está. A pessoa escreve o código na app, ou abre o link no telemóvel e a app abre sozinha. "Magic Link" já não se usa.
   - **SMTP próprio** (Resend, Brevo, …), em Authentication → Emails → SMTP Settings: continua a ser preciso. O envio do Supabase só entrega
     emails às pessoas da equipa do projeto e muito poucos por hora; sem SMTP, ninguém de fora recebe a confirmação nem o email da senha
     esquecida.
   - Os links voltam à app por `animationstudio://entrar`, o mesmo endereço do Google (ponto 4): não é preciso outro. A "Site URL" pode ficar
     `animationstudio://entrar`.
4. **Entrar com o Google**:
   - No Google Cloud Console (console.cloud.google.com): criar um projeto, preencher o ecrã de consentimento (OAuth consent screen, "External",
     nome da app e email de contacto) e, em Credentials, criar um "OAuth client ID" do tipo **Web application**, com este endereço em
     "Authorized redirect URIs": `https://okrutfbrtqizigzjszzv.supabase.co/auth/v1/callback`.
   - No Supabase, em Authentication → Sign In / Providers → Google: ligar ("Enable Sign in with Google") e colar o Client ID e o Client secret,
     e carregar em Save.
   - No Supabase, em Authentication → URL Configuration → Redirect URLs: juntar `animationstudio://entrar` (é por aí que o Google volta à app).
5. **Sessão permanente**: em Authentication → Sessions, deixar desligados "Time-box user sessions" e "Inactivity timeout" (assim estão por
   omissão; no plano grátis nem aparecem). A app renova a sessão sozinha e só pede para entrar outra vez se o servidor a recusar.
6. Um projeto grátis do Supabase pausa depois de uns dias sem uso: para a loja a sério, o plano pago, ou acordá-lo antes de cada teste.

## Ataques já feitos

Ao servidor (30/12): ler e escrever as tabelas e funções de fora, bilhetes forjados, pedidos estragados, dar-se privilégios, mudar o email,
palavras-passe, códigos ao acaso, 20 telemóveis ao mesmo tempo, demasiados pedidos: tudo recusado. Do lado da app: `studio_pro_test`
(ficheiro mexido, autorização copiada, assinada por outra chave, de outra conta, acabada, vinda do futuro, relógio atrasado, lixo).
Limite honesto: uma app modificada (pirateada) pode sempre saltar as verificações locais; nenhuma app está livre disso.
