# ACC Quick Start

ACC provides two command aliases:

- acc: C driver, forwarding GCC-compatible arguments to the configured C compiler.
- a++: C++ driver, forwarding G++-compatible arguments to the configured C++ compiler.

## 1. Install dependencies on Termux

    pkg install clang cmake ninja libcurl openssl nlohmann-json git

## 2. Build and install

From the ACC repository root:

    ./scripts/install.sh

The installer builds ACC, runs its test suite, then installs acc and a++ into the Termux prefix. It refuses to overwrite existing commands. For a deliberate upgrade, use `ACC_FORCE_INSTALL=1 ./scripts/install.sh`; the old paths are first renamed with timestamped backup suffixes.

## 3. Configure the AI provider

Run:

    acc --setup

Enter the Groq API key when prompted. Input is hidden. ACC stores it separately under the user configuration directory with owner-only file permissions. You may instead provide GROQ_API_KEY as an environment variable.

The provider endpoint is the Groq OpenAI-compatible Chat Completions endpoint. The default model identifier is `openai/gpt-oss-20b`; it is configurable in ~/.config/acc/config.toml. ACC applies best-effort redaction to common secret patterns before sending context, but this is not exhaustive secret detection. Inspect source files before enabling AI.

## 4. Compile normally

    acc -Wall -Wextra -O2 -o main examples/hello.c
    ./main

    a++ -std=c++20 -Wall -Wextra -O2 -o hello-cpp examples/hello.cpp
    ./hello-cpp

Normal compilation does not use the network and does not require an API key.

## 5. Try agent workflows

    acc -Aall -o main examples/hello.c

For a CMake project, configure once with a compilation database and run the project build through ACC:

    cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    acc --build --build-system cmake --build-dir build --target app --jobs 4
    acc --build --timeout 900 --build-system cmake --build-dir build
    acc -Aall --build --build-system cmake --build-dir build --target app --jobs 4

ACC reads the compilation database from the build directory, previews the proposed diff, and only allows changes to source files included in the context request.
    acc -A.bak -o main examples/hello.c
    acc -Acmt examples/hello.c
    acc -Areview examples/hello.c
    acc -pmt "Explain the ownership and lifetime assumptions" examples/hello.cpp

For a no-write preview, add --dry-run. Use --interactive to approve patches before application. ACC keeps a source backup for changes by default. New backups include SHA-256 fingerprints; rollback refuses to overwrite files changed since the patch. Only after reviewing a conflict should you use `acc --rollback ID --rollback-force`.

## 6. Inspect and restore

    acc --diff
    acc --history
    acc --report
    acc --rollback

## Termux backend note

On the Termux device used for the initial 0.1.0 validation, the gcc and g++ command names reported Clang 21.1.8. ACC forwards arguments to the selected commands; it does not claim that this particular environment is running the GNU GCC implementation. Check the actual compiler identity with gcc --version and g++ --version on your device.

## GitHub Pages

After pushing the repository, open repository Settings → Pages and select GitHub Actions as the deployment source. The Pages workflow publishes this docs directory from the main branch.
