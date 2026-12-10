#!/usr/bin/env python3
"""Signatures for the device-bound session test site (add-scam-and-login-protection,
task 7.3, design D5; spec stored-login-protection, "Stolen sign-in cookies stop
working on another device").

Standard library only, so that dbsc_test_site.py runs on a bare Windows or Mac
test machine (task 7.6) without installing anything. It implements the two
algorithms Chromium 156 offers for device-bound sessions
(net/device_bound_sessions/registration_fetcher_param.cc, AlgoFromString):

  ES256  ECDSA over P-256 with SHA-256; the JWS signature is the raw 64-byte
         r || s (Chromium converts its DER signature with
         crypto::ConvertEcdsaDerSignatureToRaw in session_binding_utils.cc)
  RS256  RSASSA-PKCS1-v1_5 with SHA-256

Verification is what the test site needs. Signing and key generation exist for
the scripted client test (tests/test_dbsc_test_site.py), which plays the
browser on Linux. They use Python integers and are not constant-time: they are
for tests only, never for protecting real data.

Verification is checked against Project Wycheproof's vectors
(tests/fixtures/wycheproof-dbsc.json, a copy of a subset of the vectors that
BoringSSL carries in the Chromium checkout).

JWKs follow net/device_bound_sessions/jwk_utils.cc: {"kty": "EC", "crv": "P-256",
"x", "y"} with 32-byte coordinates, or {"kty": "RSA", "n", "e"}, all base64url
without padding.
"""

from __future__ import annotations

import base64
import binascii
import hashlib
import json
import secrets
from dataclasses import dataclass

# --- base64url --------------------------------------------------------------

