#!/usr/bin/env python3
"""Run the Wasm test page and check the real game in headless Chromium."""

import argparse
import json
import os
import re
import signal
import subprocess
import tempfile
import time
from contextlib import closing
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
from urllib.parse import quote, urlencode
from urllib.request import Request, urlopen

from websocket import create_connection


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


class ReleaseHandler(QuietHandler):
    def __init__(self, *args, output):
        self.config = json.loads((output / "config.json").read_text(encoding="utf-8"))
        super().__init__(*args, directory=output / "static")

    def guess_type(self, path):
        entry = self.config["overrides"].get(Path(path).relative_to(self.directory).as_posix())
        return entry["contentType"] if entry else super().guess_type(path)

    def end_headers(self):
        for route in self.config["routes"]:
            if "headers" in route and re.fullmatch(route["src"], self.path):
                for key, value in route["headers"].items():
                    self.send_header(key, value)
        super().end_headers()


class DevTools:
    def __init__(self, socket):
        self.socket = socket
        self.message_id = 0

    def send(self, method, **params):
        self.request(method, **params)
        while True:
            message = json.loads(self.socket.recv())
            if message.get("id") == self.message_id:
                break
        if "error" in message:
            raise RuntimeError(message["error"]["message"])
        result = message["result"]
        if "exceptionDetails" in result:
            details = result["exceptionDetails"]
            raise RuntimeError(
                details.get("exception", {}).get("description", details["text"])
            )
        return result

    def request(self, method, **params):
        self.message_id += 1
        self.socket.send(
            json.dumps({"id": self.message_id, "method": method, "params": params})
        )

    def evaluate(self, expression, *, await_promise=False, user_gesture=False):
        return self.send(
            "Runtime.evaluate",
            expression=expression,
            userGesture=user_gesture,
            returnByValue=True,
            awaitPromise=await_promise,
        )["result"].get("value")

    def resize(self, width, height, scale):
        self.send(
            "Emulation.setDeviceMetricsOverride",
            width=width,
            height=height,
            deviceScaleFactor=scale,
            mobile=False,
        )


def connect_browser(browser, profile):
    active_port = profile / "DevToolsActivePort"
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if browser.poll() is not None:
            raise RuntimeError(f"Chromium exited with code {browser.returncode}.")
        try:
            port = int(active_port.read_text(encoding="ascii").splitlines()[0])
            with urlopen(f"http://127.0.0.1:{port}/json/list", timeout=2) as response:
                pages = json.load(response)
            for page in pages:
                if page["type"] == "page":
                    return create_connection(
                        page["webSocketDebuggerUrl"], timeout=30, suppress_origin=True
                    )
        except (OSError, ValueError, IndexError):
            pass
        time.sleep(0.25)
    raise RuntimeError("Chromium did not start its debugging endpoint.")


def run_catch_tests(devtools, url, timeout):
    devtools.send("Page.navigate", url=url)
    deadline = time.monotonic() + timeout
    output_length = 0
    while time.monotonic() < deadline:
        state = devtools.evaluate("""({
            code: document.body?.dataset.testExitCode,
            output: document.querySelector('#output')?.textContent || ''
        })""")
        output = state["output"]
        if len(output) > output_length:
            print(output[output_length:], end="", flush=True)
            output_length = len(output)
        if "code" in state:
            if state["code"] != "0":
                raise RuntimeError(f"Wasm tests failed with exit code {state['code']}.")
            return
        time.sleep(1)
    raise RuntimeError(f"Wasm tests timed out after {timeout} seconds.")


SIZE_STATE = """(() => {
            const canvas = document.querySelector("#canvas");
            const status = document.querySelector("#status")?.textContent;
            if (status?.startsWith("Cataclysm stopped:")) throw new Error(status);
            if (typeof FS === "undefined" || !FS.analyzePath("/userdata/config/options.json").exists) {
              return {output: "waiting for game options"};
            }
            const options = JSON.parse(FS.readFile("/userdata/config/options.json", {encoding: "utf8"}));
            const option = name => options.find(entry => entry.name === name)?.value;
            const rect = canvas.getBoundingClientRect();
            return {output: JSON.stringify({
              width: rect.width, height: rect.height,
              pixelWidth: canvas.width, pixelHeight: canvas.height,
              terminalWidth: Number(option("TERMINAL_X")), terminalHeight: Number(option("TERMINAL_Y")),
              fontWidth: Number(option("FONT_WIDTH")), fontHeight: Number(option("FONT_HEIGHT")),
              hasTilesetOptions: options.some(({name}) =>
                ["TILES", "OVERMAP_TILES", "USE_TILES", "USE_TILES_OVERMAP"].includes(name)),
              bundledTiles: FS.readdir("/gfx").filter(name => name !== "." && name !== "..")
            })};
          })()"""

SAVE_PROFILE_MARKER = """(async () => {
        FS.writeFile("/userdata/resize-test-preserved", "preserved");
        if (!await flushBrowserSaves()) throw new Error("Could not save test profile marker");
        return {output: "saved"};
      })()"""


