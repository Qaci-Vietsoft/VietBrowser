"""Unit tests of the model gateway (add-ai-page-summary, task 1.1).

Run: python3 -m unittest discover -s services/ai-gateway/tests
These tests use the fake model or a stub provider: they make no network call
beyond 127.0.0.1 and need no package outside the standard library.
"""
from __future__ import annotations

import http.client
import io
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from contextlib import redirect_stderr
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from vbai import config, server  # noqa: E402
from vbai.fake import FakeModel, sentences  # noqa: E402
from vbai.summary import Point, ProviderError, Summary  # noqa: E402

TEST_KEY = "sk-ant-test-0000"
PRIVATE_TEXT = "Nguyễn Văn A, số điện thoại 0901234567."
PRIVATE_TITLE = "Hồ sơ khách hàng bí mật"


def write_env(directory: Path, text: str, mode: int = 0o600) -> Path:
    path = directory / "ai.env"
    path.write_text(text, encoding="utf-8")
    path.chmod(mode)
    return path


class StubProvider:
    """A provider that counts calls and returns or raises what it is given."""
    display_name = "Stub provider"
    model = "stub-model"

    def __init__(self, result=None) -> None:
        self.calls = 0
        self.result = result

    def summarize(self, title, text, language, max_output_tokens):
        self.calls += 1
        if isinstance(self.result, BaseException):
            raise self.result
        return self.result or Summary(
            points=(Point("Ý chính", ("Câu một.",)),), model=self.model,
            input_tokens=11, output_tokens=7)


class GatewayCase(unittest.TestCase):
    """Starts a gateway on 127.0.0.1 and captures its log."""

    def start(self, provider=None, settings=None, test_mode=False) -> server.Service:
        service = server.Service(provider=provider or FakeModel(),
                                 settings=settings or config.Settings(),
                                 test_mode=test_mode)
        self.log = io.StringIO()
        stderr = redirect_stderr(self.log)
        stderr.__enter__()
        self.addCleanup(stderr.__exit__, None, None, None)
        self.httpd, _ = server.serve_in_thread(service)
        self.addCleanup(self.httpd.server_close)
        self.addCleanup(self.httpd.shutdown)
        return service

    def call(self, method: str, path: str, body=None, raw: bytes | None = None,
             headers: dict | None = None):
        connection = http.client.HTTPConnection("127.0.0.1", self.httpd.server_port, timeout=10)
        self.addCleanup(connection.close)
        data = raw if raw is not None else (
            json.dumps(body, ensure_ascii=False).encode() if body is not None else None)
        all_headers = {"Content-Type": "application/json"}
        all_headers.update(headers or {})
        connection.request(method, path, body=data, headers=all_headers)
        response = connection.getresponse()
        payload = response.read()
        return response.status, (json.loads(payload) if payload else None), response

    def summary_body(self, text="Câu một. Câu hai.", title="Tiêu đề", **extra):
        body = {"title": title, "text": text, "language": "vi", "truncated": False}
        body.update(extra)
        return body


# --- Settings and the key file ---------------------------------------------------


class KeyFileTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = Path(tempfile.mkdtemp())
        self.addCleanup(lambda: [p.unlink() for p in self.dir.iterdir()] and None)

    def test_parse_names_values_quotes_and_comments(self) -> None:
        values = config.parse_env(
            "# comment\n\nANTHROPIC_API_KEY='sk-ant-x'\nexport ANTHROPIC_MODEL=\"claude-haiku-5-5\"\n"
            "VB_AI_MAX_TEXT_CHARS = 1000\n")
        self.assertEqual(values, {"ANTHROPIC_API_KEY": "sk-ant-x",
                                  "ANTHROPIC_MODEL": "claude-haiku-5-5",
                                  "VB_AI_MAX_TEXT_CHARS": "1000"})

    def test_bad_line_error_names_the_line_number_not_its_text(self) -> None:
        with self.assertRaises(config.ConfigError) as caught:
            config.parse_env(f"ANTHROPIC_MODEL=claude-opus-5-5\n{TEST_KEY}\n")
        self.assertIn("line 2", str(caught.exception))
        self.assertNotIn(TEST_KEY, str(caught.exception))

    def test_defaults(self) -> None:
        settings = config.load_settings(write_env(self.dir, f"ANTHROPIC_API_KEY={TEST_KEY}\n"))
        self.assertEqual(settings.model, "claude-opus-5-5")
        self.assertEqual((settings.max_text_chars, settings.max_requests_per_hour,
                          settings.max_output_tokens), (40000, 60, 8000))
        self.assertTrue(settings.has_key)

    def test_no_file_means_defaults_without_a_key(self) -> None:
        settings = config.load_settings(None)
        self.assertFalse(settings.has_key)
        self.assertEqual(settings.model, "claude-opus-5-5")

    def test_unknown_setting_and_bad_values(self) -> None:
        for text in ("OPENAI_API_KEY=x\n", "ANTHROPIC_MODEL=gpt-5\n",
                     "VB_AI_MAX_TEXT_CHARS=lots\n", "VB_AI_MAX_REQUESTS_PER_HOUR=0\n"):
            with self.subTest(text=text), self.assertRaises(config.ConfigError):
                config.load_settings(write_env(self.dir, text))

    def test_settings_repr_hides_the_key(self) -> None:
        settings = config.load_settings(write_env(self.dir, f"ANTHROPIC_API_KEY={TEST_KEY}\n"))
        self.assertNotIn(TEST_KEY, repr(settings))
        self.assertNotIn(TEST_KEY, str(settings))
        self.assertIn("<set>", repr(settings))

    # covers: model-gateway/provider-key-held-by-the-gateway-only#key-file-readable-by-others
    def test_key_file_readable_by_others(self) -> None:
        for mode in (0o644, 0o640, 0o604, 0o660):
            with self.subTest(mode=oct(mode)):
                path = write_env(self.dir, f"ANTHROPIC_API_KEY={TEST_KEY}\n", mode)
                with self.assertRaises(config.ConfigError) as caught:
                    config.load_settings(path)
                message = str(caught.exception)
                self.assertIn(str(path), message)
                self.assertIn(f"chmod 600 {path}", message)
                self.assertNotIn(TEST_KEY, message)

    # covers: model-gateway/provider-key-held-by-the-gateway-only#key-file-readable-by-others
    def test_gateway_refuses_to_start_with_a_readable_key_file(self) -> None:
        path = write_env(self.dir, f"ANTHROPIC_API_KEY={TEST_KEY}\n", 0o644)
        run = subprocess.run([sys.executable, "-m", "vbai.server", "--env-file", str(path),
                              "--port", "0"], cwd=ROOT, capture_output=True, text=True,
                             timeout=60)
        self.assertEqual(run.returncode, 2)
        self.assertIn(f"chmod 600 {path}", run.stderr)
        self.assertNotIn(TEST_KEY, run.stderr + run.stdout)

    def test_missing_explicit_file(self) -> None:
        with self.assertRaises(config.ConfigError):
            config.load_settings(self.dir / "absent.env")


# --- Endpoints ----------------------------------------------------------------------


class EndpointTest(GatewayCase):
    def test_info_names_the_provider(self) -> None:
        self.start(provider=StubProvider(), settings=config.Settings(max_text_chars=1234))
        status, body, _ = self.call("GET", "/v1/info")
        self.assertEqual((status, body), (200, {"provider": "Stub provider",
                                                "max_text_chars": 1234}))

    def test_summary(self) -> None:
        self.start()
        status, body, _ = self.call("POST", "/v1/summary",
                                    self.summary_body("Hà Nội có mưa lớn. Trời lạnh!"))
        self.assertEqual(status, 200)
        self.assertEqual(body["model"], "fake")
        self.assertEqual([p["sources"] for p in body["points"]],
                         [["Hà Nội có mưa lớn."], ["Trời lạnh!"]])
        self.assertEqual(set(body["usage"]), {"input_tokens", "output_tokens"})

    def test_rejects_fields_the_browser_must_not_send(self) -> None:
        provider = StubProvider()
        self.start(provider=provider)
        for extra in ({"url": "http://tin-tuc.test/a"}, {"cookies": "a=b"}):
            with self.subTest(extra=extra):
                status, body, _ = self.call("POST", "/v1/summary", self.summary_body(**extra))
                self.assertEqual((status, body), (400, {"error": "bad_request"}))
        for bad in ({"text": ""}, {"language": "en"}, {"truncated": "no"}, {"title": 5}):
            with self.subTest(bad=bad):
                status, body, _ = self.call("POST", "/v1/summary", self.summary_body(**bad))
                self.assertEqual(status, 400)
        status, _, _ = self.call("POST", "/v1/summary", raw=b"not json")
        self.assertEqual(status, 400)
        self.assertEqual(provider.calls, 0)

    def test_unknown_paths(self) -> None:
        self.start()
        self.assertEqual(self.call("GET", "/test/requests")[0], 404)  # not in test mode
        self.assertEqual(self.call("POST", "/v1/other", {})[0], 404)

    # covers: model-gateway/provider-key-held-by-the-gateway-only#errors-do-not-reveal-the-key
    def test_errors_do_not_reveal_the_key(self) -> None:
        for error, code in ((ProviderError("provider_auth", f"invalid x-api-key {TEST_KEY}"),
                             "provider_auth"),
                            (RuntimeError(f"unexpected {TEST_KEY}"), "provider_unavailable")):
            with self.subTest(code=code):
                self.start(provider=StubProvider(error))
                status, body, _ = self.call("POST", "/v1/summary", self.summary_body())
                self.assertEqual((status, body), (502, {"error": code}))
                self.assertNotIn(TEST_KEY, self.log.getvalue())

    def test_provider_refusal_and_no_summary(self) -> None:
        for code in ("provider_refused", "no_summary"):
            with self.subTest(code=code):
                self.start(provider=StubProvider(ProviderError(code)))
                status, body, _ = self.call("POST", "/v1/summary", self.summary_body())
                self.assertEqual((status, body), (422, {"error": code}))


