# Ligar a Polar à loja e às apps

A Polar (polar.sh) é o vendedor oficial (merchant of record): cobra o cliente, emite o recibo, trata dos impostos
e paga-te pelo Stripe Connect Express. Criar a conta e aceitar os termos é contigo.

## 1. Na Polar

1. Cria a conta e a organização, e liga o pagamento (Stripe Connect Express, como pessoa individual).
2. Para cada app, cria os produtos: por exemplo "Animation Studio Pro (vitalício)" com preço único e
   "Animation Studio Pro (mensal)" com assinatura.
3. Em cada produto, acrescenta o benefício **License Keys** (chave de licença). Se quiseres limitar aparelhos,
   ativa "activations" com o limite (por exemplo 3).
4. Em Catalog > Checkout Links, cria um link por plano e copia o URL.
5. Copia o `organization_id` (Settings).

## 2. No site

Em `assets/config.js`, na app certa:

```js
pro: { planos: [
  { id: "vitalicio", preco: "US$ 14,99", link: "https://buy.polar.sh/polar_cl_..." },
  { id: "mensal",    preco: "US$ 2,99 / mês", link: "https://buy.polar.sh/polar_cl_..." }
] }
```

O `id` dá o nome do plano: `vitalicio`, `mensal` ou `anual`. O link aceita `?locale=pt` e `?theme=dark` se quiseres.

## 3. Na app (Ativar Pro)

A app não precisa de servidor teu nem de token secreto: a Polar tem uma API pública para validar chaves.

1. Ecrã "Ativar Pro" com um campo para colar a chave.
2. Se o benefício usa activations, chama uma vez:
   `POST https://api.polar.sh/v1/customer-portal/license-keys/activate`
   com `{ "key": "...", "organization_id": "...", "label": "<nome do aparelho>" }`. Guarda o `id` devolvido.
3. Valida: `POST https://api.polar.sh/v1/customer-portal/license-keys/validate`
   com `{ "key": "...", "organization_id": "...", "activation_id": "..." }`.
   Resposta 200 com `"status": "granted"` = Pro. 404 = chave inválida, revogada ou expirada.
4. Guarda o resultado no telemóvel (com a data) para funcionar sem internet, e volta a validar de vez em quando
   (por exemplo a cada 7 dias com internet). Numa assinatura, `expires_at` diz até quando vale.

Cabeçalhos: `Content-Type: application/json`. Nunca metas um token de acesso da Polar dentro da app.
Para testar sem dinheiro real, usa o ambiente sandbox (`sandbox-api.polar.sh`).

Documentação: https://polar.sh/docs/features/benefits/validate-license-keys

## 4. Versão da Google Play

A versão que vai para a Play não pode ter botão nem link para comprar fora. Só mostra "Ativar Pro" para quem
já tem chave. A versão desta loja pode ter o botão de compra.

## Mais tarde (opcional)

Se quiseres login por email em vez de chave: um webhook da Polar (`order.paid`, `subscription.*`) para uma
função no Supabase que marca o email como Pro, e a app pergunta ao Supabase. A chave de licença é mais simples
para começar.