def check_game_size(devtools, width, height, scale):
    devtools.resize(width, height, scale)
    deadline = time.monotonic() + 180
    last_state = "no browser state"
    while time.monotonic() < deadline:
        last_state = devtools.evaluate(SIZE_STATE)["output"]
        if last_state.startswith("{"):
            state = json.loads(last_state)
            font_width = state["fontWidth"] or 0
            font_height = state["fontHeight"] or 0
            expected_width = max(width, font_width * 80)
            expected_height = max(height, font_height * 24)
            if (
                font_width > 0
                and font_height > 0
                and state["width"] == expected_width
                and state["height"] == expected_height
                and state["pixelWidth"] == expected_width * scale
                and state["pixelHeight"] == expected_height * scale
                and state["terminalWidth"] == expected_width // font_width
                and state["terminalHeight"] == expected_height // font_height
                and not state["hasTilesetOptions"]
                and sorted(state["bundledTiles"]) == [
                    "cataclysm_dusk",
                    "cataclysm_dusk_overmap",
                ]
            ):
                return
        time.sleep(0.5)
    raise RuntimeError(
        f"Game did not resize to {width}x{height} at {scale}x: {last_state}"
    )


def launch_from_home(devtools, *, fullscreen):
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if devtools.evaluate('document.readyState === "complete" && !!document.querySelector("#play:enabled")'):
            devtools.evaluate("""(() => {
                if (document.querySelector("script[src='cataclysm-data.js'], script[src='cataclysm-graphics.js']")
                    || typeof FS !== "undefined")
                    throw new Error("Game started before Play");
                document.querySelector("#play").click();
            })()""", user_gesture=fullscreen)
            return
        time.sleep(0.1)
    raise RuntimeError("Homepage did not offer Play")


def check_release_transfers(devtools, *, warm):
    transfers = devtools.evaluate("""Object.fromEntries(
        Object.entries(payloadURLs).map(([name, path]) => {
            const url = new URL(path, location.href).href;
            const [entry] = performance.getEntriesByName(url, "resource");
            return [name, entry && {
                url, transferred: entry.transferSize, encoded: entry.encodedBodySize,
                decoded: entry.decodedBodySize,
            }];
        }))""")
    expected = {"cataclysm-tiles.wasm", "cataclysm-data.data", "cataclysm-graphics.data"}
    if set(transfers) != expected or not all(transfers.values()):
        raise RuntimeError(f"Expected all three fingerprinted release payloads, got {transfers}")
    for name, info in transfers.items():
        if not info["encoded"] or info["decoded"] < info["encoded"]:
            raise RuntimeError(f"Invalid transfer sizes for {name}: {info}")
        if warm:
            if info["transferred"] != 0:
                raise RuntimeError(f"Repeat visit did not reuse cached {name}: {info}")
        else:
            if not info["transferred"]:
                raise RuntimeError(f"Cold load did not transfer {name}")
            with urlopen(Request(info["url"], method="HEAD"), timeout=10) as response:
                headers = response.headers
                mime = "application/wasm" if name.endswith(".wasm") else "application/octet-stream"
                if headers.get("Content-Type") != mime or headers.get("Cache-Control") != (
                    "public, max-age=31536000, immutable"
                ):
                    raise RuntimeError(f"Incorrect release headers for {name}: {headers}")
                encoded = headers.get("Content-Encoding")
                if name == "cataclysm-data.data" or info["url"].endswith(".br"):
                    if encoded != "br" or info["encoded"] >= info["decoded"]:
                        raise RuntimeError(f"Expected Brotli for {name}: {info}")
        print(f"{'Warm' if warm else 'Cold'} {name}: {info['transferred']} transferred, "
              f"{info['encoded']} encoded, {info['decoded']} decoded bytes.")


def check_game(devtools, base_url, *, staged=False):
    devtools.resize(1280, 720, 2)
    started = time.monotonic()
    devtools.send("Page.navigate", url=f"{base_url}/")
    launch_from_home(devtools, fullscreen=True)
    check_game_size(devtools, 1280, 720, 2)
    if not devtools.evaluate('!!document.fullscreenElement && document.activeElement.id === "canvas"'):
        raise RuntimeError("Play did not keep the game focused in fullscreen")
    devtools.evaluate("document.exitFullscreen()", await_promise=True)
    print(f"Game page to ready: {time.monotonic() - started:.3f}s")
    if staged:
        check_release_transfers(devtools, warm=False)
        for route in ("", "index.html", "cataclysm-tiles.html", "dusk.js",
                      "cataclysm-tiles.js", "cataclysm-data.js", "cataclysm-graphics.js"):
            with urlopen(f"{base_url}/{route}", timeout=10) as response:
                if response.headers.get("Cache-Control") != "no-cache":
                    raise RuntimeError(f"Stable release URL must revalidate: /{route}")
        devtools.send("Page.navigate", url=f"{base_url}/cataclysm-tiles.html")
        # Wait for the new document, not the initialized homepage that is navigating away.
        deadline = time.monotonic() + 30
        while not devtools.evaluate('location.pathname === "/cataclysm-tiles.html" && document.readyState === "complete"'):
            if time.monotonic() >= deadline:
                raise RuntimeError("Direct player page did not load")
            time.sleep(0.1)
        check_game_size(devtools, 1280, 720, 2)
        check_release_transfers(devtools, warm=True)
    for width, height in [(1024, 640), (500, 300)]:
        check_game_size(devtools, width, height, 2)

    devtools.evaluate(SAVE_PROFILE_MARKER, await_promise=True)
    if staged:
        devtools.send("Page.navigate", url=f"{base_url}/")
    else:
        devtools.send("Page.reload")
    # Without a user gesture the browser denies fullscreen. The game should still start.
    launch_from_home(devtools, fullscreen=False)
    check_game_size(devtools, 500, 300, 2)
    preserved = devtools.evaluate(
        'FS.readFile("/userdata/resize-test-preserved", {encoding: "utf8"})'
    )
    if preserved != "preserved":
        raise RuntimeError("Reload did not preserve the browser profile")
    print("Browser game sizing, tileset, and saved-profile checks passed.")