class LimitTest(GatewayCase):
    # covers: model-gateway/limits-on-size-and-use#hourly-limit
    def test_hourly_limit(self) -> None:
        provider = StubProvider()
        service = self.start(provider=provider,
                             settings=config.Settings(max_requests_per_hour=3))
        for _ in range(3):
            self.assertEqual(self.call("POST", "/v1/summary", self.summary_body())[0], 200)
        status, body, response = self.call("POST", "/v1/summary", self.summary_body())
        self.assertEqual(status, 429)
        self.assertEqual(body["error"], "rate_limited")
        self.assertTrue(1 <= body["retry_after_seconds"] <= 3600)
        self.assertEqual(response.getheader("Retry-After"), str(body["retry_after_seconds"]))
        self.assertEqual(provider.calls, 3)
        self.assertIn("error=rate_limited", self.log.getvalue())
        del service

    def test_window_slides(self) -> None:
        clock = [1000.0]
        limit = server.HourlyLimit(2, clock=lambda: clock[0])
        self.assertEqual((limit.take(), limit.take()), (0, 0))
        clock[0] += 1800
        self.assertEqual(limit.take(), 1800)
        clock[0] += 1800
        self.assertEqual(limit.take(), 0)

    # covers: model-gateway/limits-on-size-and-use#text-over-the-limit
    def test_text_over_the_limit(self) -> None:
        provider = StubProvider()
        self.start(provider=provider, settings=config.Settings(max_text_chars=100))
        status, body, _ = self.call("POST", "/v1/summary", self.summary_body("a" * 101))
        self.assertEqual((status, body), (413, {"error": "too_large"}))
        self.assertEqual(self.call("POST", "/v1/summary", self.summary_body("a" * 100))[0], 200)
        self.assertEqual(provider.calls, 1)

    def test_body_over_the_limit_is_not_read(self) -> None:
        provider = StubProvider()
        service = self.start(provider=provider, settings=config.Settings(max_text_chars=10))
        big = json.dumps(self.summary_body("x" * (service.max_body_bytes() + 1))).encode()
        status, body, response = self.call("POST", "/v1/summary", raw=big)
        self.assertEqual((status, body), (413, {"error": "too_large"}))
        self.assertEqual(response.getheader("Connection"), "close")
        self.assertEqual(provider.calls, 0)


class LoggingTest(GatewayCase):
    # covers: model-gateway/nothing-identifying-is-logged#log-after-a-summary
    def test_log_after_a_summary(self) -> None:
        self.start()
        status, _, _ = self.call(
            "POST", "/v1/summary",
            self.summary_body(PRIVATE_TEXT, PRIVATE_TITLE),
            headers={"X-Forwarded-For": "203.0.113.7"})
        self.assertEqual(status, 200)
        log = self.log.getvalue()
        for secret in ("Nguyễn Văn A", "0901234567", PRIVATE_TITLE, "127.0.0.1",
                       "203.0.113.7", "Ý 1"):
            self.assertNotIn(secret, log)
        line = [entry for entry in log.splitlines() if " summary " in entry][-1]
        for field in ("POST summary 200", "in=", "out=", "model=fake", "input_tokens=",
                      "output_tokens=", "ms="):
            self.assertIn(field, line)

    def test_each_request_on_a_kept_connection_logs_its_own_size(self) -> None:
        # The browser keeps its connection open: a summary then an info request
        # arrive on the same handler.
        self.start()
        connection = http.client.HTTPConnection("127.0.0.1", self.httpd.server_port, timeout=10)
        self.addCleanup(connection.close)
        connection.request("POST", "/v1/summary",
                           body=json.dumps(self.summary_body()).encode(),
                           headers={"Content-Type": "application/json"})
        connection.getresponse().read()
        connection.request("GET", "/v1/info")
        connection.getresponse().read()
        info = [entry for entry in self.log.getvalue().splitlines() if " info " in entry]
        self.assertEqual(len(info), 1)
        self.assertIn(" in=0 ", info[0])

    def test_errors_and_bad_requests_log_no_text(self) -> None:
        self.start(provider=StubProvider(RuntimeError(PRIVATE_TEXT)))
        self.call("POST", "/v1/summary", self.summary_body(PRIVATE_TEXT, PRIVATE_TITLE))
        self.call("POST", "/v1/summary", raw=PRIVATE_TEXT.encode())
        log = self.log.getvalue()
        self.assertNotIn("0901234567", log)
        self.assertNotIn(PRIVATE_TITLE, log)
        self.assertIn("RuntimeError", log)


