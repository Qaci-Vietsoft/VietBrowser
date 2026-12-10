"""A minimal protocol-buffer codec for the Safe Browsing v4 messages.

Only what the v4 client and server exchange is implemented: varints,
length-delimited fields and packed or unpacked repeated varints. Field numbers
follow Chromium's components/safe_browsing/core/browser/db/safebrowsing.proto.
tests/test_proto.py checks the encoding against the protobuf library when it
is installed.
"""
from __future__ import annotations

from dataclasses import dataclass, field

VARINT, FIXED64, LENGTH, FIXED32 = 0, 1, 2, 5

# Enums of safebrowsing.proto.
THREAT_TYPES = {
    "MALWARE_THREAT": 1, "SOCIAL_ENGINEERING_PUBLIC": 2, "UNWANTED_SOFTWARE": 3,
    "POTENTIALLY_HARMFUL_APPLICATION": 4, "SOCIAL_ENGINEERING": 5, "API_ABUSE": 6,
    "MALICIOUS_BINARY": 7, "CSD_ALLOWLIST": 8, "CSD_DOWNLOAD_ALLOWLIST": 9,
    "CLIENT_INCIDENT": 10, "SUBRESOURCE_FILTER": 13, "SUSPICIOUS": 14,
    "BILLING": 15, "HIGH_CONFIDENCE_ALLOWLIST": 16,
}
PLATFORM_TYPES = {
    "WINDOWS_PLATFORM": 1, "LINUX_PLATFORM": 2, "ANDROID_PLATFORM": 3,
    "OSX_PLATFORM": 4, "IOS_PLATFORM": 5, "ANY_PLATFORM": 6,
    "ALL_PLATFORMS": 7, "CHROME_PLATFORM": 8,
}
ENTRY_TYPES = {"URL": 1, "EXECUTABLE": 2, "IP_RANGE": 3, "CHROME_EXTENSION": 4,
               "FILENAME": 5, "CERT": 6}
PARTIAL_UPDATE, FULL_UPDATE = 1, 2
RAW = 1


class DecodeError(ValueError):
    pass


def encode_varint(value: int) -> bytes:
    if value < 0:
        value += 1 << 64
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if value:
            out.append(byte | 0x80)
        else:
            out.append(byte)
            return bytes(out)


def decode_varint(data: bytes, pos: int) -> tuple[int, int]:
    result = shift = 0
    while True:
        if pos >= len(data) or shift > 63:
            raise DecodeError("truncated varint")
        byte = data[pos]
        pos += 1
        result |= (byte & 0x7F) << shift
        if not byte & 0x80:
            return result, pos
        shift += 7


def fields(data: bytes):
    """Yields (field_number, wire_type, value) for each field of a message."""
    pos = 0
    while pos < len(data):
        key, pos = decode_varint(data, pos)
        number, wire = key >> 3, key & 7
        if wire == VARINT:
            value, pos = decode_varint(data, pos)
        elif wire == LENGTH:
            size, pos = decode_varint(data, pos)
            if pos + size > len(data):
                raise DecodeError("truncated field")
            value, pos = data[pos:pos + size], pos + size
        elif wire == FIXED64:
            value, pos = data[pos:pos + 8], pos + 8
        elif wire == FIXED32:
            value, pos = data[pos:pos + 4], pos + 4
        else:
            raise DecodeError(f"unsupported wire type {wire}")
        yield number, wire, value


def repeated_varints(wire: int, value) -> list[int]:
    """A repeated enum or integer field, packed or not."""
    if wire == VARINT:
        return [value]
    out, pos = [], 0
    while pos < len(value):
        item, pos = decode_varint(value, pos)
        out.append(item)
    return out


class Writer:
    def __init__(self) -> None:
        self.buf = bytearray()

    def varint(self, number: int, value: int) -> "Writer":
        self.buf += encode_varint(number << 3 | VARINT) + encode_varint(value)
        return self

    def bytes(self, number: int, value: bytes) -> "Writer":
        self.buf += encode_varint(number << 3 | LENGTH) + encode_varint(len(value)) + value
        return self

    def message(self, number: int, writer: "Writer") -> "Writer":
        return self.bytes(number, bytes(writer.buf))

    def done(self) -> bytes:
        return bytes(self.buf)


def duration(seconds: int) -> Writer:
    return Writer().varint(1, seconds)


# --- Requests ---------------------------------------------------------------

@dataclass
class ListRequest:
    threat_type: int = 0
    platform_type: int = 0
    threat_entry_type: int = 0
    state: bytes = b""
    supported_compressions: list[int] = field(default_factory=list)

    @property
    def key(self) -> tuple[int, int, int]:
        return self.threat_type, self.platform_type, self.threat_entry_type