def run(test_page, chrome, args):
    if args.staged_release:
        handler = partial(ReleaseHandler, output=args.staged_release.resolve() / ".vercel/output")
    else:
        handler = partial(QuietHandler, directory=test_page.parent)
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        server_thread = Thread(target=server.serve_forever, daemon=True)
        server_thread.start()
        try:
            base_url = f"http://127.0.0.1:{server.server_port}"
            with tempfile.TemporaryDirectory(prefix="cata-wasm-tests-") as temp:
                profile = Path(temp)
                browser_started = time.monotonic()
                browser = subprocess.Popen(
                    [
                        chrome,
                        "--headless=new",
                        "--no-sandbox",
                        "--enable-unsafe-swiftshader",
                        "--remote-debugging-port=0",
                        f"--user-data-dir={profile}",
                        "about:blank",
                    ],
                    stdout=subprocess.DEVNULL,
                    start_new_session=True,
                )
                try:
                    with closing(connect_browser(browser, profile)) as socket:
                        print(f"Chromium process to DevTools: {time.monotonic() - browser_started:.3f}s")
                        devtools = DevTools(socket)
                        devtools.send("Page.enable")
                        devtools.send("Runtime.enable")
                        if not (args.smoke_only or args.staged_release):
                            test_url = f"{base_url}/{quote(test_page.name)}"
                            timeout = 15 * 60
                            if args.profile_wait:
                                test_url += "?profile-wait"
                            elif args.filter:
                                test_url += "?" + urlencode({"filter": args.filter})
                                timeout = 90
                            elif args.list:
                                test_url += "?list"
                                timeout = 90
                            run_catch_tests(devtools, test_url, timeout)
                        if args.staged_release:
                            check_game(devtools, base_url, staged=True)
                        elif args.smoke_only or not any((args.test_only, args.filter,
                                                       args.list, args.profile_wait)):
                            wasm = test_page.parent / "cataclysm-tiles.wasm"
                            print(f"Game Wasm size: {wasm.stat().st_size} bytes")
                            check_game(devtools, base_url)
                        # Closing Chromium can disconnect DevTools before it replies.
                        devtools.request("Browser.close")
                        browser.wait(timeout=10)
                finally:
                    if browser.poll() is None:
                        try:
                            os.killpg(browser.pid, signal.SIGKILL)
                        except ProcessLookupError:
                            pass
                        browser.wait()
        finally:
            server.shutdown()
            server_thread.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "test_page", type=Path, help="Generated cata_test-tiles.html file"
    )
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true")
    mode.add_argument("--profile-wait", action="store_true", help="Time the existing wait simulation benchmark.")
    mode.add_argument("--smoke-only", action="store_true")
    mode.add_argument("--staged-release", type=Path, help="Smoke-test Vercel release output with its static headers.")
    mode.add_argument("--test-only", action="store_true", help="Run Catch2 without the standalone game checks.")
    mode.add_argument("--filter", help="Catch2 name or tag. Skip the standalone game checks.")
    args = parser.parse_args()
    if args.filter is not None and (not args.filter.strip() or args.filter.startswith("-")):
        parser.error("--filter requires a Catch2 name or tag")
    if not (args.smoke_only or args.staged_release) and not args.test_page.is_file():
        parser.error(f"Test page does not exist: {args.test_page}")
    if args.filter or args.list or args.profile_wait:
        page = args.test_page.read_text(encoding="utf-8")
        required = 'params.has("profile-wait")' if args.profile_wait else '"--wasm-tests"'
        if required not in page:
            parser.error("Wasm test build lacks the requested mode. Rebuild the cata_test-tiles target first.")
    chrome = os.environ.get("CHROME_BIN")
    if not chrome:
        parser.error("Set CHROME_BIN to a Chromium or Chrome executable.")
    run(args.test_page.resolve(), chrome, args)


if __name__ == "__main__":
    main()
