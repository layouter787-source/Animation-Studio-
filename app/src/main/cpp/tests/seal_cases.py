# Gera tests/seal_cases.hpp: vetores do RFC 8032 e assinaturas ao acaso feitas com a biblioteca "cryptography" do Python,
# e autorizações (passes) assinadas com uma chave só de testes. Corre-se a partir de app/src/main/cpp: python3 tests/seal_cases.py
import base64, hashlib, json, random
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives import serialization

def raw_pub(k): return k.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
def b64u(b): return base64.urlsafe_b64encode(b).decode().rstrip('=')
out = ['// Feito por tests/seal_cases.py: não mudar à mão.', '#pragma once', 'namespace cases {',
       'struct Sig { const char *key, *msg, *sig; };']
rfc = [  # RFC 8032, 7.1: testes 1, 2 e 3
    ('d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a', '', 'e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b'),
    ('3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c', '72', '92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00'),
    ('fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025', 'af82', '6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a'),
]
rnd = random.Random(20261230)
sigs = list(rfc)
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
for k, m, g in rfc: Ed25519PublicKey.from_public_bytes(bytes.fromhex(k)).verify(bytes.fromhex(g), bytes.fromhex(m))  # copiados bem do RFC?
for i in range(60):
    k = Ed25519PrivateKey.from_private_bytes(bytes(rnd.randrange(256) for _ in range(32)))
    m = bytes(rnd.randrange(256) for _ in range(rnd.choice([0, 1, 31, 32, 33, 64, 111, 112, 127, 128, 129, 300])))
    sigs.append((raw_pub(k).hex(), m.hex(), k.sign(m).hex()))
out.append('const Sig kGood[] = {')
out += ['    {"%s", "%s", "%s"},' % s for s in sigs]
out.append('};')
# SHA-512 e SHA-256 de textos conhecidos
out.append('struct Hash { const char *msg, *h256, *h512; };')
out.append('const Hash kHash[] = {')
for m in [b'', b'abc', b'a' * 55, b'a' * 56, b'a' * 111, b'a' * 112, b'a' * 1000, bytes(range(256))]:
    out.append('    {"%s", "%s", "%s"},' % (m.hex(), hashlib.sha256(m).hexdigest(), hashlib.sha512(m).hexdigest()))
out.append('};')
# A chave de testes das autorizações. Não é a do servidor: essa nunca sai de lá.
test = Ed25519PrivateKey.from_private_bytes(hashlib.sha256(b'animation-studio: so para testes').digest())
other = Ed25519PrivateKey.from_private_bytes(hashlib.sha256(b'animation-studio: outra chave').digest())
out.append('const unsigned char kTestKey[32] = {%s};' % ', '.join('0x%02x' % b for b in raw_pub(test)))
U = '6f4d1c2a-0b3e-4d5f-8a9b-1c2d3e4f5a6b'
D = hashlib.sha256(b'telemovel de teste').hexdigest()
D2 = hashlib.sha256(b'outro telemovel').hexdigest()
def make(key, obj):
    text = b64u(json.dumps(obj, separators=(',', ':')).encode())
    return text + '.' + b64u(key.sign(text.encode()))
T0 = 1800000000
passes = {
    'kPassGood': make(test, {'v': 1, 'u': U, 'd': D, 'k': 'mensal', 't': T0, 'e': T0 + 14 * 86400}),
    'kPassLife': make(test, {'v': 1, 'u': U, 'd': D, 'k': 'vitalicio', 't': T0 + 86400, 'e': T0 + 15 * 86400}),
    'kPassForever': make(test, {'v': 1, 'u': U, 'd': D, 'k': 'vitalicio', 't': T0, 'e': 4102444800}),
    'kPassOtherPhone': make(test, {'v': 1, 'u': U, 'd': D2, 'k': 'mensal', 't': T0, 'e': T0 + 14 * 86400}),
    'kPassOtherKey': make(other, {'v': 1, 'u': U, 'd': D, 'k': 'mensal', 't': T0, 'e': T0 + 14 * 86400}),
    'kPassOld': make(test, {'v': 1, 'u': U, 'd': D, 'k': 'mensal', 't': T0 - 30 * 86400, 'e': T0 - 16 * 86400}),
    'kPassVersion': make(test, {'v': 2, 'u': U, 'd': D, 'k': 'mensal', 't': T0, 'e': T0 + 14 * 86400}),
    'kPassFuture': make(test, {'v': 1, 'u': U, 'd': D, 'k': 'mensal', 't': T0 + 5 * 86400, 'e': T0 + 19 * 86400}),
    # para os testes das ferramentas: dada em 2023, vale até 2100 (com o relógio verdadeiro)
    'kPassTests': make(test, {'v': 1, 'u': U, 'd': D, 'k': 'vitalicio', 't': 1700000000, 'e': 4102444800}),
}
out.append('const char* const kUser = "%s";' % U)
out.append('const char* const kPhone = "%s";' % D)
out.append('const char* const kOtherPhone = "%s";' % D2)
out.append('const long long kT0 = %d;' % T0)
for name, p in passes.items(): out.append('const char* const %s = "%s";' % (name, p))
out.append('}  // namespace cases')
open('tests/seal_cases.hpp', 'w').write('\n'.join(out) + '\n')
