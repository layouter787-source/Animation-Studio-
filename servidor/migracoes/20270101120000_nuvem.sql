-- Nuvem e cópias: que pedaços cada pessoa tem guardados e que versões de cada projeto existem. Os ficheiros estão no R2 (Cloudflare); aqui só fica a lista.
-- NÃO ESTÁ NO AR. Nada disto se lê nem se escreve de fora: só a função `nuvem` lá chega.
-- Um projeto é uma lista de pedaços com o nome do que têm dentro (sha256): o que não mudou não se volta a enviar, e as versões partilham-nos.
-- O endereço de um pedaço no R2 é u/<pessoa>/<número da linha>. Um número nunca se repete: apagar um ficheiro antigo nunca apanha um novo.

create table public.cloud_pieces (
  id bigint generated always as identity primary key,
  user_id uuid not null references auth.users (id) on delete cascade,
  hash bytea not null check (octet_length(hash) = 32),
  size int not null check (size between 1 and 4300000),
  kept boolean not null default false,          -- já chegou ao R2 e tem o tamanho certo
  asked timestamptz not null default now(),     -- quando se pediu para o enviar; '-infinity' = já faz parte de uma versão
  unique (user_id, hash)
);
create table public.cloud_projects (
  user_id uuid not null references auth.users (id) on delete cascade,
  id text not null check (id ~ '^p[0-9a-f]{1,16}-[0-9a-f]{4}$'),
  card jsonb not null check (jsonb_typeof(card) = 'object' and length(card::text) <= 2000),
  head int not null,
  changed timestamptz not null default now(),
  deleted timestamptz,
  primary key (user_id, id)
);
create table public.cloud_versions (
  user_id uuid not null,
  project text not null,
  n int not null,
  manifest bigint not null,
  pieces bigint[] not null,                     -- todos, com o do manifesto
  bytes bigint not null,
  made timestamptz not null default now(),
  primary key (user_id, project, n),
  foreign key (user_id, project) references public.cloud_projects (user_id, id) on delete cascade
);
create table public.cloud_gone (object text primary key, since timestamptz not null default now());  -- ficheiros a apagar no R2
create table public.cloud_puts (
  user_id uuid not null references auth.users (id) on delete cascade,
  day date not null default current_date,
  many int not null default 0,
  primary key (user_id, day)
);
create index cloud_projects_deleted on public.cloud_projects (deleted) where deleted is not null;

alter table public.cloud_pieces enable row level security;
alter table public.cloud_projects enable row level security;
alter table public.cloud_versions enable row level security;
alter table public.cloud_gone enable row level security;
alter table public.cloud_puts enable row level security;
revoke all on public.cloud_pieces, public.cloud_projects, public.cloud_versions, public.cloud_gone, public.cloud_puts from public, anon, authenticated;
grant all on public.cloud_pieces, public.cloud_projects, public.cloud_versions, public.cloud_gone, public.cloud_puts to service_role;

-- Uma linha que sai (limpeza, projeto apagado de vez ou conta apagada) leva consigo o ficheiro.
create function public.cloud_drop() returns trigger language plpgsql security definer set search_path = '' as $$
begin
  insert into public.cloud_gone (object) select 'u/' || o.user_id || '/' || o.id from old_rows o on conflict do nothing;
  return null;
end $$;
create trigger cloud_drop after delete on public.cloud_pieces referencing old table as old_rows for each statement execute function public.cloud_drop();

-- Quanto espaço tem esta pessoa. É o único sítio que o diz: se a loja mudar, muda-se aqui.
create function public.cloud_quota(who uuid) returns bigint language sql stable security invoker set search_path = '' as $$
  select case when exists (select 1 from public.plans where user_id = who and pro and (ends is null or ends > now())) then 5000000000 else 200000000 end
$$;
create function public.cloud_used(who uuid) returns bigint language sql stable security invoker set search_path = '' as $$
  select coalesce(sum(size), 0)::bigint from public.cloud_pieces where user_id = who
$$;

-- O mesmo sem as versões anteriores nem o que se está a enviar: só os projetos como estão (e os apagados que ainda se recuperam).
create function public.cloud_current(who uuid) returns bigint language sql stable security invoker set search_path = '' as $$
  select coalesce(sum(x.size), 0)::bigint from public.cloud_pieces x where x.user_id = who and x.id in (
    select unnest(v.pieces) from public.cloud_versions v join public.cloud_projects p on p.user_id = v.user_id and p.id = v.project and p.head = v.n where v.user_id = who)
$$;

