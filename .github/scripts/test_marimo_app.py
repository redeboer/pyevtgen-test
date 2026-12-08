# /// script
# requires-python = ">=3.12"
# dependencies = ["playwright==1.55.0"]
# ///
"""Run the exported marimo apps in a headless browser.

The explorer is clicked through. The notebooks under ``notebooks/`` run all their
cells on load, which must finish without errors.

Usage: python test_marimo_app.py <site directory> <expected pyevtgen version>
"""

from __future__ import annotations

import functools
import logging
import sys
import threading
import time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import Page, sync_playwright

_LOGGER = logging.getLogger(__name__)
TIMEOUT = 300_000  # ms, loading Pyodide and initializing EvtGen is slow
IDLE_CHECKS = 3
"""Consecutive checks without running cells, as cells start one after another."""


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, format: str, *args: object) -> None:  # ruff: ignore[builtin-argument-shadowing]
        pass


def main() -> None:
    logging.basicConfig(level=logging.INFO, format="%(message)s")
    site, version = sys.argv[1:3]
    handler = functools.partial(QuietHandler, directory=site)
    server = ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{server.server_port}"
    tests = {"explorer": click_through}
    tests.update({
        f"notebooks/{path.parent.name}": run_notebook
        for path in sorted(Path(site).glob("notebooks/*/index.html"))
    })
    errors: list[str] = []
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        for app, test in tests.items():
            page = browser.new_page()
            console: list[str] = []
            page.on(
                "pageerror", lambda error, app=app: errors.append(f"{app}: {error}")
            )
            page.on("console", lambda message, log=console: log.append(message.text))
            page.goto(f"{base}/{app}/")
            try:
                test(page, version)
            except Exception:
                _LOGGER.exception("Page text:\n%s", page.inner_text("body")[-5000:])
                _LOGGER.info("Console:\n%s", "\n".join(console[-60:]))
                raise
            _LOGGER.info("Tested %s", app)
            page.close()
        browser.close()
    server.shutdown()
    if errors:
        msg = "Errors in the page:\n" + "\n".join(errors)
        raise RuntimeError(msg)


def click_through(page: Page, version: str) -> None:
    page.get_by_text(f"Running pyevtgen {version}").wait_for(timeout=TIMEOUT)
    page.wait_for_function(
        "document.querySelectorAll('img').length >= 2", timeout=TIMEOUT
    )
    _LOGGER.info("Phase space plots rendered")
    page.get_by_role("button", name="Start EvtGen").click()
    page.get_by_text("Most frequent final states").wait_for(timeout=TIMEOUT)
    page.locator("svg[aria-roledescription=flowchart-v2]").first.wait_for(
        timeout=TIMEOUT
    )
    _LOGGER.info("EvtGen decays rendered")
    n_images = page.locator("img").count()
    page.get_by_role("button", name="Apply and generate").click()
    page.wait_for_function(
        f"document.querySelectorAll('img').length > {n_images}", timeout=TIMEOUT
    )
    _LOGGER.info("Forced decay rendered")


def run_notebook(page: Page, version: str) -> None:
    page.get_by_text(f"Running pyevtgen {version}").wait_for(timeout=TIMEOUT)
    busy = "document.querySelectorAll('[data-status=running], [data-status=queued]')"
    deadline = time.monotonic() + TIMEOUT / 1000
    idle_checks = 0
    while idle_checks < IDLE_CHECKS:
        if time.monotonic() > deadline:
            msg = "Cells are still running"
            raise TimeoutError(msg)
        idle_checks = idle_checks + 1 if page.evaluate(f"{busy}.length") == 0 else 0
        time.sleep(2)
    failed = page.locator(".marimo-cell.has-error")
    if failed.count():
        msg = "Cells failed:\n" + "\n".join(failed.all_inner_texts())
        raise RuntimeError(msg)


if __name__ == "__main__":
    main()
