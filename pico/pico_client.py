"""HTTPS client for the Pico W-series MicroPython bridge."""

import json
import socket
import ssl
import time


_calcgpt_tls = None
_calcgpt_context = None
_calcgpt_context_key = None


def _connect(host, port, ca_der):
    global _calcgpt_context, _calcgpt_context_key
    key = (host, port, ca_der)
    if key != _calcgpt_context_key:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.verify_mode = ssl.CERT_REQUIRED
        context.load_verify_locations(cadata=ca_der)
        _calcgpt_context = context
        _calcgpt_context_key = key
    address = socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_STREAM)[0][-1]
    raw = socket.socket()
    try:
        raw.settimeout(32)
        raw.connect(address)
        return _calcgpt_context.wrap_socket(raw, server_hostname=host)
    except Exception:
        raw.close()
        raise


def _exchange(connection, host, port, token, method, path, payload, keep_alive):
    body = b"" if payload is None else json.dumps(payload).encode()
    head = (
        "%s %s HTTP/1.1\r\nHost: %s:%s\r\nAuthorization: Bearer %s\r\n"
        "Content-Type: application/json\r\nContent-Length: %s\r\n"
        "Connection: %s\r\n\r\n"
    ) % (method, path, host, port, token, len(body),
         "keep-alive" if keep_alive else "close")
    connection.write(head.encode() + body)
    status_line = connection.readline().split()
    if len(status_line) < 2:
        raise OSError("Gateway closed before responding")
    status = int(status_line[1])
    reusable = keep_alive and status_line[0] == b"HTTP/1.1"
    length = None
    for _ in range(32):
        line = connection.readline()
        if line == b"\r\n":
            break
        if not line:
            raise OSError("Gateway closed before completing headers")
        name, separator, value = line.partition(b":")
        if separator and name.lower() == b"content-length":
            length = int(value.strip())
        if separator and name.lower() == b"connection" and value.strip().lower() == b"close":
            reusable = False
    else:
        raise ValueError("Too many gateway response headers")
    if length is None or not 0 <= length <= 32768:
        raise ValueError("Invalid gateway response length")
    data = bytearray()
    while len(data) < length:
        block = connection.read(min(length - len(data), 1024))
        if not block:
            raise OSError("Gateway closed before completing the reply")
        data.extend(block)
    return status, json.loads(data.decode()), reusable


def request(host, port, ca_der, token, method, path, payload=None):
    """Reuse verified TLS for safe read and open-chat requests."""
    global _calcgpt_tls
    keep_alive = method == "GET" or path == "/open"
    key = (host, port, ca_der)
    connection = None
    if _calcgpt_tls is not None:
        old_key, old_connection, last_used = _calcgpt_tls
        _calcgpt_tls = None
        if keep_alive and old_key == key and time.ticks_diff(time.ticks_ms(), last_used) < 12000:
            connection = old_connection
        else:
            old_connection.close()
    for attempt in range(2):
        reused = connection is not None
        if not reused:
            connection = _connect(host, port, ca_der)
        try:
            status, response, reusable = _exchange(
                connection, host, port, token, method, path, payload, keep_alive)
            if reusable:
                _calcgpt_tls = (key, connection, time.ticks_ms())
                connection = None
            return status, response
        except OSError:
            if not reused or attempt:
                raise
        finally:
            if connection is not None:
                connection.close()
                connection = None
