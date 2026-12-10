"""Translate the calculator's compact chat protocol into Pico HTTPS requests."""

import base64
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import unicodedata

from bench import execute


PICO_SOURCE = Path(__file__).resolve().parents[1] / "pico/pico_client.py"


def display(text):
    text = (text.replace("−", "-").replace("×", "*").replace("÷", "/")
            .replace("’", "'").replace("“", '"').replace("”", '"'))
    text = unicodedata.normalize("NFKD", text).encode("ascii", "replace").decode()
    return "".join(c for c in text if c == "\n" or 32 <= ord(c) < 127)


MATH_SPAN = re.compile(
    r"(?<!\\)(?:\$\$(.+?)\$\$|\\\[(.+?)\\\]|\\\((.+?)\\\)|"
    r"\$(?!\$)([^$\n]+?)(?<!\\)\$)", re.DOTALL
)
MATH_COMMANDS = {
    "times": " * ", "cdot": " * ", "div": " / ", "pm": " +/- ",
    "le": " <= ", "leq": " <= ", "ge": " >= ", "geq": " >= ",
    "ne": " != ", "neq": " != ", "approx": " ~ ", "to": " -> ",
    "rightarrow": " -> ", "infty": "infinity", "pi": "pi",
    "theta": "theta", "alpha": "alpha", "beta": "beta",
    "sin": "sin", "cos": "cos", "tan": "tan", "ln": "ln",
    "log": "log", "lim": "lim", "sum": "sum", "int": "integral ",
    "left": "", "right": "", "quad": " ", "qquad": " ",
}


def math_text(source):
    def group(pos):
        if pos >= len(source) or source[pos] != "{":
            return None
        depth = 1
        end = pos + 1
        while end < len(source) and depth:
            if source[end] == "\\" and source[end+1:end+2] in ("{", "}"):
                end += 2
                continue
            depth += (source[end] == "{") - (source[end] == "}")
            end += 1
        return (math_text(source[pos+1:end-1]), end) if depth == 0 else None

    def operand(value):
        return value if re.fullmatch(r"[A-Za-z]|[0-9]+", value) else f"[{value}]"

    out = []
    pos = 0
    while pos < len(source):
        command = re.match(r"\\([A-Za-z]+|.)", source[pos:]) if source[pos] == "\\" else None
        if command:
            name = command[1]
            end = pos + len(command[0])
            first = group(end)
            if name in ("frac", "dfrac", "tfrac") and first:
                second = group(first[1])
                if second:
                    out.append(f"[{first[0]}]/[{second[0]}]")
                    pos = second[1]
                    continue
            if name in ("sqrt", "text", "mathrm", "mathbf", "operatorname") and first:
                out.append(f"√[{first[0]}]" if name == "sqrt" else first[0])
                pos = first[1]
                continue
            out.append(MATH_COMMANDS.get(name, " " if name in ",;: " else
                                         name if name in ("{", "}", "%", "$") else command[0]))
            pos = end
        elif source[pos] in "^_" and (argument := group(pos+1)):
            out.append(source[pos] + operand(argument[0]))
            pos = argument[1]
        else:
            out.append(source[pos])
            pos += 1
    return re.sub(r"[ \t]+", " ", "".join(out)).strip()


def bracket_roots(text):
    out = []
    stack = []
    pos = 0
    while pos < len(text):
        root = re.match(r"(?:\bsqrt|√)\s*\(", text[pos:]) if text[pos:pos+1] in ("s", "√") else None
        if root and (pos == 0 or not text[pos-1].isalnum() or text[pos] == "√"):
            out.append("√[")
            stack.append("]")
            pos += len(root[0])
            continue
        char = text[pos]
        if char == "(":
            stack.append(")")
        elif char == ")" and stack:
            char = stack.pop()
        out.append(char)
        pos += 1
    return "".join(out)


def display_math(text, mark=False):
    # Strip Markdown emphasis at word boundaries without stripping exponent operators.
    text = re.sub(r"(?<!\w)\*\*(\S(?:[^\n]*?\S)?)\*\*(?!\w)", r"\1", text)
    text = MATH_SPAN.sub(
        lambda match: ("\x1d" if mark else "") +
        math_text(next(value for value in match.groups() if value is not None)) +
        ("\x1e" if mark else ""),
        text,
    )
    text = re.sub(r"(?<=[\w)])\*\*(?=\s*[-+(\w])", "^", text)
    text = re.sub(r"([\^_])\(([^()\n]*)\)", r"\1[\2]", text)
    text = bracket_roots(text)
    # Plain inline fractions such as 3/4 or (x+1)/2.
    operand = r"(?:\([^()\n]+\)|\d+(?:\.\d+)?|[a-zA-Z])"
    text = re.sub(rf"(?<![\w./\[\]-])({operand})\s*/\s*({operand})(?![\w./\[\]-])",
                  lambda m: "/".join("[" + part.removeprefix("(").removesuffix(")") + "]"
                                     for part in m.groups()), text)
    text = re.sub(r"(?<=[\w)])\s*\*(?!\*)\s*(?=[\w(√])", " × ", text)
    for plain, symbol in (("<=", "≤"), (">=", "≥"), ("!=", "≠"), ("+/-", "±")):
        text = text.replace(plain, symbol)
    text = re.sub(r"\bpi\b", "π", text)
    supported = "√×÷π≤≥≠±" + ("\x1d\x1e" if mark else "")
    return "".join(c if c in supported else display(c) for c in text)