-- Tira os pedaços que já nenhuma versão usa. O que se está a enviar agora tem um dia para acabar.
create function public.cloud_clean(who uuid) returns void language sql security invoker set search_path = '' as $$
  with used as (select distinct unnest(pieces) as id from public.cloud_versions where user_id = who)
  delete from public.cloud_pieces p where p.user_id = who and p.asked < now() - interval '1 day' and not exists (select 1 from used u where u.id = p.id)
$$;

-- As versões anteriores: ficam as cinco últimas e mais uma por dia, até 30 dias. A atual nunca sai. Projetos apagados há 30 dias saem de vez.
create function public.cloud_thin(who uuid) returns void language plpgsql security invoker set search_path = '' as $$
declare gone int; more int;
begin
  delete from public.cloud_projects where user_id = who and deleted < now() - interval '30 days';
  get diagnostics gone = row_count;
  delete from public.cloud_versions v using (
    select x.project, x.n, row_number() over (partition by x.project order by x.n desc) as place,
           row_number() over (partition by x.project, x.made::date order by x.n desc) as today
    from public.cloud_versions x where x.user_id = who) r
  where v.user_id = who and v.project = r.project and v.n = r.n and r.place > 1
    and (v.made < now() - interval '30 days' or (r.place > 6 and r.today > 1));
  get diagnostics more = row_count;
  if gone + more > 0 or exists (select 1 from public.cloud_pieces where user_id = who and asked > '-infinity' and asked < now() - interval '1 day') then perform public.cloud_clean(who); end if;
end $$;

-- Faz espaço para [need] bytes sem passar de [room]: saem versões anteriores, da mais antiga para a mais nova. Nunca a atual, nem um projeto apagado.
create function public.cloud_make_room(who uuid, need bigint, room bigint) returns boolean language plpgsql security invoker set search_path = '' as $$
declare v record;
begin
  if public.cloud_used(who) + need <= room then return true; end if;
  for v in select x.project, x.n from public.cloud_versions x join public.cloud_projects p on p.user_id = x.user_id and p.id = x.project
           where x.user_id = who and x.n <> p.head order by x.made, x.n loop
    delete from public.cloud_versions where user_id = who and project = v.project and n = v.n;
    perform public.cloud_clean(who);
    if public.cloud_used(who) + need <= room then return true; end if;
  end loop;
  return false;
end $$;

-- Quais destes já cá estão: uma letra por pedaço, '1' = está.
create function public.cloud_have(who uuid, hashes text[]) returns text language sql stable security invoker set search_path = '' as $$
  select coalesce(string_agg(case when p.kept then '1' else '0' end, '' order by h.at), '')
  from unnest(hashes) with ordinality h(hash, at) left join public.cloud_pieces p on p.user_id = who and p.hash = decode(h.hash, 'hex')
$$;

-- Guarda lugar para estes pedaços. [more]: o que ainda falta pedir deste projeto, para se dizer logo que não cabe e não a meio.
-- Enquanto se envia, a versão que vai ser substituída não conta: senão um projeto grande nunca se podia atualizar.
create function public.cloud_ask(who uuid, pid text, hashes text[], sizes int[], more bigint, puts int) returns jsonb language plpgsql security invoker set search_path = '' as $$
declare quota bigint; fresh bigint; old bigint; n int; found jsonb; before bigint;
begin
  perform pg_advisory_xact_lock(hashtextextended('nuvem' || who::text, 0));
  quota := public.cloud_quota(who);
  select coalesce(sum(s.size), 0), count(*) into fresh, n from (select distinct on (h.hash) h.hash, h.size from unnest(hashes, sizes) h(hash, size)) s
    where not exists (select 1 from public.cloud_pieces p where p.user_id = who and p.hash = decode(s.hash, 'hex'));
  select coalesce(v.bytes, 0) into old from public.cloud_projects p join public.cloud_versions v on v.user_id = p.user_id and v.project = p.id and v.n = p.head where p.user_id = who and p.id = pid;
  if not public.cloud_make_room(who, fresh + greatest(more, 0), greatest(quota, public.cloud_current(who)) + coalesce(old, 0)) then
    return jsonb_build_object('full', true, 'quota', quota, 'used', public.cloud_used(who), 'need', fresh + greatest(more, 0));
  end if;
  if (select count(*) from public.cloud_pieces where user_id = who) + n > quota / 32768 + 1000 then return jsonb_build_object('full', true, 'quota', quota, 'used', public.cloud_used(who), 'need', fresh); end if;
  insert into public.cloud_puts as c (user_id, many) values (who, cardinality(hashes)) on conflict (user_id, day) do update set many = c.many + cardinality(hashes) returning many into n;
  if n > puts then return jsonb_build_object('slow', true); end if;
  delete from public.cloud_puts where user_id = who and day < current_date - 2;
  select coalesce(max(id), 0) into before from public.cloud_pieces where user_id = who;
  insert into public.cloud_pieces as p (user_id, hash, size) select who, decode(h.hash, 'hex'), min(h.size) from unnest(hashes, sizes) h(hash, size) group by h.hash
    on conflict (user_id, hash) do update set asked = case when p.asked = '-infinity' then p.asked else now() end;
  select jsonb_agg(jsonb_build_object('id', p.id, 'size', p.size, 'kept', p.kept, 'again', p.id <= before) order by h.at) into found
    from unnest(hashes) with ordinality h(hash, at) join public.cloud_pieces p on p.user_id = who and p.hash = decode(h.hash, 'hex');
  return jsonb_build_object('pieces', found);
