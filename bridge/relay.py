#!/usr/bin/env python3
"""Relay a fresh Pico Link ping between custom Epsilon and a USB MicroPython Pico."""

import argparse
import glob
import json
import os
import struct
import time
import termios
from pathlib import Path

import usb.core
import usb.util

from bench import execute
from chat_transport import exchange as chat_exchange

VID, PID = 0x0483, 0xA292
READ = 0x60
REPLY = 0x61
QUEUED_OR_SENT = (3, 4)


def link_status(device):
    payload = bytes(device.ctrl_transfer(0xC0, READ, 0, 0, 9, timeout=500))
    if len(payload) != 9 or payload[:4] != b"PCL1" or payload[4] > 5:
        raise ValueError("USB device did not identify itself as Pico Link")
    return payload[4], struct.unpack_from("<I", payload, 5)[0]


def pico_reply(nonce, serial):
    encoded = f"{nonce:08X}"
    console = f"print('PONG ' + {encoded!r})\n"
    if execute(serial, console, 4).strip() != "PONG " + encoded:
        raise RuntimeError("Pico returned a different ping token")
    return struct.pack("<I", nonce)


# Requests with an empty SSID reserve one byte for control operations.
# Every control reply is one byte so it uses the join acknowledgement path.
WIFI_CONTROL = {
    1: """import network
print(int(network.WLAN(network.STA_IF).isconnected()))
""",
    2: """import network
w=network.WLAN(network.STA_IF)
if w.active():
    w.disconnect()
    w.active(False)
_wifi_autojoin_paused=True
_wifi_session=None
print(int(not w.isconnected()))
""",
    3: """import network, socket, struct, time
def ping():
    if not network.WLAN(network.STA_IF).isconnected():
        return 251
    host='1.1.1.1'
    token=time.ticks_us() & 0xffffffff
    packet=struct.pack('!BBHI',8,0,0,token)+b'NumWorks'
    total=sum((packet[i]<<8)+packet[i+1] for i in range(0,len(packet),2))
    total=(total&0xffff)+(total>>16)
    total=(total&0xffff)+(total>>16)
    packet=packet[:2]+struct.pack('!H',~total&0xffff)+packet[4:]
    s=socket.socket(socket.AF_INET,socket.SOCK_RAW,1)
    try:
        start=time.ticks_ms()
        s.sendto(packet,(host,0))
        while True:
            remaining=2500-time.ticks_diff(time.ticks_ms(),start)
            if remaining<=0:
                return 250
            s.settimeout(remaining/1000)
            try:
                data,peer=s.recvfrom(128)
            except OSError:
                return 250
            offset=(data[0]&15)*4 if data and data[0]>>4==4 else 0
            if peer[0]==host and data[offset:offset+2]==b'\\x00\\x00' and data[offset+4:]==packet[4:]:
                return min(249,(time.ticks_diff(time.ticks_ms(),start)+5)//10)
    finally:
        s.close()
try:
    print(ping())
except (OSError,ValueError):
    print(252)
""",
}


WIFI_DETAILS = """import network,time,json
w=network.WLAN(network.STA_IF)
if not w.isconnected():
    _wifi_session=None
    print('null')
else:
    ssid=w.config('ssid')
    if isinstance(ssid,bytes):
        ssid=ssid.decode()
    ip=w.ifconfig()[0]
    now=time.ticks_ms()
    old=globals().get('_wifi_session')
    age=old[3]+max(0,time.ticks_diff(now,old[2])) if old and old[:2]==(ssid,ip) else 0
    _wifi_session=(ssid,ip,now,age)
    print(json.dumps([ssid,ip,age//1000]))
"""


