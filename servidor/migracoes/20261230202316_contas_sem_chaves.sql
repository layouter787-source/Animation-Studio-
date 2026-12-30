-- Sem chaves: o Pro é da conta. A tabela das chaves (criada hoje, vazia) deixa de existir.
drop table public.licences;
drop function public.delete_my_account();

-- Nada disto se lê nem se escreve de fora: só a função do servidor lá chega.
create table public.customers (
  user_id uuid primary key references auth.users (id) on delete cascade,
  polar_id text not null unique
);
create table public.plans (
  user_id uuid primary key references auth.users (id) on delete cascade,
  pro boolean not null,
  kind text not null check (kind in ('', 'mensal', 'vitalicio')),
  ends timestamptz,
  checked timestamptz not null default now()
);
create table public.devices (
  user_id uuid not null references auth.users (id) on delete cascade,
  device text not null check (device ~ '^[0-9a-f]{64}$'),
  name text not null check (length(name) <= 60),
  added timestamptz not null default now(),
  seen timestamptz not null default now(),
  gone boolean not null default false,
  primary key (user_id, device)
);
create table public.signer (
  id int primary key default 1 check (id = 1),
  private_key text not null,
  public_key text not null
);
create table public.hits (
  user_id uuid not null references auth.users (id) on delete cascade,
  what text not null,
  since timestamptz not null default now(),
  many int not null default 1,
  primary key (user_id, what)
);
alter table public.customers enable row level security;
alter table public.plans enable row level security;
alter table public.devices enable row level security;
alter table public.signer enable row level security;
alter table public.hits enable row level security;
revoke all on public.customers, public.plans, public.devices, public.signer, public.hits from public, anon, authenticated;
grant all on public.customers, public.plans, public.devices, public.signer, public.hits to service_role;

-- O que se criar daqui para a frente nasce fechado.
alter default privileges in schema public revoke all on tables from anon, authenticated;
alter default privileges in schema public revoke all on sequences from anon, authenticated;
alter default privileges in schema public revoke execute on functions from public, anon, authenticated;

-- Conta um pedido; falso = já foram demasiados neste espaço de tempo.
create function public.may_ask(who uuid, kind text, most int, secs int) returns boolean
language plpgsql security invoker set search_path = '' as $$
declare n int;
begin
  insert into public.hits as h (user_id, what) values (who, kind)
  on conflict (user_id, what) do update set
    many = case when h.since < now() - make_interval(secs => secs) then 1 else h.many + 1 end,
    since = case when h.since < now() - make_interval(secs => secs) then now() else h.since end
  returning h.many into n;
  return n <= most;
end $$;

-- Dá um lugar a este telemóvel. Um pedido de cada vez por conta, para que vinte ao mesmo tempo não passem do limite.
create function public.take_seat(who uuid, dev text, label text, most int, monthly int) returns text
language plpgsql security invoker set search_path = '' as $$
begin
  perform pg_advisory_xact_lock(hashtextextended(who::text, 0));
  update public.devices set seen = now(), name = label where user_id = who and device = dev and not gone;
  if found then return 'ok'; end if;
  if (select count(*) from public.devices where user_id = who and not gone) >= most then return 'cheio'; end if;
  if (select count(*) from public.devices where user_id = who and added > now() - interval '30 days') >= monthly then return 'trocas'; end if;
  insert into public.devices (user_id, device, name) values (who, dev, label)
  on conflict (user_id, device) do update set gone = false, seen = now(), name = excluded.name;
  return 'ok';
end $$;
revoke all on function public.may_ask(uuid, text, int, int), public.take_seat(uuid, text, text, int, int) from public, anon, authenticated;
grant execute on function public.may_ask(uuid, text, int, int), public.take_seat(uuid, text, text, int, int) to service_role;

-- Entra-se só com o código que chega ao email. Quem puser uma palavra-passe no email de outra pessoa não fica com nenhuma porta aberta.
create function public.no_passwords() returns trigger language plpgsql security invoker set search_path = '' as $$
begin new.encrypted_password := null; return new; end $$;
revoke all on function public.no_passwords() from public, anon, authenticated;
grant execute on function public.no_passwords() to supabase_auth_admin;
grant usage on schema public to supabase_auth_admin;
create trigger no_passwords before insert or update on auth.users for each row execute function public.no_passwords();
