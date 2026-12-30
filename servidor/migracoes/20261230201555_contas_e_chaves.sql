-- A conta guarda a chave Pro de cada pessoa, para a ter em qualquer telemóvel. Quem diz se a chave vale é sempre a loja, nunca esta tabela.
create table public.licences (
  user_id uuid primary key default auth.uid() references auth.users (id) on delete cascade,
  key text not null unique check (key ~ '^ASPRO-[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}$'),
  saved_at timestamptz not null default now()
);
alter table public.licences enable row level security;
revoke all on public.licences from anon, authenticated;
grant select, insert, delete on public.licences to authenticated;
grant update (key, saved_at) on public.licences to authenticated;
create policy "ver a minha" on public.licences for select to authenticated using ((select auth.uid()) = user_id);
create policy "guardar a minha" on public.licences for insert to authenticated with check ((select auth.uid()) = user_id);
create policy "mudar a minha" on public.licences for update to authenticated using ((select auth.uid()) = user_id) with check ((select auth.uid()) = user_id);
create policy "tirar a minha" on public.licences for delete to authenticated using ((select auth.uid()) = user_id);

-- Apagar a conta de dentro da app: só a de quem pede. A chave guardada vai com ela.
create function public.delete_my_account() returns void language plpgsql security definer set search_path = '' as $$
begin
  if auth.uid() is null then raise exception 'sem conta'; end if;
  delete from auth.users where id = auth.uid();
end $$;
revoke all on function public.delete_my_account() from public, anon;
grant execute on function public.delete_my_account() to authenticated;