end $$;

-- Os números e os tamanhos destes pedaços, pela ordem em que se perguntou; nulo = não existe.
create function public.cloud_find(who uuid, hashes text[]) returns jsonb language sql stable security invoker set search_path = '' as $$
  select coalesce(jsonb_agg(case when p.id is null then null else jsonb_build_object('id', p.id, 'size', p.size, 'kept', p.kept) end order by h.at), '[]'::jsonb)
  from unnest(hashes) with ordinality h(hash, at) left join public.cloud_pieces p on p.user_id = who and p.hash = decode(h.hash, 'hex')
$$;
create function public.cloud_arrived(who uuid, ids bigint[]) returns void language sql security invoker set search_path = '' as $$
  update public.cloud_pieces set kept = true where user_id = who and id = any(ids)
$$;

-- Uma versão nova. Só entra se for a continuação da que cá está ([base]); se entretanto outro aparelho guardou, devolve 'mudou' e não toca em nada.
create function public.cloud_commit(who uuid, pid text, base int, manifest text, hashes text[], about jsonb) returns jsonb language plpgsql security invoker set search_path = '' as $$
declare p public.cloud_projects; ids bigint[]; total bigint; m bigint; mine bigint; quota bigint; had bigint; next int;
begin
  perform pg_advisory_xact_lock(hashtextextended('nuvem' || who::text, 0));
  select * into p from public.cloud_projects where user_id = who and id = pid;
  select id into m from public.cloud_pieces where user_id = who and hash = decode(manifest, 'hex') and kept;
  if p.id is not null then
    select v.manifest into mine from public.cloud_versions v where v.user_id = who and v.project = pid and v.n = p.head;
    if mine = m then  -- é igual ao que cá está (ou a resposta anterior perdeu-se no caminho)
      update public.cloud_projects set deleted = null, card = about where user_id = who and id = pid;
      return jsonb_build_object('version', p.head);
    end if;
    if p.head <> base then return jsonb_build_object('changed', p.head); end if;
  elsif base <> 0 then return jsonb_build_object('changed', 0);
  end if;
  select array_agg(x.id), sum(x.size) into ids, total from public.cloud_pieces x
    where x.user_id = who and x.kept and x.hash in (select decode(h, 'hex') from unnest(hashes || manifest) h);
  if m is null or coalesce(cardinality(ids), 0) <> (select count(distinct h) from unnest(hashes || manifest) h) then return jsonb_build_object('missing', true); end if;
  if p.id is null and (select count(*) from public.cloud_projects where user_id = who) >= 2000 then return jsonb_build_object('full', true); end if;
  quota := public.cloud_quota(who);
  had := public.cloud_current(who);
  next := coalesce(p.head, 0) + 1;
  insert into public.cloud_projects (user_id, id, card, head) values (who, pid, about, next)
    on conflict (user_id, id) do update set card = about, head = next, changed = now(), deleted = null;
  insert into public.cloud_versions (user_id, project, n, manifest, pieces, bytes) values (who, pid, next, m, ids, total);
  update public.cloud_pieces set asked = '-infinity' where user_id = who and id = any(ids);
  perform public.cloud_thin(who);
  if public.cloud_used(who) > quota and not public.cloud_make_room(who, 0, quota) then
    -- nem sem versões anteriores cabe: só passa se a pessoa ficar com menos do que tinha (deixou o Pro e está a aliviar)
    if public.cloud_current(who) >= had then raise exception 'cheio' using errcode = 'P0001'; end if;
  end if;
  return jsonb_build_object('version', next, 'used', public.cloud_current(who));