def read_request(device):
    try:
        head = bytes(device.ctrl_transfer(0xC0, 0x68, 0, 0, 60, timeout=350))
    except usb.core.USBError as error:
        if error.errno != 32 and error.backend_error_code != -9:
            raise
        head = b""
    if head == b"I":
        return b""
    if len(head) >= 5 and head[:1] in (b"C", b"W"):
        size = head[4]
        generation = int.from_bytes(head[2:4], "little")
        payload = bytearray(head[5:])
        while len(payload) < size:
            remaining = min(60, size - len(payload))
            part = bytes(device.ctrl_transfer(
                0xC0, 0x68, len(payload), generation, remaining, timeout=800))
            if len(part) != remaining:
                raise ValueError("Incomplete CalcGPT USB request")
            payload.extend(part)
        return head[:5] + payload
    return bytes(device.ctrl_transfer(0xC0, 0x62, 0, 0, 253, timeout=800))


WIFI_PROFILES = (Path(__file__).resolve().parent.parent / "pico/wifi_profiles.py").read_text()


def wifi_profiles(serial, command, ssid=b""):
    call = f"wifi_profile_command({command}, {ssid.hex()!r})"
    timeout = 20 if command == 7 else 8
    probe = f"print(json.dumps({call}) if 'wifi_profile_command' in globals() else 'unloaded')\n"
    result = execute(serial, probe, timeout).strip()
    if result == "unloaded":
        result = execute(serial, WIFI_PROFILES + f"\nprint(json.dumps({call}))\n", timeout)
    return json.loads(result)


def connection_health(serial):
    if serial is None:
        return b"+1200"
    results = bytearray(b"+1000")
    for index, command in enumerate((b"P", b"W", b"G"), 2):
        try:
            passed = chat_exchange(serial, command).startswith(b"+")
        except (OSError, RuntimeError, TimeoutError, ValueError, termios.error):
            passed = False
        results[index] = ord("1" if passed else "2")
        if not passed:
            break
    return bytes(results)


