"""The gateway's settings and its private key file (design D3).

The key file holds NAME=value lines and # comments, read by this module
itself: no shell expansion, no other package. It lives outside the
repository, by default ~/.config/vietbrowser-dev/ai.env, and must be readable
by its owner only. The key is never printed: Settings hides it from repr().

  ANTHROPIC_API_KEY            the provider key; empty means the SDK's own
                               lookup (ANTHROPIC_API_KEY in the environment,
                               or an `ant auth login` profile)
  ANTHROPIC_MODEL              default claude-opus-5-5
  VB_AI_MAX_TEXT_CHARS         default 40000
  VB_AI_MAX_REQUESTS_PER_HOUR  default 60
  VB_AI_MAX_OUTPUT_TOKENS      default 8000
"""
from __future__ import annotations

import os
import re
import stat
from dataclasses import dataclass, field
from pathlib import Path

DEFAULT_ENV_FILE = Path.home() / ".config" / "vietbrowser-dev" / "ai.env"
DEFAULT_MODEL = "claude-opus-5-5"
DEFAULT_MAX_TEXT_CHARS = 40_000
DEFAULT_MAX_REQUESTS_PER_HOUR = 60
DEFAULT_MAX_OUTPUT_TOKENS = 8_000

KNOWN_NAMES = frozenset({
    "ANTHROPIC_API_KEY", "ANTHROPIC_MODEL", "VB_AI_MAX_TEXT_CHARS",
    "VB_AI_MAX_REQUESTS_PER_HOUR", "VB_AI_MAX_OUTPUT_TOKENS"})
MODEL_RE = re.compile(r"^claude-[a-z0-9][a-z0-9.-]*$")
NAME_RE = re.compile(r"^[A-Z][A-Z0-9_]*$")


class ConfigError(Exception):
    """The settings cannot be used. The message never contains the key."""


@dataclass(frozen=True)
class Settings:
    model: str = DEFAULT_MODEL
    max_text_chars: int = DEFAULT_MAX_TEXT_CHARS
    max_requests_per_hour: int = DEFAULT_MAX_REQUESTS_PER_HOUR
    max_output_tokens: int = DEFAULT_MAX_OUTPUT_TOKENS
    api_key: str = field(default="", repr=False)
    source: str = "defaults"  # where the settings came from, for the start line

    @property
    def has_key(self) -> bool:
        return bool(self.api_key)

    def __repr__(self) -> str:
        return (f"Settings(model={self.model!r}, max_text_chars={self.max_text_chars}, "
                f"max_requests_per_hour={self.max_requests_per_hour}, "
                f"max_output_tokens={self.max_output_tokens}, "
                f"api_key={'<set>' if self.api_key else '<not set>'}, source={self.source!r})")

    __str__ = __repr__


def check_private(path: Path) -> None:
    """The key file must belong to the current user and have no group or
    other permission bits (spec model-gateway, "Key file readable by others")."""
    info = path.stat()
    if hasattr(os, "getuid") and info.st_uid != os.getuid():
        raise ConfigError(f"{path} belongs to another user. Use a key file of your own.")
    if info.st_mode & (stat.S_IRWXG | stat.S_IRWXO):
        raise ConfigError(
            f"{path} can be read or changed by other users "
            f"(permissions {stat.filemode(info.st_mode)}). "
            f"Fix it with: chmod 600 {path}")


def parse_env(text: str, where: str = "key file") -> dict[str, str]:
    """NAME=value lines; blank lines and # comments are skipped. A value may
    be wrapped in single or double quotes, which are removed. Errors name the
    line number only, never the line, which may hold the key."""
    values: dict[str, str] = {}
    for number, raw in enumerate(text.splitlines(), start=1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("export "):
            line = line[len("export "):].lstrip()
        name, sep, value = line.partition("=")
        name = name.strip()
        if not sep or not NAME_RE.match(name):
            raise ConfigError(f"{where}, line {number}: expected NAME=value")
        value = value.strip()
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "'\"":
            value = value[1:-1]
        values[name] = value
    return values


def _positive_int(values: dict[str, str], name: str, default: int, where: str) -> int:
    if name not in values or values[name] == "":
        return default
    try:
        number = int(values[name])
    except ValueError:
        raise ConfigError(f"{where}: {name} must be a whole number") from None
    if number <= 0:
        raise ConfigError(f"{where}: {name} must be greater than 0")
    return number


def settings_from_values(values: dict[str, str], where: str) -> Settings:
    unknown = sorted(set(values) - KNOWN_NAMES)
    if unknown:
        raise ConfigError(f"{where}: unknown setting {', '.join(unknown)}")
    model = values.get("ANTHROPIC_MODEL") or DEFAULT_MODEL
    if not MODEL_RE.match(model):
        raise ConfigError(f"{where}: ANTHROPIC_MODEL is not a Claude model name")
    return Settings(
        model=model,
        max_text_chars=_positive_int(values, "VB_AI_MAX_TEXT_CHARS",
                                     DEFAULT_MAX_TEXT_CHARS, where),
        max_requests_per_hour=_positive_int(values, "VB_AI_MAX_REQUESTS_PER_HOUR",
                                            DEFAULT_MAX_REQUESTS_PER_HOUR, where),
        max_output_tokens=_positive_int(values, "VB_AI_MAX_OUTPUT_TOKENS",
                                        DEFAULT_MAX_OUTPUT_TOKENS, where),
        api_key=values.get("ANTHROPIC_API_KEY", ""),
        source=where)


def load_settings(env_file: Path | None) -> Settings:
    """Settings from a key file. None means the defaults, with no key: the
    provider then uses the SDK's own credential lookup. A missing file given
    explicitly is an error; the default file may be absent."""
    if env_file is None:
        return Settings()
    path = Path(env_file).expanduser()
    if not path.exists():
        raise ConfigError(f"{path} does not exist")
    check_private(path)
    try:
        text = path.read_text(encoding="utf-8")
    except UnicodeDecodeError:
        raise ConfigError(f"{path} is not UTF-8 text") from None
    return settings_from_values(parse_env(text, str(path)), str(path))


def default_env_file() -> Path | None:
    """The default key file if it exists, else None."""
    return DEFAULT_ENV_FILE if DEFAULT_ENV_FILE.exists() else None
