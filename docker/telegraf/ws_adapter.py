#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

from contextlib import suppress
import os
import json
import sys
from time import monotonic, sleep
import websocket

# Seconds between two reports of the same connection error.
_ERROR_REPORT_PERIOD = 60.0


class _ErrorReporter:
    """
    Writes connection errors to stderr, where Telegraf logs them, at most once per period for a repeated error.

    Stdout carries the metrics, so nothing else may be written there.
    """

    def __init__(self, url: str):
        self._url = url
        self._last_message = ""
        self._last_report = 0.0
        self._nof_suppressed = 0

    def error(self, error: Exception):
        message = f"Cannot connect to {self._url}: {type(error).__name__}: {error}"
        now = monotonic()
        if message == self._last_message and now - self._last_report < _ERROR_REPORT_PERIOD:
            self._nof_suppressed += 1
            return
        if message == self._last_message:
            self._report(message, self._nof_suppressed)
        else:
            # The suppressed repeats belong to the previous error, so they are reported with it.
            self._flush_suppressed()
            self._report(message, 0)
        self._last_message = message
        self._last_report = now
        self._nof_suppressed = 0

    def connected(self):
        self._flush_suppressed()
        print(f"I! Connected to {self._url}", file=sys.stderr, flush=True)
        self._last_message = ""
        self._nof_suppressed = 0

    def _flush_suppressed(self):
        if self._nof_suppressed:
            self._report(self._last_message, self._nof_suppressed)

    @staticmethod
    def _report(message: str, nof_repeats: int):
        suffix = f" (repeated {nof_repeats} times since the last report)" if nof_repeats else ""
        # Telegraf logs a stderr line prefixed with "E! " at error level.
        print(f"E! {message}{suffix}", file=sys.stderr, flush=True)


_reporter: _ErrorReporter


def _on_open(ws: websocket.WebSocketApp):
    _reporter.connected()
    ws.send(json.dumps({"cmd": "metrics_subscribe"}))


def _on_error(_ws: websocket.WebSocketApp, error: Exception):
    _reporter.error(error)


def _on_message(_ws: websocket.WebSocketApp, message: str):
    with suppress(json.JSONDecodeError):
        metric = json.loads(message)
        if "cmd" not in metric:
            print(json.dumps(metric))


if __name__ == "__main__":
    url = "ws://" + os.environ["WS_URL"]
    _reporter = _ErrorReporter(url)
    ws_app = websocket.WebSocketApp(
        url,
        on_open=_on_open,
        on_message=_on_message,
        on_error=_on_error,
    )
    while ws_app.run_forever():  # Returns False when the connection is closed
        sleep(1)
