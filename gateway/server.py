"""Private CalcGPT gateway. Start in mock mode before configuring a provider."""

import argparse
from dataclasses import dataclass, field
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import sqlite3
import ssl
from threading import Lock
from time import monotonic
from urllib.parse import parse_qs, urlsplit
import uuid

from providers import Provider


SCHEMA = """
CREATE TABLE IF NOT EXISTS chats (
    id TEXT PRIMARY KEY, title TEXT NOT NULL DEFAULT 'New chat',
    updated INTEGER NOT NULL DEFAULT (unixepoch())
);
CREATE TABLE IF NOT EXISTS messages (
    id INTEGER PRIMARY KEY, chat TEXT NOT NULL REFERENCES chats(id),
    role TEXT NOT NULL, text TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS requests (
    id TEXT PRIMARY KEY, chat TEXT NOT NULL REFERENCES chats(id),
    prompt TEXT NOT NULL, reply TEXT, failed INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS settings (
    key TEXT PRIMARY KEY, value TEXT NOT NULL
);
"""


ANSWER_LENGTHS = {
    "short": "Give a short answer with only essential details.",
    "worked_steps": "Show the steps needed to reach the answer.",
    "full": "Give a full explanation, including why each key step works.",
}


def message_error(request, prompt, answer_length):
    if answer_length is not None and (
            not isinstance(answer_length, str) or answer_length not in ANSWER_LENGTHS):
        return "Invalid answer length"
    if (not isinstance(request, str) or not 1 <= len(request) <= 64
            or not isinstance(prompt, str) or not prompt.strip() or len(prompt) > 1500):
        return "Invalid message"
    return None


@dataclass
class TemporaryChat:
    touched: float
    history: list = field(default_factory=list)
    requests: dict = field(default_factory=dict)
    pending: bool = False


