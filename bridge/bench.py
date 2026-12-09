#!/usr/bin/env python3
"""Exercise a stock MicroPython Pico 2 W over USB and, optionally, over Wi-Fi."""

import argparse
import contextlib
import getpass
import glob
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
import os
import secrets
import select
import termios
import threading
import time
import tty


def read_until(port, marker, timeout):
    deadline = time.monotonic() + timeout
    received = bytearray()
    while time.monotonic() < deadline:
        readable, _, _ = select.select([port], [], [], max(0, deadline - time.monotonic()))
        if readable:
            try:
                chunk = os.read(port, 4096)
            except BlockingIOError:
                continue
            if not chunk:
                raise OSError("Pico disconnected")
            received.extend(chunk)
            if marker in received:
                return bytes(received)
    # Avoid dumping serial text because it may contain network configuration.
    raise TimeoutError("Timed out waiting for the Pico")


def execute(port, source, timeout):
    settings = termios.tcgetattr(port)
    tty.setraw(port)
    try:
        os.write(port, b"\r\x03\x03\r\x01")
        read_until(port, b"raw REPL; CTRL-B to exit\r\n>", 5)
        payload = memoryview(source.encode("utf-8") + b"\x04")
        deadline = time.monotonic() + 5
        while payload:
            _, writable, _ = select.select([], [port], [], max(0, deadline - time.monotonic()))
            if not writable or time.monotonic() >= deadline:
                raise TimeoutError("Timed out sending code to the Pico")
            try:
                payload = payload[os.write(port, payload[:64]):]
            except BlockingIOError:
                continue
            # Let the MicroPython CDC receiver drain between USB packets.
            time.sleep(0.01)
        result = read_until(port, b"\x04>", timeout)
        output, error, _ = result.rsplit(b"\x04", 2)
        output = output.lstrip(b"\r\n>")
        if not output.startswith(b"OK") or error:
            detail = error.decode("utf-8", errors="replace").strip().splitlines()
            raise RuntimeError(detail[-1] if detail else "Pico returned an invalid reply")
        return output[2:].decode("utf-8")
    finally:
        with contextlib.suppress(OSError):
            os.write(port, b"\x03\x02")
            termios.tcsetattr(port, termios.TCSANOW, settings)


@contextlib.contextmanager
def mock_server(address, nonce):
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/" + nonce:
                self.send_error(404)
                return
            payload = ("WIFI-PONG " + nonce + "\n").encode("ascii")
            self.send_response(200)
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

        def log_message(self, _format, *_args):
            pass

    with ThreadingHTTPServer((address, 0), Handler) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            yield server.server_port
        finally:
            server.shutdown()
            worker.join()


def wifi_request(ssid, password, address, port, nonce):
    return fr"""import network, socket, time
station = network.WLAN(network.STA_IF)
station.active(True)
try:
    station.connect({ssid!r}, {password!r})
    deadline = time.ticks_add(time.ticks_ms(), 15000)
    while not station.isconnected():
        if time.ticks_diff(deadline, time.ticks_ms()) <= 0:
            raise RuntimeError("Pico could not join the selected Wi-Fi network")
        time.sleep_ms(100)
    remote = socket.socket()
    try:
        remote.settimeout(5)
        remote.connect(({address!r}, {port}))
        remote.write(b"GET /{nonce} HTTP/1.0\r\nHost: {address}\r\n\r\n")
        response = remote.read(1024)
    finally:
        remote.close()
    print(response.decode().split("\r\n\r\n", 1)[1].strip())
finally:
    station.disconnect()
    station.active(False)
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="Pico USB serial device, detected automatically if unique")
    parser.add_argument("--ssid", help="A 2.4 GHz network both devices can use")
    parser.add_argument("--mac-ip", type=ipaddress.IPv4Address, help="Mac's IPv4 address on that network")
    args = parser.parse_args()
    if (args.ssid is None) != (args.mac_ip is None):
        parser.error("--ssid and --mac-ip must be supplied together")
    ports = [args.port] if args.port else glob.glob("/dev/cu.usbmodem*")
    if len(ports) != 1:
        parser.error("connect one Pico over USB or specify --port")
    nonce = secrets.token_hex(8)
    port = os.open(ports[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        source = f"import os\nprint(os.uname().machine)\nprint('USB-PONG ' + {nonce!r})\n"
        reply = execute(port, source, 8)
        if "Raspberry Pi Pico 2 W" not in reply or "USB-PONG " + nonce not in reply.splitlines():
            raise RuntimeError("USB test did not identify the Pico 2 W and echo the test message")
        print("PASS Mac → USB → Pico 2 W → USB → Mac", flush=True)
        if args.ssid:
            password = getpass.getpass("Wi-Fi password (temporary, blank for an open network): ")
            address = str(args.mac_ip)
            with mock_server(address, nonce) as server_port:
                reply = execute(port, wifi_request(args.ssid, password, address, server_port, nonce), 28)
            if reply.strip() != "WIFI-PONG " + nonce:
                raise RuntimeError("Wi-Fi test did not receive the expected reply")
            print("PASS Mac → USB → Pico 2 W → Wi-Fi → Mac → Wi-Fi → Pico 2 W → USB → Mac")
    finally:
        os.close(port)


if __name__ == "__main__":
    main()
