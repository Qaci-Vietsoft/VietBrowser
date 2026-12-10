"""Tests for fork/scripts/dbsc_crypto.py (add-scam-and-login-protection, task 7.3):
ES256 and RS256 verification against known test vectors, on Linux.

Vectors: Project Wycheproof, copied from the Chromium checkout into
tests/fixtures/wycheproof-dbsc.json (every ES256 P1363 vector, a subset of the
RS256 ones); RFC 7638's JWK thumbprint example. When the `cryptography` package
is installed, signatures are also cross-checked against it. When the Chromium
checkout is present, every RS256 Wycheproof vector is run too.

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import json
import os
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import dbsc_crypto as c  # noqa: E402

FIXTURE = Path(__file__).resolve().parent / "fixtures" / "wycheproof-dbsc.json"
CHECKOUT = Path(os.environ.get("VB_CHROMIUM_SRC", Path.home() / "vb-chromium" / "src"))
CHECKOUT_RSA = (CHECKOUT / "third_party/boringssl/src/third_party/wycheproof_testvectors/"
                "rsa_signature_2048_sha256_test.json")

try:
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa, utils
    HAVE_CRYPTOGRAPHY = True
except ImportError:
    HAVE_CRYPTOGRAPHY = False

# RFC 7638 section 3.1: the RFC 7517 example RSA key and its thumbprint.
RFC7638_N = ("0vx7agoebGcQSuuPiLJXZptN9nndrQmbXEps2aiAFbWhM78LhWx4cbbfAAtVT86zwu1RK7aPF"
             "FxuhDR1L6tSoc_BJECPebWKRXjBZCiFV4n3oknjhMstn64tZ_2W-5JsGY4Hc5n9yBXArwl93lqt7_R"
             "N5w6Cf0h4QyQ5v-65YGjQR0_FDW2QvzqY368QQMicAtaSqzs8KJZgnYb9c7d0zgdAZHzu6qMQvRL5h"
             "ajrn1n91CbOpbISD08qNLyrdkt-bFTWhAI4vMQFh6WeZu0fM4lFd2NcRwr3XPksINHaQ-G_xBniIqb"
             "w0Ls1jF44-csFCur-kEgU8awapJzKnqDKgw")
RFC7638_THUMBPRINT = "NzbLsXh8uDCcd-6MNwXF4W_7noWXFZAfHkxZsRGC9Xs"


def run_vectors(test: unittest.TestCase, groups, verify) -> int:
    count = 0
    for group in groups:
        for tc_id, msg, sig, result in group["tests"]:
            if result == "acceptable":
                continue
            with test.subTest(tcId=tc_id):
                test.assertEqual(verify(group, bytes.fromhex(msg), bytes.fromhex(sig)),
                                 result == "valid")
            count += 1
    return count


class WycheproofTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.vectors = json.loads(FIXTURE.read_text())

    def test_es256_vectors(self) -> None:
        def verify(group, msg, sig):
            return c.es256_verify((int(group["x"], 16), int(group["y"], 16)), msg, sig)
        self.assertEqual(run_vectors(self, self.vectors["es256"], verify), 262)

    def test_rs256_vectors(self) -> None:
        def verify(group, msg, sig):
            return c.rs256_verify(int(group["n"], 16), int(group["e"], 16), msg, sig)
        self.assertGreaterEqual(run_vectors(self, self.vectors["rs256"], verify), 30)

    @unittest.skipUnless(CHECKOUT_RSA.is_file(), "Chromium checkout not present")
    def test_every_rs256_vector_in_the_checkout(self) -> None:
        data = json.loads(CHECKOUT_RSA.read_text())
        groups = [{"n": g["publicKey"]["modulus"], "e": g["publicKey"]["publicExponent"],
                   "tests": [[t["tcId"], t["msg"], t["sig"], t["result"]] for t in g["tests"]]}
                  for g in data["testGroups"]]

        def verify(group, msg, sig):
            return c.rs256_verify(int(group["n"], 16), int(group["e"], 16), msg, sig)
        self.assertGreater(run_vectors(self, groups, verify), 250)


class SignAndKeysTest(unittest.TestCase):
    def test_es256_round_trip(self) -> None:
        private, public = c.es256_generate()
        signature = c.es256_sign(private, b"challenge")
        self.assertEqual(len(signature), 64)
        self.assertTrue(c.es256_verify(public, b"challenge", signature))
        self.assertFalse(c.es256_verify(public, b"challengf", signature))
        other = c.es256_generate()[1]
        self.assertFalse(c.es256_verify(other, b"challenge", signature))
        self.assertFalse(c.es256_verify(public, b"challenge", signature[:63]))

    def test_rs256_round_trip(self) -> None:
        n, e, d = c.rsa_generate(2048)
        self.assertEqual(n.bit_length(), 2048)
        signature = c.rs256_sign(n, d, b"challenge")
        self.assertTrue(c.rs256_verify(n, e, b"challenge", signature))
        self.assertFalse(c.rs256_verify(n, e, b"other", signature))

    def test_jwk_thumbprint_matches_rfc7638(self) -> None:
        key = c.public_key_from_jwk({"kty": "RSA", "n": RFC7638_N, "e": "AQAB",
                                     "alg": "RS256", "kid": "2011-04-29"}, "RS256")
        self.assertEqual(key.thumbprint(), RFC7638_THUMBPRINT)

    def test_jwk_round_trip_and_rejections(self) -> None:
        private, public = c.es256_generate()
        jwk = c.es256_public_jwk(public)
        key = c.public_key_from_jwk(jwk, "ES256")
        self.assertTrue(key.verify(b"m", c.es256_sign(private, b"m")))
        off_curve = dict(jwk, y=c.b64url_encode(((public[1] + 1) % c.P).to_bytes(32, "big")))
        bad = [({"kty": "EC", "crv": "P-384", "x": jwk["x"], "y": jwk["y"]}, "ES256"),
               (off_curve, "ES256"),
               (dict(jwk, x=jwk["x"][:-2]), "ES256"),
               (jwk, "RS256"),
               (c.rsa_public_jwk(*c.rsa_generate(1024)[:2]), "RS256"),   # too short
               (jwk, "HS256"),
               ("not a dict", "ES256")]
        for value, alg in bad:
            with self.subTest(alg=alg, value=str(value)[:40]):
                with self.assertRaises(c.JwsError):
                    c.public_key_from_jwk(value, alg)

    def test_base64url_is_strict(self) -> None:
        self.assertEqual(c.b64url_decode(c.b64url_encode(b"\xfb\xff")), b"\xfb\xff")
        for text in ("+/8", "-_8=", "a", "a b"):
            with self.subTest(text=text), self.assertRaises(c.JwsError):
                c.b64url_decode(text)

    def test_jws_encode_decode(self) -> None:
        private, public = c.es256_generate()
        token = c.encode_jws({"alg": "ES256", "typ": "dbsc+jwt"}, {"jti": "x"},
                             lambda data: c.es256_sign(private, data))
        jws = c.decode_jws(token)
        self.assertEqual((jws.header["typ"], jws.payload["jti"]), ("dbsc+jwt", "x"))
        self.assertTrue(c.es256_verify(public, jws.signing_input, jws.signature))
        for broken in ("a.b", "..", token + ".x", "e30.W10." + token.split(".")[2]):
            with self.subTest(broken=broken[:20]), self.assertRaises(c.JwsError):
                c.decode_jws(broken)


@unittest.skipUnless(HAVE_CRYPTOGRAPHY, "cryptography not installed")
class CrossCheckTest(unittest.TestCase):
    def test_es256_against_cryptography(self) -> None:
        theirs = ec.generate_private_key(ec.SECP256R1())
        numbers = theirs.public_key().public_numbers()
        r, s = utils.decode_dss_signature(theirs.sign(b"msg", ec.ECDSA(hashes.SHA256())))
        raw = r.to_bytes(32, "big") + s.to_bytes(32, "big")
        self.assertTrue(c.es256_verify((numbers.x, numbers.y), b"msg", raw))

        private, public = c.es256_generate()
        signature = c.es256_sign(private, b"msg")
        der = utils.encode_dss_signature(int.from_bytes(signature[:32], "big"),
                                         int.from_bytes(signature[32:], "big"))
        key = ec.EllipticCurvePublicNumbers(public[0], public[1], ec.SECP256R1()).public_key()
        key.verify(der, b"msg", ec.ECDSA(hashes.SHA256()))   # raises if invalid

    def test_rs256_against_cryptography(self) -> None:
        theirs = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        numbers = theirs.public_key().public_numbers()
        signature = theirs.sign(b"msg", padding.PKCS1v15(), hashes.SHA256())
        self.assertTrue(c.rs256_verify(numbers.n, numbers.e, b"msg", signature))
        self.assertFalse(c.rs256_verify(numbers.n, numbers.e, b"msh", signature))


if __name__ == "__main__":
    unittest.main()