class Gateway:
    def __init__(self, database, token, generate, model="mock"):
        self.database = database
        self.token = token
        self.generate = generate
        self.model = model
        self.temporary_chats = {}
        self.temporary_lock = Lock()
        with self.connect() as db:
            db.executescript(SCHEMA)

    def connect(self):
        db = sqlite3.connect(self.database)
        db.row_factory = sqlite3.Row
        db.execute("PRAGMA foreign_keys = ON")
        return db

    @staticmethod
    def messages(db, chat, before=9223372036854775807, limit=4):
        rows = db.execute(
            "SELECT id,role,text FROM messages WHERE chat=? AND id<? ORDER BY id DESC LIMIT ?",
            (chat, before, limit),
        )
        return [dict(row) for row in reversed(list(rows))]

    def get(self, path, query):
        if path == "/health":
            return 200, {"ok": True, "model": self.model}
        with self.connect() as db:
            if path == "/bootstrap":
                row = db.execute(
                    "SELECT value FROM settings JOIN chats ON chats.id=settings.value WHERE key='active'"
                ).fetchone()
                chat = row[0] if row else None
                return 200, {"id": chat, "model": self.model,
                             "messages": self.messages(db, chat, limit=2) if chat else []}
            if path == "/chats":
                rows = db.execute(
                    "SELECT id,title FROM chats ORDER BY updated DESC,rowid DESC LIMIT 12 OFFSET ?",
                    (max(0, int(query.get("offset", ["0"])[0])),),
                )
                active = db.execute("SELECT value FROM settings WHERE key='active'").fetchone()
                return 200, {"active": active[0] if active else None, "chats": [dict(r) for r in rows]}
            if path.startswith("/messages/"):
                chat = path.removeprefix("/messages/")
                if not db.execute("SELECT 1 FROM chats WHERE id=?", (chat,)).fetchone():
                    return 404, {"error": "Chat not found"}
                before = int(query.get("before", ["9223372036854775807"])[0])
                return 200, {"messages": self.messages(db, chat, before)}
        return 404, {"error": "Unknown route"}

    def post(self, path, payload):
        if path in ("/temporary/send", "/temporary/close"):
            session = payload.get("session")
            if (not isinstance(session, str) or len(session) != 16
                    or any(char not in "0123456789abcdef" for char in session)):
                return 400, {"error": "Invalid temporary session ID"}
            if path == "/temporary/close":
                with self.temporary_lock:
                    self.temporary_chats.pop(session, None)
                return 200, {"closed": True}
            return self.send_temporary(session, payload.get("request"), payload.get("text"),
                                       payload.get("answer_length"))
        if path == "/chats":
            request = payload.get("request")
            if request is not None and (not isinstance(request, str) or not 1 <= len(request) <= 64):
                return 400, {"error": "Invalid request ID"}
            chat = uuid.uuid5(uuid.NAMESPACE_OID, request).hex if request else uuid.uuid4().hex
            with self.connect() as db:
                db.execute("INSERT OR IGNORE INTO chats(id) VALUES(?)", (chat,))
                self.activate(db, chat)
            return 201, {"id": chat}
        chat = payload.get("chat")
        if not isinstance(chat, str):
            return 400, {"error": "Chat required"}
        if path in ("/active", "/open"):
            with self.connect() as db:
                if not db.execute("SELECT 1 FROM chats WHERE id=?", (chat,)).fetchone():
                    return 404, {"error": "Chat not found"}
                self.activate(db, chat)
                if path == "/open":
                    return 200, {"id": chat, "model": self.model,
                                 "messages": self.messages(db, chat, limit=2)}
            return 200, {"id": chat}
        if path == "/send":
            return self.send(chat, payload.get("request"), payload.get("text"),
                             payload.get("answer_length"))
        return 404, {"error": "Unknown route"}

    @staticmethod
    def activate(db, chat):
        db.execute("REPLACE INTO settings VALUES('active',?)", (chat,))
        db.execute("UPDATE chats SET updated=unixepoch() WHERE id=?", (chat,))

    def send(self, chat, request, prompt, answer_length=None):
        if error := message_error(request, prompt, answer_length):
            return 400, {"error": error}
        with self.connect() as db:
            db.execute("BEGIN IMMEDIATE")
            prior = db.execute("SELECT * FROM requests WHERE id=?", (request,)).fetchone()
            if prior:
                if (prior["chat"], prior["prompt"]) != (chat, prompt):
                    return 409, {"error": "Request ID already in use"}
                if prior["reply"] is not None:
                    return 200, {"reply": prior["reply"]}
                if prior["failed"]:
                    return 502, {"error": "Reply could not be completed"}
                return 202, {"pending": True}
            if not db.execute("SELECT 1 FROM chats WHERE id=?", (chat,)).fetchone():
                return 404, {"error": "Chat not found"}
            if db.execute("SELECT 1 FROM requests WHERE chat=? AND reply IS NULL AND NOT failed", (chat,)).fetchone():
                return 409, {"error": "A reply is already pending"}
            history = [dict(r) for r in db.execute(
                "SELECT role,text FROM messages WHERE chat=? ORDER BY id", (chat,)
            )]
            db.execute("INSERT INTO requests(id,chat,prompt) VALUES(?,?,?)", (request, chat, prompt))
        try:
            reply = self.generate_reply(history, prompt, answer_length)
        except Exception:
            with self.connect() as db:
                db.execute("UPDATE requests SET failed=1 WHERE id=?", (request,))
            return 502, {"error": "Reply could not be completed"}
        with self.connect() as db:
            db.execute("UPDATE requests SET reply=? WHERE id=?", (reply, request))
            db.executemany("INSERT INTO messages(chat,role,text) VALUES(?,?,?)",
                           [(chat, "user", prompt), (chat, "assistant", reply)])
            if not history:
                title = " ".join(prompt.split())[:48]
                db.execute("UPDATE chats SET title=? WHERE id=?", (title, chat))
            self.activate(db, chat)
        return 200, {"reply": reply}


    def generate_reply(self, history, prompt, answer_length):
        provider_prompt = prompt
        if answer_length is not None:
            provider_prompt = f"{prompt}\n\nReply format: {ANSWER_LENGTHS[answer_length]}"
        reply = self.generate(history, provider_prompt)
        if not isinstance(reply, str) or not reply.strip():
            raise ValueError("Empty provider response")
        return reply

    def expire_temporary_chats(self):
        deadline = monotonic() - 600
        with self.temporary_lock:
            expired = [key for key, chat in self.temporary_chats.items()
                       if chat.touched < deadline]
            for key in expired:
                del self.temporary_chats[key]

    def send_temporary(self, session, request, prompt, answer_length):
        if error := message_error(request, prompt, answer_length):
            return 400, {"error": error}
        with self.temporary_lock:
            chat = self.temporary_chats.get(session)
            if chat is None:
                if len(self.temporary_chats) >= 32:
                    return 503, {"error": "Too many temporary chats. Retry shortly."}
                chat = self.temporary_chats[session] = TemporaryChat(monotonic())
            chat.touched = monotonic()
            previous = chat.requests.get(request)
            if previous:
                old_prompt, old_length, response = previous
                if (old_prompt, old_length) != (prompt, answer_length):
                    return 409, {"error": "Request ID already in use"}
                return response
            if chat.pending:
                return 409, {"error": "A reply is already pending"}
            chat.pending = True
            chat.requests[request] = (prompt, answer_length, (202, {"pending": True}))
            history = list(chat.history)

        try:
            reply = self.generate_reply(history, prompt, answer_length)
            response = (200, {"reply": reply})
        except Exception:
            response = (502, {"error": "Reply could not be completed"})

        with self.temporary_lock:
            if self.temporary_chats.get(session) is not chat:
                return 410, {"error": "Temporary chat closed"}
            chat.pending = False
            chat.touched = monotonic()
            chat.requests[request] = (prompt, answer_length, response)
            if len(chat.requests) > 24:
                del chat.requests[next(iter(chat.requests))]
            if response[0] == 200:
                chat.history.extend(({"role": "user", "text": prompt},
                                     {"role": "assistant", "text": reply}))
                del chat.history[:-24]
        return response


