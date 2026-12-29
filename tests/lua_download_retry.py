#!/usr/bin/env python3
"""Exercise the real Lua FetchContent declaration against a local HTTP origin."""
# Malvado 2; SPDX-License-Identifier: Apache-2.0
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import io
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]


def archive(payload=b"Pinned test payload\n", files=None):
    output = io.BytesIO()
    with tarfile.open(fileobj=output, mode="w:gz") as tar:
        for name, content in (files or {"README": payload}).items():
            info = tarfile.TarInfo("lua/" + name)
            info.size = len(content)
            tar.addfile(info, io.BytesIO(content))
    return output.getvalue()


def upgrade(declaration):
    """An existing build folder must rebuild when the pinned archive changes."""
    with tempfile.TemporaryDirectory(prefix="malvado-lua-upgrade-") as directory:
        root = Path(directory)
        (root / "app.c").write_text(
            '#include <stdio.h>\n#include "version.h"\nint library_version(void);\n'
            'int main(void) { printf("header=%d library=%d\\n", VERSION, library_version()); return 0; }\n')
        for version in (1, 2):
            # Archive files are dated 1970, so they are older than the first build.
            payload = archive(files={
                "version.h": f"#define VERSION {version}\n".encode(),
                "library.c": f"int library_version(void) {{ return {version}; }}\n".encode()})
            package = root / f"lua-{version}.tar.gz"
            package.write_bytes(payload)
            local = re.sub(r"https://\S+", lambda _: f'"{package.as_posix()}"', declaration, count=1)
            local = re.sub(r"https://\S+", "", local)
            local = re.sub(r"SHA256=\w+", "SHA256=" + hashlib.sha256(payload).hexdigest(), local)
            (root / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 3.20)\nproject(upgrade C)\n'
                'include(FetchContent)\n' + local + '\nFetchContent_MakeAvailable(lua)\n'
                'add_library(library STATIC ${lua_SOURCE_DIR}/library.c)\n'
                'add_executable(app app.c)\n'
                'target_include_directories(app PRIVATE ${lua_SOURCE_DIR})\n'
                'target_link_libraries(app PRIVATE library)\n'
                'add_custom_target(show COMMAND app)\n')
            for command in (["-S", str(root), "-B", str(root / "build")],
                            ["--build", str(root / "build"), "--target", "show"]):
                result = subprocess.run(["cmake", *command], capture_output=True, text=True, timeout=40)
                assert result.returncode == 0, result.stdout + result.stderr
            assert f"header={version} library={version}" in result.stdout, result.stdout
            # Some versions of make compare file times in whole seconds.
            time.sleep(1.1)
    print("PASS: upgrade rebuilds the library and its users")


def scenario(mode, declaration, payload):
    corrupt_payload = archive(b"Incorrect release payload\n")
    class Handler(BaseHTTPRequestHandler):
        calls = 0

        def do_GET(self):
            Handler.calls += 1
            failed = mode == "permanent" or (mode == "transient" and Handler.calls == 1)
            body = corrupt_payload if mode == "corrupt" else payload
            self.send_response(500 if failed else 200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    server = HTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        with tempfile.TemporaryDirectory(prefix="malvado-lua-download-") as directory:
            root = Path(directory)
            url = f"http://127.0.0.1:{server.server_port}/lua.tar.gz"
            local = declaration.replace("https://www.lua.org/ftp/lua-5.5.1.tar.gz", url + "?origin=www")
            local = local.replace("https://lua.org/ftp/lua-5.5.1.tar.gz", url + "?origin=bare")
            local = local.replace(
                "1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce",
                hashlib.sha256(payload).hexdigest())
            (root / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 3.20)\nproject(download NONE)\n'
                'include(FetchContent)\n' + local + '\nFetchContent_MakeAvailable(lua)\n')
            result = subprocess.run(["cmake", "-S", str(root), "-B", str(root / "build")],
                                    capture_output=True, text=True, timeout=40,
                                    env=dict(os.environ, NO_PROXY="127.0.0.1,localhost",
                                             no_proxy="127.0.0.1,localhost"))
            extracted = root / "build/_deps/lua-src/README"
            if mode == "transient":
                assert result.returncode == 0, result.stdout + result.stderr
                assert Handler.calls == 2 and extracted.read_bytes() == b"Pinned test payload\n"
            else:
                assert result.returncode != 0, "failed/corrupt origin was accepted"
                assert Handler.calls >= 2 and not extracted.exists(), result.stdout + result.stderr
            print(f"PASS: {mode}, {Handler.calls} requests")
    finally:
        server.shutdown()
        thread.join()
        server.server_close()


def main():
    source = (ROOT / "CMakeLists.txt").read_text()
    declaration = re.search(r"FetchContent_Declare\(lua\s+URL\s.*?\)", source, re.S).group()
    assert declaration.count("https://www.lua.org/ftp/lua-5.5.1.tar.gz") == 1
    assert declaration.count("https://lua.org/ftp/lua-5.5.1.tar.gz") == 1
    assert "SHA256=1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce" in declaration
    payload = archive()
    for mode in ("transient", "permanent", "corrupt"):
        scenario(mode, declaration, payload)
    upgrade(declaration)


if __name__ == "__main__":
    main()
