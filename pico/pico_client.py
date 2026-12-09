"""Small HTTPS client for the Pico W-series MicroPython bridge."""

import json
import socket
import ssl


def request(host, port, ca_der, token, method, path, payload=None):
    """Return status and JSON. The local CA and hostname must match the server."""
    address = socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_STREAM)[0][-1]
    raw = socket.socket()
    try:
        raw.settimeout(32)
        raw.connect(address)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.verify_mode = ssl.CERT_REQUIRED
        context.load_verify_locations(cadata=ca_der)
        connection = context.wrap_socket(raw, server_hostname=host)
        try:
            body = b"" if payload is None else json.dumps(payload).encode()
            head = (
                "%s %s HTTP/1.1\r\nHost: %s:%s\r\nAuthorization: Bearer %s\r\n"
                "Content-Type: application/json\r\nContent-Length: %s\r\n"
                "Connection: close\r\n\r\n"
            ) % (method, path, host, port, token, len(body))
            connection.write(head.encode())
            if body:
                connection.write(body)
            status = int(connection.readline().split()[1])
            length = None
            for _ in range(32):
                line = connection.readline()
                if line in (b"\r\n", b""):
                    break
                name, separator, value = line.partition(b":")
                if separator and name.lower() == b"content-length":
                    length = int(value.strip())
            if length is None or not 0 <= length <= 32768:
                raise ValueError("Invalid gateway response length")
            body = bytearray()
            while len(body) < length:
                block = connection.read(min(length - len(body), 1024))
                if not block:
                    raise OSError("Gateway closed before completing the reply")
                body.extend(block)
            return status, json.loads(body.decode())
        finally:
            connection.close()
    finally:
        raw.close()