def mock_reply(history, prompt):
    previous = next((entry["text"] for entry in reversed(history) if entry["role"] == "user"), None)
    if previous:
        return f"Mock reply. Your previous message was: {previous}"
    return f"Mock reply: {prompt}"


class RequestHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_args):
        pass

    def handle_request(self):
        gateway = self.server.gateway
        auth = self.headers.get("Authorization", "").encode()
        if not hmac.compare_digest(auth, ("Bearer " + gateway.token).encode()):
            status, result = 401, {"error": "Unauthorized"}
        else:
            try:
                url = urlsplit(self.path)
                if self.command == "POST":
                    size = int(self.headers.get("Content-Length", 0))
                    if not 0 < size <= 8192:
                        raise ValueError("Invalid request length")
                    payload = json.loads(self.rfile.read(size))
                    if not isinstance(payload, dict):
                        raise ValueError("Expected an object")
                    status, result = gateway.post(url.path, payload)
                else:
                    status, result = gateway.get(url.path, parse_qs(url.query))
            except (ValueError, OverflowError):
                status, result = 400, {"error": "Invalid request"}
        body = json.dumps(result, ensure_ascii=False).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    do_GET = do_POST = handle_request


class GatewayServer(ThreadingHTTPServer):
    def service_actions(self):
        super().service_actions()
        self.gateway.expire_temporary_chats()

    def process_request_thread(self, request, client_address):
        # Handshake in the worker so a slow or TCP-only client cannot block accept.
        try:
            request.settimeout(15)
            with self.tls.wrap_socket(request, server_side=True) as secured:
                self.finish_request(secured, client_address)
        except (OSError, TimeoutError):
            pass
        finally:
            self.shutdown_request(request)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8443)
    parser.add_argument("--database", type=Path, required=True)
    parser.add_argument("--cert", required=True)
    parser.add_argument("--key", required=True)
    args = parser.parse_args()
    token = os.environ.get("CALCGPT_DEVICE_TOKEN", "")
    if len(token) < 24:
        parser.error("Set CALCGPT_DEVICE_TOKEN to a random token of at least 24 characters")
    os.umask(0o077)
    name = os.environ.get("CALCGPT_PROVIDER", "mock").lower()
    if name not in ("mock", "openai", "claude", "gemini"):
        parser.error("Unknown CALCGPT_PROVIDER")
    try:
        generate = mock_reply if name == "mock" else Provider(
            name, os.environ.get("CALCGPT_MODEL", "")).reply
    except ValueError as error:
        parser.error(str(error))
    gateway = Gateway(args.database, token, generate, "mock" if name == "mock" else os.environ["CALCGPT_MODEL"])
    # An interrupted process must never silently replay a possibly billed request.
    with gateway.connect() as db:
        db.execute("UPDATE requests SET failed=1 WHERE reply IS NULL")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(args.cert, args.key)
    with GatewayServer((args.bind, args.port), RequestHandler) as server:
        server.gateway = gateway
        server.tls = context
        server.serve_forever()


if __name__ == "__main__":
    main()
