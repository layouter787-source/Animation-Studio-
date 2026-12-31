-- A entrada passou a ser com e-mail e senha, além do Google. Esta regra vinha de quando se entrava só com um código, e apagava todas as senhas.
drop trigger no_passwords on auth.users;
drop function public.no_passwords();
