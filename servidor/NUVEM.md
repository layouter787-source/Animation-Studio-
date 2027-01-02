# A nuvem dos projetos

**Ainda não está ligada no servidor verdadeiro.** Escrita e testada numa cópia. Ligar precisa de um sim do dono a cada passo (ver "Para ligar").

## Como funciona

- Os ficheiros ficam no **Cloudflare R2** (escolha do dono, 01/01/2027); quem é de quem, e quanto cada um ocupa, fica no Supabase. 200 MB grátis, 5 GB no Pro:
  os dois números estão num só sítio, `cloud_quota` na migração.
- Um projeto parte-se em pedaços (48 KB a 1 MB, conforme o que está lá dentro; os vídeos em 4 MB), cada um com o nome da soma dele. Só se envia o que ainda lá não está: mais um
  traço são umas centenas de KB, e um envio cortado continua de onde ia.
- A app pede à função `nuvem` um endereço para cada pedaço. Serve 15 minutos, só para aquele pedaço, daquele tamanho. Os ficheiros vão e vêm diretos do R2.
- Cada projeto guarda a versão de agora, as 5 anteriores e uma por dia até 30 dias. Não contam para o espaço de quem usa, e são as primeiras a sair se ele faltar.
- Apagar põe de lado durante 30 dias. Apagar a conta apaga tudo o que é dela no R2 (`cloud_gone` diz à função o que apagar).
- Sem espaço: pára de enviar e avisa; nada se apaga. Quem deixa o Pro com mais de 200 MB descarrega tudo na mesma; só não guarda o que o faça crescer.
  **Falta o dono dizer se isso tem um prazo**; hoje não tem, e nada se apaga sozinho.

## Na app

`studio_cloud.hpp` (o motor, `cloud::Ferry`), `studio_cloudpack.hpp` (os pedaços), `studio_cloudpane.hpp` (o painel em Definições), `studio_cloudlink.hpp` (a internet do Android).
Só trabalha com a app aberta: em segundo plano precisava de uma peça em Java. `-Pnuvem=sim` liga-a na app; sem isso o painel diz que ainda não está ligada.

## Para ligar (tudo isto é do dono, ou espera um sim dele)

1. **Cloudflare**: ativar o R2 (pede um cartão no checkout; 10 GB grátis por mês), criar o bucket `projetos`, **privado**, sem domínio público, e uma chave de API "Object Read & Write" só para esse bucket.
2. **Supabase**, Edge Functions, Secrets: `R2_KEY`, `R2_SECRET`, `R2_URL` (`https://<conta>.r2.cloudflarestorage.com`) e, se o bucket tiver outro nome, `R2_BUCKET`. Nunca na app nem aqui.
3. Correr a migração `20270101120000_nuvem.sql` e publicar a função `nuvem` (`servidor/nuvem/index.ts`). Sem os segredos ela responde 503 e não faz nada.
4. Atacar a função verdadeira com contas de teste, e só depois um APK com `-Pnuvem=sim`.
5. Política de privacidade e "Segurança dos dados" da Google Play: passam a dizer que os projetos se guardam na nuvem quando a pessoa entra na conta.

Honestamente: os ficheiros vão cifrados pela internet e o R2 guarda-os cifrados, mas quem manda na conta da Cloudflare consegue, querendo, abri-los.

## Testes

- `servidor/testes/montar.sh <postgres> <porta> <pasta nova>` monta a cópia (contas, base de dados e um R2 a fingir que confere as assinaturas). `ataques.mjs` ataca-a: 106 ataques.
- `tests/studio_cloud_live_test.cpp` fala com essa cópia: outro telemóvel, dois ao mesmo tempo, cortes, a app morta à força, três telemóveis ao acaso. Corre à mão.
- `tests/studio_cloud_test.cpp` tem um servidor a fingir e mexe no painel com os dedos: corre na CI.
- `ferramentas/montra/nuvem.cpp` grava a cópia e o restauro. **Falta o telemóvel**: a internet do Android, saber que rede há, e o R2 verdadeiro.