def wifi_operation(device, serial, pending=None):
    request = read_request(device)
    if len(request) < 5 or request[:1] not in (b"W", b"C") or len(request) != 5 + request[4]:
        return
    action = request[1]
    if serial is None and action != 3:
        return
    generation = int.from_bytes(request[2:4], "little")
    is_control = action == 2 and len(request) >= 7 and request[5] == 0
    command = request[6] if is_control else 0
    is_details = command in (4, 5)
    if pending is not None and (action not in (2, 3) or is_details) and pending:
        pending.clear()
    if action == 2 and not is_details and pending is not None and pending.get("generation") == generation:
        # The preceding append may have reached the device even if its ACK was lost.
        try:
            device.ctrl_transfer(0x40, 0x64, 1, generation, b"", timeout=1500)
            pending.clear()
            print("Wi-Fi join result delivered after USB retry", flush=True)
            return
        except usb.core.USBError as error:
            if error.errno != 32:  # A stall means the response byte is still missing.
                raise
        response = pending["response"]
    elif action == 3:
        if pending is not None and pending.get("chat_generation") == generation:
            response = pending["response"]
        else:
            try:
                payload = request[5:]
                if payload == b"D":
                    response = connection_health(serial)
                elif serial is None:
                    response = b"!Pico disconnected. Retry with EXE."
                else:
                    response = chat_exchange(serial, payload)
            except (OSError, RuntimeError, TimeoutError, ValueError, termios.error) as error:
                print(f"CalcGPT request failed ({type(error).__name__})", flush=True)
                response = b"!Pico or gateway unavailable. Retry with EXE."
            if pending is not None:
                pending.clear()
                pending.update(chat_generation=generation, response=response)
        if request[:1] == b"C":
            for offset in range(0, len(response), 56):
                device.ctrl_transfer(0x40, 0x67, offset, generation,
                                     response[offset:offset+56], timeout=800)
            device.ctrl_transfer(0x40, 0x64, len(response), generation, b"", timeout=800)
            if pending is not None:
                pending.clear()
            print(f"CalcGPT reply delivered ({len(response)} bytes)", flush=True)
            return
        for offset in range(0, len(response) - 1, 2):
            value = response[offset] | response[offset + 1] << 8
            device.ctrl_transfer(0x40, 0x66, value, generation, b"", timeout=1500)
        if len(response) & 1:
            device.ctrl_transfer(0x40, 0x63, response[-1], generation, b"", timeout=1500)
        device.ctrl_transfer(0x40, 0x64, len(response), generation, b"", timeout=1500)
        return
    elif action == 1:
        source = """import network, json
w = network.WLAN(network.STA_IF)
w.active(True)
print(json.dumps(list(dict.fromkeys(r[0].hex() for r in w.scan() if r[0]))[:12]))
"""
        try:
            names = [bytes.fromhex(value) for value in json.loads(execute(serial, source, 12))]
            response = b"".join(name[:32] + b"\0" for name in names) or b"\0"
        except (ValueError, RuntimeError, TimeoutError):
            response = b"\0"
    elif command == 4:
        try:
            details = json.loads(execute(serial, WIFI_DETAILS, 5))
            if details is None:
                response = b"\0"
            else:
                ssid, ip, age = details
                name = "".join(c if 32 <= ord(c) < 127 else "?" for c in ssid)[:32]
                seconds = min(age, 35999999)
                duration = f"{seconds//3600}h {seconds//60%60:02d}m {seconds%60:02d}s"
                response = b"\1" + f"{name}\n{ip}\n{duration}".encode("ascii")
        except (OSError, RuntimeError, TimeoutError, ValueError, TypeError):
            response = b"\xfc"
    elif 5 <= command <= 8:
        try:
            result = wifi_profiles(serial, command, request[7:])
            if command == 5:
                current, profiles = result
                response = b"\x01" + b"".join(
                    bytes([1 if profile == current else 2]) + bytes.fromhex(profile) + b"\0"
                    for profile in profiles
                )
            else:
                response = bytes([int(result)])
        except (OSError, RuntimeError, TimeoutError, ValueError, TypeError, termios.error):
            response = b"\xfc"
    elif is_control:
        source = WIFI_CONTROL.get(request[6])
        try:
            response = bytes([int(execute(serial, source, 8))]) if source else b"\xfc"
        except (OSError, RuntimeError, TimeoutError, ValueError, termios.error) as error:
            print(f"Wi-Fi control {request[6]} failed on Pico ({type(error).__name__})", flush=True)
            response = b"\xfc"
    elif action == 2:
        payload = request[5:]
        ssid, sep, password = payload.partition(b"\0")
        if not sep or not 1 <= len(ssid) <= 32 or len(password) > 64:
            response = b"\0"
        else:
            print("Wi-Fi join request received", flush=True)
            source = f"""import network, time
w = network.WLAN(network.STA_IF)
w.active(True)
try:
    w.disconnect()
    _wifi_session=None
    _wifi_pending=None
    _wifi_autojoin_paused=False
    _wifi_next_attempt=time.ticks_add(time.ticks_ms(), 30000)
    w.connect({ssid!r}, {password!r})
    deadline = time.ticks_add(time.ticks_ms(), 15000)
    while not w.isconnected() and w.status() >= 0 and time.ticks_diff(deadline, time.ticks_ms()) > 0:
        time.sleep_ms(100)
    connected = w.isconnected()
    if connected:
        _wifi_pending=({ssid.hex()!r}, {password.hex()!r})
    print(int(connected))
except OSError:
    print(0)
"""
            try:
                response = bytes([execute(serial, source, 20).strip() == "1"])
            except (RuntimeError, TimeoutError):
                response = b"\0"
    else:
        return
    if action == 2 and not is_details and pending is not None:
        pending.update(generation=generation, response=response)
    for byte in response:
        device.ctrl_transfer(0x40, 0x63, byte, generation, b"", timeout=1500)
    device.ctrl_transfer(0x40, 0x64, len(response), generation, b"", timeout=1500)
    if action == 2:
        if pending is not None:
            pending.clear()
        if is_control and not is_details:
            print(f"Wi-Fi control {request[6]} delivered: {response[0]}", flush=True)
        elif not is_control:
            print("Wi-Fi join result delivered: " + ("connected" if response == b"\x01" else "failed"), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pico-port", help="Pico USB serial path (auto-detected if unique)")
    parser.add_argument("--once", action="store_true", help="Exit after one confirmed response")
    parser.add_argument("--setup-reply", action="store_true", help="Use the revised zero-length reply request")
    parser.add_argument("--wifi", action="store_true", help="Enable Wi-Fi Setup on compatible firmware")
    args = parser.parse_args()
    while True:
        ports = [args.pico_port] if args.pico_port else glob.glob("/dev/cu.usbmodem*")
        if len(ports) == 1:
            try:
                serial = os.open(ports[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            except OSError:
                pass
            else:
                try:
                    return run_relay(args, serial, ports[0])
                except (OSError, termios.error):
                    print("Pico USB disconnected; waiting to reconnect", flush=True)
                finally:
                    os.close(serial)
        if args.wifi:
            device = usb.core.find(idVendor=VID, idProduct=PID)
            if device is not None:
                try:
                    wifi_operation(device, None)
                    device.ctrl_transfer(0x40, 0x65, 0, 0, b"", timeout=500)
                except usb.core.USBError:
                    pass
                finally:
                    usb.util.dispose_resources(device)
        time.sleep(1)


def run_relay(args, serial, port):
    print("Waiting for Pico Link to open on the NumWorks", flush=True)
    pending = {}
    next_status = 0
    active_address = None
    while True:
        if not os.path.exists(port):
            raise OSError("Pico port disappeared")
        termios.tcgetattr(serial)
        device = usb.core.find(idVendor=VID, idProduct=PID)
        if device is not None:
            if device.address != active_address:
                active_address = device.address
                next_status = 0
            try:
                if args.wifi:
                    try:
                        wifi_operation(device, serial, pending)
                    except usb.core.USBError as error:
                        if error.errno != 32:
                            print(f"USB mailbox error: errno={error.errno}, backend={error.backend_error_code}", flush=True)
                            # Rediscover the calculator after a failed mailbox read.
                            time.sleep(0.03)
                            continue
                if args.wifi and time.monotonic() >= next_status:
                    next_status = time.monotonic() + 5
                    try:
                        status = 1 + int(wifi_profiles(serial, 9))
                    except (OSError, RuntimeError, TimeoutError, ValueError, termios.error):
                        status = 0
                    try:
                        device.ctrl_transfer(0x40, 0x65, status, 0, b"", timeout=1500)
                    except usb.core.USBError:
                        # Older calculator firmware has no background status endpoint.
                        pass
                state, nonce = link_status(device)
                if state in QUEUED_OR_SENT and nonce:
                    response = pico_reply(nonce, serial)
                    state, current_nonce = link_status(device)
                    if state == 4 and current_nonce == nonce:
                        if args.setup_reply:
                            device.ctrl_transfer(0x40, REPLY, nonce & 0xffff, nonce >> 16, b"", timeout=500)
                        else:
                            device.ctrl_transfer(0x40, REPLY, 0, 0, response, timeout=500)
                        result = link_status(device)
                        if result == (5, 0):
                            print(f"Pico replied PONG {nonce:08X}", flush=True)
                            if args.once:
                                return
                        else:
                            print(f"Reply not confirmed for {nonce:08X}: status {result}", flush=True)
                            time.sleep(0.2)
            except usb.core.USBError:
                # Disconnect/re-enumeration is normal when leaving the app.
                pass
            except (RuntimeError, TimeoutError, ValueError, OSError, termios.error) as error:
                print(f"Relay will retry: {error}", flush=True)
            finally:
                usb.util.dispose_resources(device)
        else:
            active_address = None
            pending.clear()
        time.sleep(0.04 if device is None else 0.1)


if __name__ == "__main__":
    main()
