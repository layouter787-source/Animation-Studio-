#!/bin/sh
# Faz a base de testes do zero e liga a cópia do servidor: montar.sh <ligação a um PostgreSQL vazio de testes> <porta> <pasta nova>
set -e
AQUI=$(cd "$(dirname "$0")" && pwd); LIGA=$1; PORTA=$2; PASTA=$3
psql -q "$LIGA/postgres" -c "drop database if exists nuvem$PORTA with (force)" -c "create database nuvem$PORTA"
psql -q -v ON_ERROR_STOP=1 "$LIGA/nuvem$PORTA" -f "$AQUI/base.sql" >/dev/null
for m in "$AQUI"/../migracoes/*.sql; do psql -q -v ON_ERROR_STOP=1 "$LIGA/nuvem$PORTA" -f "$m"; done
DATABASE="$LIGA/nuvem$PORTA" exec node "$AQUI/copia.mjs" "$PORTA" "$PASTA"