@dataclass
class UpdateRequest:
    client_id: str = ""
    client_version: str = ""
    lists: list[ListRequest] = field(default_factory=list)


@dataclass
class FullHashRequest:
    client_id: str = ""
    client_version: str = ""
    client_states: list[bytes] = field(default_factory=list)
    threat_types: list[int] = field(default_factory=list)
    platform_types: list[int] = field(default_factory=list)
    threat_entry_types: list[int] = field(default_factory=list)
    prefixes: list[bytes] = field(default_factory=list)
    urls: list[str] = field(default_factory=list)  # never sent by Chromium


def _client(data: bytes) -> tuple[str, str]:
    client_id = version = ""
    for number, wire, value in fields(data):
        if number == 1 and wire == LENGTH:
            client_id = value.decode("utf-8", "replace")
        elif number == 2 and wire == LENGTH:
            version = value.decode("utf-8", "replace")
    return client_id, version


def parse_update_request(data: bytes) -> UpdateRequest:
    request = UpdateRequest()
    for number, wire, value in fields(data):
        if number == 1 and wire == LENGTH:
            request.client_id, request.client_version = _client(value)
        elif number == 3 and wire == LENGTH:
            item = ListRequest()
            for n, w, v in fields(value):
                if n == 1:
                    item.threat_type = v
                elif n == 2:
                    item.platform_type = v
                elif n == 5:
                    item.threat_entry_type = v
                elif n == 3 and w == LENGTH:
                    item.state = v
                elif n == 4 and w == LENGTH:
                    for cn, cw, cv in fields(v):
                        if cn == 4:
                            item.supported_compressions += repeated_varints(cw, cv)
            request.lists.append(item)
    return request


def parse_full_hash_request(data: bytes) -> FullHashRequest:
    request = FullHashRequest()
    for number, wire, value in fields(data):
        if number == 1 and wire == LENGTH:
            request.client_id, request.client_version = _client(value)
        elif number == 2 and wire == LENGTH:
            request.client_states.append(value)
        elif number == 3 and wire == LENGTH:
            for n, w, v in fields(value):
                if n == 1:
                    request.threat_types += repeated_varints(w, v)
                elif n == 2:
                    request.platform_types += repeated_varints(w, v)
                elif n == 4:
                    request.threat_entry_types += repeated_varints(w, v)
                elif n == 3 and w == LENGTH:
                    for en, ew, ev in fields(v):
                        if en == 1 and ew == LENGTH:
                            request.prefixes.append(ev)
                        elif en == 2 and ew == LENGTH:
                            request.urls.append(ev.decode("utf-8", "replace"))
    return request


# --- Responses ----------------------------------------------------------------

@dataclass
class ListResponse:
    threat_type: int
    platform_type: int
    threat_entry_type: int
    response_type: int
    new_state: bytes
    checksum: bytes
    additions: bytes = b""          # concatenated prefixes, all prefix_size long
    prefix_size: int = 4
    removal_indices: list[int] = field(default_factory=list)


def update_response(lists: list[ListResponse], minimum_wait_seconds: int) -> bytes:
    writer = Writer()
    for item in lists:
        entry = (Writer().varint(1, item.threat_type).varint(2, item.threat_entry_type)
                 .varint(3, item.platform_type).varint(4, item.response_type))
        if item.additions:
            raw = Writer().varint(1, item.prefix_size).bytes(2, item.additions)
            entry.message(5, Writer().varint(1, RAW).message(2, raw))
        if item.removal_indices:
            indices = Writer()
            for index in item.removal_indices:
                indices.varint(1, index)
            entry.message(6, Writer().varint(1, RAW).message(3, indices))
        entry.bytes(7, item.new_state)
        entry.message(8, Writer().bytes(1, item.checksum))
        writer.message(1, entry)
    writer.message(2, duration(minimum_wait_seconds))
    return writer.done()


@dataclass
class Match:
    threat_type: int
    platform_type: int
    threat_entry_type: int
    full_hash: bytes
    cache_seconds: int = 300


def full_hash_response(matches: list[Match], minimum_wait_seconds: int,
                       negative_cache_seconds: int) -> bytes:
    writer = Writer()
    for match in matches:
        writer.message(1, Writer().varint(1, match.threat_type)
                       .varint(2, match.platform_type)
                       .message(3, Writer().bytes(1, match.full_hash))
                       .message(5, duration(match.cache_seconds))
                       .varint(6, match.threat_entry_type))
    if minimum_wait_seconds:
        writer.message(2, duration(minimum_wait_seconds))
    writer.message(3, duration(negative_cache_seconds))
    return writer.done()
