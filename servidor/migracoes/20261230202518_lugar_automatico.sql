-- Entrar num telemóvel novo não pede nada à pessoa: se já não houver lugar, sai sozinho o que não se usa há mais tempo.
create or replace function public.take_seat(who uuid, dev text, label text, most int, monthly int) returns text
language plpgsql security invoker set search_path = '' as $$
begin
  perform pg_advisory_xact_lock(hashtextextended(who::text, 0));
  update public.devices set seen = now(), name = label where user_id = who and device = dev and not gone;
  if found then return 'ok'; end if;
  if (select count(*) from public.devices where user_id = who and added > now() - interval '30 days') >= monthly then return 'trocas'; end if;
  update public.devices set gone = true where user_id = who and device in (
    select device from public.devices where user_id = who and not gone order by seen desc, device offset greatest(most - 1, 0));
  insert into public.devices (user_id, device, name) values (who, dev, label)
  on conflict (user_id, device) do update set gone = false, seen = now(), added = now(), name = excluded.name;
  return 'ok';
end $$;