_B64URL_CHARS = set(b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")


class JwsError(ValueError):
    """A token, key or signature that cannot be used."""


def b64url_encode(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode("ascii")


def b64url_decode(text: str) -> bytes:
    """Decodes base64url without padding, as Chromium writes it
    (base::Base64UrlEncodePolicy::OMIT_PADDING). Anything else is refused."""
    raw = text.encode("ascii", "strict") if isinstance(text, str) else bytes(text)
    if not set(raw) <= _B64URL_CHARS or len(raw) % 4 == 1:
        raise JwsError("not base64url without padding")
    try:
        return base64.urlsafe_b64decode(raw + b"=" * (-len(raw) % 4))
    except (binascii.Error, ValueError) as error:
        raise JwsError(f"not base64url: {error}") from None


# --- P-256 (ES256) ------------------------------------------------------------
# Curve parameters from SEC 2 v2, section 2.4.2 (secp256r1 = NIST P-256).

P = 0xFFFFFFFF00000001000000000000000000000000FFFFFFFFFFFFFFFFFFFFFFFF
A = P - 3
B = 0x5AC635D8AA3A93E7B3EBBD55769886BC651D06B0CC53B0F63BCE3C3E27D2604B
N = 0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551
G = (0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296,
     0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5)

# Points are (x, y) in affine coordinates; None is the point at infinity.


def on_curve(point) -> bool:
    if point is None:
        return False
    x, y = point
    if not (0 <= x < P and 0 <= y < P):
        return False
    return (y * y - (x * x * x + A * x + B)) % P == 0


def _add(p1, p2):
    if p1 is None:
        return p2
    if p2 is None:
        return p1
    x1, y1 = p1
    x2, y2 = p2
    if x1 == x2:
        if (y1 + y2) % P == 0:
            return None
        slope = (3 * x1 * x1 + A) * pow(2 * y1, -1, P) % P
    else:
        slope = (y2 - y1) * pow(x2 - x1, -1, P) % P
    x3 = (slope * slope - x1 - x2) % P
    return x3, (slope * (x1 - x3) - y1) % P


def _mul(k: int, point):
    result = None
    addend = point
    while k:
        if k & 1:
            result = _add(result, addend)
        addend = _add(addend, addend)
        k >>= 1
    return result


def _mul_add(k1: int, p1, k2: int, p2):
    """k1*p1 + k2*p2 in one pass (Shamir's trick)."""
    both = _add(p1, p2)
    result = None
    for bit in range(max(k1.bit_length(), k2.bit_length()) - 1, -1, -1):
        result = _add(result, result)
        b1, b2 = (k1 >> bit) & 1, (k2 >> bit) & 1
        if b1 and b2:
            result = _add(result, both)
        elif b1:
            result = _add(result, p1)
        elif b2:
            result = _add(result, p2)
    return result


def _digest_int(message: bytes) -> int:
    # SHA-256 output and N are both 256 bits, so no truncation is needed.
    return int.from_bytes(hashlib.sha256(message).digest(), "big")


def es256_verify(public: tuple[int, int], message: bytes, signature: bytes) -> bool:
    """True when signature (raw r || s, 64 bytes) is a valid ECDSA P-256
    SHA-256 signature of message under the public point."""
    if len(signature) != 64 or not on_curve(public):
        return False
    r = int.from_bytes(signature[:32], "big")
    s = int.from_bytes(signature[32:], "big")
    if not (1 <= r < N and 1 <= s < N):
        return False
    w = pow(s, -1, N)
    point = _mul_add(_digest_int(message) * w % N, G, r * w % N, public)
    if point is None:
        return False
    return point[0] % N == r


def es256_generate() -> tuple[int, tuple[int, int]]:
    """A test key pair: (private scalar, public point)."""
    d = secrets.randbelow(N - 1) + 1
    return d, _mul(d, G)


def es256_sign(private: int, message: bytes) -> bytes:
    """Raw r || s. Test use only (not constant-time)."""
    z = _digest_int(message)
    while True:
        k = secrets.randbelow(N - 1) + 1
        r = _mul(k, G)[0] % N
        if r == 0:
            continue
        s = pow(k, -1, N) * (z + r * private) % N
        if s:
            return r.to_bytes(32, "big") + s.to_bytes(32, "big")


def es256_public_jwk(public: tuple[int, int]) -> dict:
    x, y = public
    return {"kty": "EC", "crv": "P-256",
            "x": b64url_encode(x.to_bytes(32, "big")),
            "y": b64url_encode(y.to_bytes(32, "big"))}


# --- RSA (RS256) --------------------------------------------------------------

# DER DigestInfo prefix for SHA-256, RFC 8017 section 9.2, note 1.
_SHA256_DIGEST_INFO = bytes.fromhex("3031300d060960864801650304020105000420")
MIN_RSA_BITS = 2048


def _pkcs1_v15_encode(message: bytes, length: int) -> bytes:
    digest_info = _SHA256_DIGEST_INFO + hashlib.sha256(message).digest()
    padding = length - len(digest_info) - 3
    if padding < 8:
        raise JwsError("RSA modulus too short")
    return b"\x00\x01" + b"\xff" * padding + b"\x00" + digest_info


def rs256_verify(n: int, e: int, message: bytes, signature: bytes) -> bool:
    """True when signature is a valid RSASSA-PKCS1-v1_5 SHA-256 signature."""
    length = (n.bit_length() + 7) // 8
    if len(signature) != length or e < 3 or e % 2 == 0:
        return False
    s = int.from_bytes(signature, "big")
    if s >= n:
        return False
    try:
        expected = _pkcs1_v15_encode(message, length)
    except JwsError:
        return False
    return secrets.compare_digest(pow(s, e, n).to_bytes(length, "big"), expected)


def _probable_prime(candidate: int, rounds: int = 40) -> bool:
    if candidate < 2:
        return False
    for small in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if candidate % small == 0:
            return candidate == small
    d, r = candidate - 1, 0
    while d % 2 == 0:
        d, r = d // 2, r + 1
    for _ in range(rounds):
        x = pow(secrets.randbelow(candidate - 3) + 2, d, candidate)
        if x in (1, candidate - 1):
            continue
        for _ in range(r - 1):
            x = x * x % candidate
            if x == candidate - 1:
                break
        else:
            return False
    return True


def rsa_generate(bits: int = MIN_RSA_BITS) -> tuple[int, int, int]:
    """A test RSA key (n, e, d). Test use only."""
    e = 65537
    while True:
        primes = []
        while len(primes) < 2:
            candidate = secrets.randbits(bits // 2) | (3 << (bits // 2 - 2)) | 1
            if candidate % e != 1 and _probable_prime(candidate):
                primes.append(candidate)
        p, q = primes
        n = p * q
        if p != q and n.bit_length() == bits:
            return n, e, pow(e, -1, (p - 1) * (q - 1))


def rs256_sign(n: int, d: int, message: bytes) -> bytes:
    length = (n.bit_length() + 7) // 8
    encoded = int.from_bytes(_pkcs1_v15_encode(message, length), "big")
    return pow(encoded, d, n).to_bytes(length, "big")


def rsa_public_jwk(n: int, e: int) -> dict:
    def raw(value: int) -> bytes:
        return value.to_bytes((value.bit_length() + 7) // 8, "big")
    return {"kty": "RSA", "n": b64url_encode(raw(n)), "e": b64url_encode(raw(e))}


# --- Keys from JWKs -------------------------------------------------------------

@dataclass(frozen=True)
class PublicKey:
    alg: str                  # "ES256" or "RS256"
    jwk: dict                 # only the members that define the key
    ec_point: tuple[int, int] | None = None
    rsa: tuple[int, int] | None = None   # (n, e)

    def verify(self, message: bytes, signature: bytes) -> bool:
        if self.alg == "ES256":
            return es256_verify(self.ec_point, message, signature)
        return rs256_verify(self.rsa[0], self.rsa[1], message, signature)

    def thumbprint(self) -> str:
        """RFC 7638 JWK thumbprint, as CreateJwkThumbprint in
        net/device_bound_sessions/jwk_utils.cc computes it."""
        canonical = json.dumps(self.jwk, sort_keys=True, separators=(",", ":"))
        return b64url_encode(hashlib.sha256(canonical.encode()).digest())


def public_key_from_jwk(jwk: object, alg: str) -> PublicKey:
    """The public key in a registration token's "jwk" header, for alg."""
    if not isinstance(jwk, dict):
        raise JwsError("jwk is not an object")
    if alg == "ES256":
        if jwk.get("kty") != "EC" or jwk.get("crv") != "P-256":
            raise JwsError("ES256 needs an EC P-256 jwk")
        x_raw, y_raw = b64url_decode(str(jwk.get("x", ""))), b64url_decode(str(jwk.get("y", "")))
        if len(x_raw) != 32 or len(y_raw) != 32:
            raise JwsError("EC coordinates must be 32 bytes")
        point = (int.from_bytes(x_raw, "big"), int.from_bytes(y_raw, "big"))
        if not on_curve(point):
            raise JwsError("EC point is not on P-256")
        return PublicKey("ES256", {k: jwk[k] for k in ("crv", "kty", "x", "y")},
                         ec_point=point)
    if alg == "RS256":
        if jwk.get("kty") != "RSA":
            raise JwsError("RS256 needs an RSA jwk")
        n = int.from_bytes(b64url_decode(str(jwk.get("n", ""))), "big")
        e = int.from_bytes(b64url_decode(str(jwk.get("e", ""))), "big")
        if n.bit_length() < MIN_RSA_BITS:
            raise JwsError(f"RSA modulus shorter than {MIN_RSA_BITS} bits")
        if e < 3 or e % 2 == 0:
            raise JwsError("bad RSA exponent")
        return PublicKey("RS256", {k: jwk[k] for k in ("e", "kty", "n")}, rsa=(n, e))
    raise JwsError(f"unsupported alg {alg!r}")


# --- JWS compact serialization ----------------------------------------------------

@dataclass(frozen=True)
class Jws:
    header: dict
    payload: dict
    signing_input: bytes
    signature: bytes


def decode_jws(token: str) -> Jws:
    """Splits and decodes a compact JWS. Does not verify the signature."""
    parts = token.strip().split(".")
    if len(parts) != 3 or not all(parts[:2]):
        raise JwsError("not a compact JWS")
    try:
        header = json.loads(b64url_decode(parts[0]))
        payload = json.loads(b64url_decode(parts[1]))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise JwsError(f"header or payload is not JSON: {error}") from None
    if not isinstance(header, dict) or not isinstance(payload, dict):
        raise JwsError("header and payload must be JSON objects")
    return Jws(header, payload, f"{parts[0]}.{parts[1]}".encode("ascii"),
               b64url_decode(parts[2]))


def encode_jws(header: dict, payload: dict, sign) -> str:
    """sign(signing_input: bytes) -> signature bytes."""
    signing_input = (b64url_encode(json.dumps(header, separators=(",", ":")).encode()) + "." +
                     b64url_encode(json.dumps(payload, separators=(",", ":")).encode()))
    return signing_input + "." + b64url_encode(sign(signing_input.encode("ascii")))