def clip_bytes(text, limit):
    return text.encode("utf-8")[:limit].decode("utf-8", "ignore")


def exchange(serial, payload):
    if payload == b"P":
        return b"+Pico ready" if execute(serial, "print(1)\n", 5).strip()=="1" else b"!Pico unavailable"
    if payload == b"W":
        status = execute(serial, "import network\nprint(int(network.WLAN(network.STA_IF).isconnected()))\n", 5)
        return b"+Wi-Fi connected" if status.strip()=="1" else b"!Pico Wi-Fi disconnected"
    host = os.environ.get("CALCGPT_HOST")
    token = os.environ.get("CALCGPT_DEVICE_TOKEN")
    certificate = os.environ.get("CALCGPT_CA_DER")
    if not all((host, token, certificate)):
        return b"!Configure the CalcGPT relay on Mac."
    method, path, body = decode(payload)
    now = datetime.now(timezone.utc)
    rtc = (now.year, now.month, now.day, now.weekday(), now.hour, now.minute, now.second, 0)
    # Keep the stateless HTTP helper in the Pico's REPL globals. A Pico reset
    # clears the helper and makes the next request install it again.
    call = (
        "import binascii,network,json\n"
        "if not network.WLAN(network.STA_IF).isconnected():\n"
        " print(binascii.b2a_base64(b'[503,{\"error\":\"Pico Wi-Fi disconnected\"}]').decode().strip())\n"
        "elif globals().get('_calcgpt_http_version') != 2:\n"
        " print('CALCGPT_HTTP_UNLOADED')\n"
        "else:\n"
        f" s,r=request({host!r},{int(os.environ.get('CALCGPT_PORT', '8443'))},"
        f"{Path(certificate).read_bytes()!r},{token!r},{method!r},{path!r},{body!r})\n"
        " print(binascii.b2a_base64(json.dumps([s,r]).encode()).decode().strip())\n"
    )
    clock = "from machine import RTC\n" + f"RTC().datetime({rtc!r})\n"
    result = execute(serial, call, 38).strip()
    if result == "CALCGPT_HTTP_UNLOADED":
        install = PICO_SOURCE.read_text() + "\n_calcgpt_http_version=2\n"
        result = execute(serial, clock + install + call, 38).strip()
    status, result = json.loads(base64.b64decode(result.rpartition('\n')[2], validate=True))
    return encode(payload[:1], status, result)


def decode(payload):
    command, *fields = payload.decode("utf-8").split("\n", 3)
    if command == "B" and not fields:
        return "GET", "/bootstrap", None
    if command == "G" and not fields:
        return "GET", "/health", None
    if command == "L" and len(fields) == 1 and fields[0].isdigit():
        return "GET", "/chats?offset=" + fields[0], None
    if command == "N" and len(fields) == 1 and re.fullmatch(r"[0-9a-f]{16}", fields[0]):
        return "POST", "/chats", {"request": fields[0]}
    if fields and re.fullmatch(r"[0-9a-f]{16}", fields[0]):
        if command == "X" and len(fields) == 1:
            return "POST", "/temporary/close", {"session": fields[0]}
        if command in ("T0", "T1", "T2") and len(fields) == 3:
            return "POST", "/temporary/send", {
                "session": fields[0], "request": fields[1], "text": fields[2],
                "answer_length": ("short", "worked_steps", "full")[int(command[1])],
            }
    if not fields or not re.fullmatch(r"[0-9a-f]{32}", fields[0]):
        raise ValueError("Invalid chat ID")
    chat = fields[0]
    if command in ("A", "O") and len(fields) == 1:
        return "POST", "/open" if command == "O" else "/active", {"chat": chat}
    if command == "H" and len(fields) == 2 and fields[1].isdigit():
        return "GET", "/messages/" + chat + ("?before=" + fields[1] if fields[1] != "0" else ""), None
    if command in ("S", "S0", "S1", "S2") and len(fields) == 3:
        body = {"chat": chat, "request": fields[1], "text": fields[2]}
        if command != "S":
            body["answer_length"] = ("short", "worked_steps", "full")[int(command[1])]
        return "POST", "/send", body
    raise ValueError("Invalid chat request")


def encode(command, status, result):
    if status == 202:
        return b"?Waiting for reply"
    if status >= 400:
        return ("!" + display(result.get("error", "Gateway error")))[:200].encode()
    if command == b"G":
        if result.get("ok") is not True:
            return b"!Gateway unavailable"
        return ("+" + display(result.get("model", "")).replace("\n", " ")[:42]).encode("ascii")
    if command == b"L":
        rows = [result.get("active") or "-"]
        rows.extend(c["id"] + " " + display(c["title"]).replace("\n", " ")[:40]
                    for c in result["chats"])
        text = "\n".join(rows)
    elif command in (b"H", b"B", b"O"):
        messages = result["messages"]
        text = str(messages[0]["id"] if messages else 0) + "\n"
        text += "\n\n".join(("You" if m["role"] == "user" else "Assistant") + "\n" +
                             clip_bytes(display_math(m["text"], mark=True) if m["role"] == "assistant" else display(m["text"]), 900) for m in messages)
        if command != b"H":
            model = display(result.get("model", "")).replace("\n", " ")[:42]
            text = f"{model}\n{result['id'] or '-'}\n{text}"
    elif command in (b"S", b"T"):
        text = clip_bytes(display_math(result["reply"], mark=True), 3400)
    elif command == b"X":
        text = "Closed" if result.get("closed") else "Unknown close status"
    else:
        text = result["id"]
    return ("+" + text).encode()
