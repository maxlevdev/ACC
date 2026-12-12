#!/usr/bin/env python3
"""Offline integration test for ACC's real agent -> patch -> build -> rollback path."""
from __future__ import annotations

import http.server
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import threading


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: mock_agent_integration.py /path/to/acc")

    acc = str(pathlib.Path(sys.argv[1]).resolve())
    temporary = pathlib.Path(tempfile.mkdtemp(prefix="acc-mock-agent-"))
    home = temporary / "home"
    project = temporary / "project"
    (home / ".config" / "acc").mkdir(parents=True)
    project.mkdir()

    source = project / "broken.c"
    original = (
        "/* GROQ_API_KEY=gsk_abcdefghijklmnopqrstuvwxyz0123456789 */\n"
        "int main(void) { return missing_symbol; }\n"
    )
    repaired = (
        "#include <stdio.h>\n"
        "int main(void) { puts(\"ACC mock-agent repaired this file.\"); return 0; }\n"
    )
    source.write_text(original, encoding="utf-8")
    (project / "README.md").write_text(
        "A tiny C project. main should print a success message.\n", encoding="utf-8"
    )
    (project / "AGENT.md").write_text(
        "Keep the program minimal. Use standard C.\n", encoding="utf-8"
    )

    request_count = [0]

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_POST(self) -> None:  # noqa: N802
            length = int(self.headers.get("Content-Length", "0"))
            request = json.loads(self.rfile.read(length))
            request_count[0] += 1
            assert request["model"] == "openai/gpt-oss-20b"
            assert request["reasoning_effort"] == "medium"
            serialized = json.dumps(request)
            assert "gsk_abcdefghijklmnopqrstuvwxyz" not in serialized
            assert "[REDACTED" in serialized
            assert "A tiny C project" in serialized
            if request_count[0] == 1:
                assert request["response_format"]["type"] == "json_schema"
                assert request["response_format"]["json_schema"]["strict"] is True
                body = json.dumps({"error": {"message": "Failed to validate JSON. Please adjust your prompt."}}).encode("utf-8")
                self.send_response(400)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            assert request_count[0] == 2
            assert request["response_format"]["type"] == "json_object"
            assert "exactly three properties" in request["messages"][0]["content"]
            response = {
                "choices": [{
                    "message": {
                        "content": json.dumps({
                            "summary": "Fixed the undefined identifier and implemented the documented output.",
                            "patches": [{"path": "broken.c", "content": repaired}],
                            "notes": ["README and AGENT instructions were considered."],
                        })
                    }
                }],
                "model": "openai/gpt-oss-20b",
                "usage": {"prompt_tokens": 125, "completion_tokens": 44, "total_tokens": 169},
            }
            raw = json.dumps(response).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

        def log_message(self, *_args: object) -> None:
            return

    server = http.server.HTTPServer(("127.0.0.1", 0), Handler)
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    try:
        endpoint = f"http://127.0.0.1:{server.server_address[1]}/chat/completions"
        config = home / ".config" / "acc" / "config.toml"
        config.write_text(
            'compiler = "gcc"\n'
            'cpp_compiler = "g++"\n'
            'provider = "groq"\n'
            'model = "openai/gpt-oss-20b"\n'
            f'endpoint = "{endpoint}"\n'
            'max_retries = 2\n'
            'max_completion_tokens = 512\n'
            'timeout_seconds = 10\n'
            'read_project_docs = true\n'
            'analyze_functions = true\n'
            'preserve_intent = true\n'
            'backup_before_patch = true\n',
            encoding="utf-8",
        )
        env = os.environ.copy()
        env["HOME"] = str(home)
        env["GROQ_API_KEY"] = "synthetic-integration-test-key"

        result = subprocess.run(
            [acc, "-Aall", "-o", "repaired", "broken.c"],
            cwd=project,
            env=env,
            text=True,
            capture_output=True,
            timeout=45,
            check=False,
        )
        if result.returncode != 0:
            raise AssertionError(
                f"Agent repair failed ({result.returncode})\n{result.stdout}\n{result.stderr}"
            )
        assert "retried once in JSON mode" in result.stdout
        executable = subprocess.run(
            [str(project / "repaired")],
            cwd=project,
            text=True,
            capture_output=True,
            timeout=5,
            check=False,
        )
        assert executable.returncode == 0
        assert "ACC mock-agent repaired this file." in executable.stdout
        assert request_count[0] == 2, "strict output failure must trigger exactly one JSON fallback request"

        history = subprocess.run(
            [acc, "--history"], cwd=project, env=env,
            text=True, capture_output=True, timeout=5, check=False,
        )
        assert "Fixed the undefined identifier" in history.stdout
        usage = subprocess.run(
            [acc, "--show-usage"], cwd=project, env=env,
            text=True, capture_output=True, timeout=5, check=False,
        )
        assert "Requests: 1" in usage.stdout
        assert "Total tokens: 169" in usage.stdout

        rollback = subprocess.run(
            [acc, "--rollback"], cwd=project, env=env,
            text=True, capture_output=True, timeout=5, check=False,
        )
        assert rollback.returncode == 0, rollback.stderr
        assert source.read_text(encoding="utf-8") == original
        report = subprocess.run(
            [acc, "--report"], cwd=project, env=env,
            text=True, capture_output=True, timeout=5, check=False,
        )
        # The fallback is surfaced as an execution note; usage still counts one completed task.
        assert "Fixed the undefined identifier" in report.stdout
        print("ACC mock agent integration passed: strict-to-JSON fallback, redaction, context, patch, compile, run, history, rollback.")
        return 0
    finally:
        server.shutdown()
        server.server_close()
        worker.join(timeout=2)
        shutil.rmtree(temporary, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