end $$;

create function public.cloud_state(who uuid) returns jsonb language plpgsql security invoker set search_path = '' as $$
begin
  perform pg_advisory_xact_lock(hashtextextended('nuvem' || who::text, 0));
  perform public.cloud_thin(who);
  return jsonb_build_object('quota', public.cloud_quota(who), 'used', public.cloud_current(who), 'projects', (
    select coalesce(jsonb_agg(jsonb_build_object('id', p.id, 'card', p.card, 'version', p.head, 'bytes', v.bytes, 'manifest', encode(x.hash, 'hex'),
      'changed', floor(extract(epoch from p.changed))::bigint, 'deleted', floor(extract(epoch from p.deleted))::bigint) order by p.changed desc), '[]'::jsonb)
    from public.cloud_projects p join public.cloud_versions v on v.user_id = p.user_id and v.project = p.id and v.n = p.head
      join public.cloud_pieces x on x.id = v.manifest and x.user_id = who where p.user_id = who));
end $$;
create function public.cloud_history(who uuid, pid text) returns jsonb language sql stable security invoker set search_path = '' as $$
  select coalesce(jsonb_agg(jsonb_build_object('n', n, 'bytes', bytes, 'made', floor(extract(epoch from made))::bigint) order by n desc), '[]'::jsonb) from public.cloud_versions where user_id = who and project = pid
$$;
-- O manifesto de uma versão (0 = a atual): o número do pedaço onde está.
create function public.cloud_open(who uuid, pid text, want int) returns jsonb language sql stable security invoker set search_path = '' as $$
  select jsonb_build_object('version', v.n, 'id', v.manifest, 'size', x.size, 'hash', encode(x.hash, 'hex')) from public.cloud_projects p
    join public.cloud_versions v on v.user_id = p.user_id and v.project = p.id and v.n = case when want = 0 then p.head else want end
    join public.cloud_pieces x on x.id = v.manifest and x.user_id = who where p.user_id = who and p.id = pid
$$;
-- Apagar só põe de lado: recupera-se durante 30 dias. [base]: a versão que se viu; se outro aparelho guardou depois, não se apaga.
create function public.cloud_delete(who uuid, pid text, base int) returns text language plpgsql security invoker set search_path = '' as $$
declare h int;
begin
  perform pg_advisory_xact_lock(hashtextextended('nuvem' || who::text, 0));
  select head into h from public.cloud_projects where user_id = who and id = pid;
  if h is null then return 'ok'; end if;
  if h <> base then return 'mudou'; end if;
  update public.cloud_projects set deleted = coalesce(deleted, now()) where user_id = who and id = pid;
  return 'ok';
end $$;
create function public.cloud_revive(who uuid, pid text) returns boolean language plpgsql security invoker set search_path = '' as $$
begin
  update public.cloud_projects set deleted = null where user_id = who and id = pid and deleted is not null;
  return found;
end $$;
-- Apagar de vez, e libertar o espaço: só o que já está nos apagados. Sem [pid], todos.
create function public.cloud_empty(who uuid, pid text) returns void language plpgsql security invoker set search_path = '' as $$
begin
  perform pg_advisory_xact_lock(hashtextextended('nuvem' || who::text, 0));
  delete from public.cloud_projects where user_id = who and deleted is not null and (pid is null or id = pid);
  perform public.cloud_clean(who);
end $$;
-- Ficheiros a apagar no R2, os mais antigos primeiro; e de caminho arruma a casa de quem já cá não vem.
create function public.cloud_sweep(most int) returns text[] language plpgsql security invoker set search_path = '' as $$
declare w uuid;
begin
  for w in select distinct user_id from public.cloud_projects where deleted < now() - interval '31 days' limit 3 loop
    if pg_try_advisory_xact_lock(hashtextextended('nuvem' || w::text, 0)) then perform public.cloud_thin(w); end if;
  end loop;
  return array(select object from public.cloud_gone order by since limit most);
end $$;
create function public.cloud_swept(objects text[]) returns void language sql security invoker set search_path = '' as $$ delete from public.cloud_gone where object = any(objects) $$;

do $$ declare f record; begin
  for f in select p.oid::regprocedure as sig from pg_proc p join pg_namespace n on n.oid = p.pronamespace where n.nspname = 'public' and p.proname like 'cloud\_%' loop
    execute format('revoke all on function %s from public, anon, authenticated', f.sig);
    execute format('grant execute on function %s to service_role', f.sig);
  end loop;
end $$;
