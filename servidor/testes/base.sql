-- Uma base vazia com o mínimo que o Supabase traz, para correr as migrações verdadeiras nesta máquina.
do $$ begin
  create role anon nologin; create role authenticated nologin; create role service_role nologin bypassrls; create role supabase_auth_admin nologin;
exception when duplicate_object then null; end $$;
create schema auth;
create table auth.users (id uuid primary key default gen_random_uuid(), email text, email_confirmed_at timestamptz default now(), encrypted_password text, is_anonymous boolean default false);
grant usage on schema auth to supabase_auth_admin; grant all on auth.users to supabase_auth_admin;
create function auth.uid() returns uuid language sql as $$ select nullif(current_setting('request.jwt.claim.sub', true), '')::uuid $$;
grant usage on schema public to anon, authenticated, service_role;
