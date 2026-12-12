#!/usr/bin/env python3
"""Offline integration test for CMake build + compile_commands-aware agent repair."""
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
        raise SystemExit("usage: build_mode_integration.py /path/to/acc")

    acc = str(pathlib.Path(sys.argv[1]).resolve())
    temporary = pathlib.Path(tempfile.mkdtemp(prefix="acc-cmake-agent-"))
    home = temporary / "home"
    project = temporary / "project"
    (home / ".config" / "acc").mkdir(parents=True)
    project.mkdir()

    cmake_file = project / "CMakeLists.txt"
    cmake_file.write_text(
        "cmake_minimum_required(VERSION 3.20)\n"
        "project(ACCBuildModeIntegration LANGUAGES C)\n"
        "set(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n"
        "enable_testing()\n"
        "add_executable(acc_build_target main.c)\n"
        "target_compile_definitions(acc_build_target PRIVATE BUILD_MODE_INTEGRATION=1)\n"
        "add_test(NAME acc_build_target_test COMMAND acc_build_target)\n",
        encoding="utf-8",
    )
    original = "int main(void) { return acc_symbol_that_does_not_exist; }\n"
    repaired = (
        "#include <stdio.h>\n"
        "int main(void) { puts(\"ACC CMake build mode repaired the project.\"); return 0; }\n"
    )
    source = project / "main.c"
    source.write_text(original, encoding="utf-8")
    (project / "README.md").write_text(
        "The target should print a success line and exit with status zero.\n",
        encoding="utf-8",
    )
    (project / "AGENT.md").write_text(
        "Keep this C example small and use standard C library facilities.\n",
        encoding="utf-8",
    )

    configure = subprocess.run(
        ["cmake", "-S", ".", "-B", "build", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"],
        cwd=project, text=True, capture_output=True, timeout=30, check=False,
    )
    if configure.returncode != 0:
        raise AssertionError(f"CMake configure failed:\n{configure.stdout}\n{configure.stderr}")
    database = project / "build" / "compile_commands.json"
    assert database.is_file()
    database_text = database.read_text(encoding="utf-8")
    assert "BUILD_MODE_INTEGRATION" in database_text

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_POST(self) -> None:  # noqa: N802
            length = int(self.headers.get("Content-Length", "0"))
            request = json.loads(self.rfile.read(length))
            user_text = request["messages"][1]["content"]
            assert request["model"] == "openai/gpt-oss-20b"
            assert request["response_format"]["type"] == "json_schema"
            assert request["response_format"]["json_schema"]["strict"] is True
            assert request["reasoning_effort"] == "medium"
            assert "COMPILATION DATABASE" in user_text
            assert "TU main.c" in user_text
            assert "BUILD_MODE_INTEGRATION" in user_text
            response = {
                "choices": [{
                    "message": {
                        "content": json.dumps({
                            "summary": "Repaired main.c using the CMake target and compile database context.",
                            "patches": [{"path": "main.c", "content": repaired}],
                            "notes": ["The target-specific compile definition was present in the compilation database."],
                        })
                    }
                }],
                "model": "openai/gpt-oss-20b",
                "usage": {"prompt_tokens": 220, "completion_tokens": 60, "total_tokens": 280},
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
            'max_completion_tokens = 1024\n'
            'timeout_seconds = 15\n'
            'read_project_docs = true\n'
            'analyze_functions = true\n'
            'preserve_intent = true\n'
            'backup_before_patch = true\n',
            encoding="utf-8",
        )
        env = os.environ.copy()
        env["HOME"] = str(home)
        env["GROQ_API_KEY"] = "synthetic-build-mode-key"

        result = subprocess.run(
            [acc, "-Aall", "--build", "--build-system", "cmake",
             "--build-dir", "build", "--target", "acc_build_target", "--jobs", "2", "--test"],
            cwd=project, env=env, text=True, capture_output=True, timeout=60, check=False,
        )
        if result.returncode != 0:
            raise AssertionError(
                f"ACC CMake agent build failed ({result.returncode})\n{result.stdout}\n{result.stderr}"
            )
        executable = project / "build" / "acc_build_target"
        run = subprocess.run([str(executable)], cwd=project, text=True,
                             capture_output=True, timeout=5, check=False)
        assert run.returncode == 0
        assert "ACC CMake build mode repaired the project." in run.stdout

        direct_build = subprocess.run(
            [acc, "--build", "--build-system", "auto", "--build-dir", "build",
             "--target", "acc_build_target", "--jobs", "2", "--test"],
            cwd=project, env=env, text=True, capture_output=True, timeout=30, check=False,
        )
        assert direct_build.returncode == 0, direct_build.stdout + direct_build.stderr

        history = subprocess.run([acc, "--history"], cwd=project, env=env,
                                 text=True, capture_output=True, timeout=5, check=False)
        assert "CMake target and compile database context" in history.stdout

        usage = subprocess.run([acc, "--show-usage"], cwd=project, env=env,
                               text=True, capture_output=True, timeout=5, check=False)
        assert "Total tokens: 280" in usage.stdout

        rollback = subprocess.run([acc, "--rollback"], cwd=project, env=env,
                                  text=True, capture_output=True, timeout=5, check=False)
        assert rollback.returncode == 0, rollback.stderr
        assert source.read_text(encoding="utf-8") == original
        print("ACC CMake integration passed: compile database, auto-detection, repair, full build, CTest execution, usage, rollback.")
        return 0
    finally:
        server.shutdown()
        server.server_close()
        worker.join(timeout=2)
        shutil.rmtree(temporary, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
