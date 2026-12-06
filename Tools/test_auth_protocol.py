#!/usr/bin/env python3
"""Independent protocol-vector checks; NOT an Unreal compile or integration test.
Uses Python's standard cryptographic bindings and the openssl command-line tool.
"""
import hashlib
import hmac
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SALT = bytes(range(32))
NONCE = bytes(range(32, 64))
KEY_HEX = 'd692d48a633606f9069a5c7681c6f4b7901894f39ea3ea7d333227bb194d8d2b'
PROOF_HEX = '5d4765fb1f659547db25c843a952e3ba2deb591439ce3a76cd100bbbea298213'

def proof(key, user, nonce=NONCE):
    message = f'PokemonNXT/login/v1\n{user}\n{SALT.hex()}\n{nonce.hex()}'
    return hmac.new(key, message.encode(), 'sha256').digest()

class AuthProtocolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.key = hashlib.pbkdf2_hmac('sha256', b'NXT Test Password 42', SALT, 600000)

    def test_pbkdf_vector(self):
        self.assertEqual(self.key.hex(), KEY_HEX)

    def test_proof_vector(self):
        self.assertEqual(proof(self.key, 'trainer_one').hex(), PROOF_HEX)

    def test_account_binding(self):
        self.assertNotEqual(proof(self.key, 'trainer_one'), proof(self.key, 'trainer_two'))

    def test_nonce_binding(self):
        self.assertNotEqual(proof(self.key, 'trainer_one'), proof(self.key, 'trainer_one', bytes(32)))

    def test_wrong_password(self):
        wrong = hashlib.pbkdf2_hmac('sha256', b'Different Password 42', SALT, 600000)
        self.assertFalse(hmac.compare_digest(proof(self.key, 'trainer_one'), proof(wrong, 'trainer_one')))

    @unittest.skipUnless(shutil.which('openssl'), 'openssl CLI unavailable')
    def test_rsa_oaep_registration_and_tamper(self):
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp)
            def run(*args, check=True):
                return subprocess.run(['openssl', *args], cwd=p, capture_output=True, check=check)
            run('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072', '-out', 'host.pem')
            run('pkey', '-in', 'host.pem', '-pubout', '-out', 'host-public.pem')
            payload = bytes([1, 1]) + NONCE + hashlib.sha256(b'trainer_one').digest() + self.key
            self.assertEqual(len(payload), 98)
            (p/'payload.bin').write_bytes(payload)
            options = ['-pkeyopt', 'rsa_padding_mode:oaep', '-pkeyopt', 'rsa_oaep_md:sha256', '-pkeyopt', 'rsa_mgf1_md:sha256']
            run('pkeyutl', '-encrypt', '-pubin', '-inkey', 'host-public.pem', '-in', 'payload.bin', '-out', 'envelope.bin', *options)
            cipher = (p/'envelope.bin').read_bytes()
            self.assertEqual(len(cipher), 384)
            self.assertNotIn(self.key, cipher)
            run('pkeyutl', '-decrypt', '-inkey', 'host.pem', '-in', 'envelope.bin', '-out', 'plain.bin', *options)
            self.assertEqual((p/'plain.bin').read_bytes(), payload)
            (p/'envelope.bin').write_bytes(cipher[:32] + bytes([cipher[32] ^ 1]) + cipher[33:])
            self.assertNotEqual(run('pkeyutl', '-decrypt', '-inkey', 'host.pem', '-in', 'envelope.bin', '-out', 'plain.bin', *options, check=False).returncode, 0)

if __name__ == '__main__':
    unittest.main(verbosity=2)