class TestModeTest(GatewayCase):
    def setUp(self) -> None:
        self.dir = Path(tempfile.mkdtemp())

    # covers: model-gateway/nothing-identifying-is-logged#test-mode-with-a-real-provider
    def test_test_mode_with_a_real_provider(self) -> None:
        path = write_env(self.dir, f"ANTHROPIC_API_KEY={TEST_KEY}\n")
        with self.assertRaises(config.ConfigError) as caught:
            server.build_service(path, test_mode=True, environ={})
        self.assertIn("fake model", str(caught.exception))
        self.assertNotIn(TEST_KEY, str(caught.exception))
        with self.assertRaises(config.ConfigError):
            server.build_service(None, test_mode=True, environ={"ANTHROPIC_API_KEY": TEST_KEY})
        run = subprocess.run([sys.executable, "-m", "vbai.server", "--test-mode",
                              "--env-file", str(path), "--port", "0"], cwd=ROOT,
                             capture_output=True, text=True, timeout=60)
        self.assertEqual(run.returncode, 2)
        self.assertIn("fake model", run.stderr)

    def test_test_mode_ignores_the_default_key_file(self) -> None:
        service = server.build_service(None, test_mode=True, environ={})
        self.assertIsInstance(service.provider, FakeModel)
        self.assertFalse(service.settings.has_key)

    def test_request_log_without_addresses(self) -> None:
        self.start(test_mode=True)
        self.call("GET", "/v1/info")
        self.call("POST", "/v1/summary", self.summary_body(),
                  headers={"X-Forwarded-For": "203.0.113.7", "Cookie": "a=b"})
        status, requests, _ = self.call("GET", "/test/requests")
        self.assertEqual(status, 200)
        self.assertEqual([r["path"] for r in requests], ["/v1/info", "/v1/summary"])
        summary = requests[1]
        self.assertEqual(summary["body"], self.summary_body())
        self.assertEqual(summary["headers"]["X-Forwarded-For"], "[removed]")
        self.assertEqual(summary["headers"]["Cookie"], "a=b")  # tests check what was sent
        self.assertNotIn("127.0.0.1", json.dumps(requests).replace("127.0.0.1:", ""))
        self.assertEqual(self.call("POST", "/test/reset", {})[0], 200)
        self.assertEqual(self.call("GET", "/test/requests")[1], [])


class ListenTest(unittest.TestCase):
    # covers: model-gateway/local-by-default-in-development#default-listening-address
    def test_default_listening_address(self) -> None:
        process = subprocess.Popen([sys.executable, "-m", "vbai.server", "--test-mode",
                                    "--port", "0"], cwd=ROOT, stderr=subprocess.PIPE,
                                   text=True, env=dict(os.environ, ANTHROPIC_API_KEY=""))
        try:
            line = process.stderr.readline()
        finally:
            process.terminate()
            process.wait(timeout=10)
            process.stderr.close()
        self.assertIn("vbai listening on 127.0.0.1:", line)
        self.assertIn("TEST MODE", line)

    def test_make_server_binds_loopback(self) -> None:
        httpd = server.make_server(server.Service(FakeModel(), config.Settings()))
        self.addCleanup(httpd.server_close)
        self.assertEqual(httpd.server_address[0], "127.0.0.1")


class FakeModelTest(unittest.TestCase):
    def test_sources_are_exact_passages(self) -> None:
        text = "Hà Nội có mưa lớn vào chiều nay.\nGió mạnh!  Người dân nên ở nhà? Thêm"
        summary = FakeModel().summarize("t", text, "vi", 100)
        for point in summary.points:
            for source in point.sources:
                self.assertIn(source, text)
        self.assertEqual(sentences(text)[:3], ["Hà Nội có mưa lớn vào chiều nay.",
                                               "Gió mạnh!", "Người dân nên ở nhà?"])

    def test_empty_text(self) -> None:
        with self.assertRaises(ProviderError) as caught:
            FakeModel().summarize("t", "   ", "vi", 100)
        self.assertEqual(caught.exception.code, "no_summary")


if __name__ == "__main__":
    unittest.main()
