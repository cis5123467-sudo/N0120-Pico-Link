import json
import network
import os
import time

PROFILE_PATH = "/calcgpt-wifi.json"
MAX_PROFILES = 8


def load_profiles():
    try:
        with open(PROFILE_PATH) as file:
            return json.load(file)
    except OSError:
        return []


def write_profiles(profiles):
    temporary = PROFILE_PATH + ".tmp"
    with open(temporary, "w") as file:
        json.dump(profiles, file)
    os.rename(temporary, PROFILE_PATH)


def start_profile(wlan, profile):
    wlan.active(True)
    wlan.disconnect()
    wlan.connect(bytes.fromhex(profile[0]), bytes.fromhex(profile[1]))


def wifi_profile_command(command, ssid_hex=""):
    global _wifi_pending, _wifi_autojoin_paused, _wifi_next_attempt
    profiles = load_profiles()
    wlan = network.WLAN(network.STA_IF)
    found = next((profile for profile in profiles if profile[0] == ssid_hex), None)
    if command == 5:
        current = wlan.config("ssid") if wlan.isconnected() else b""
        if isinstance(current, str):
            current = current.encode()
        return [current.hex(), [profile[0] for profile in profiles]]
    if command == 6:
        candidate = globals().get("_wifi_pending")
        if not candidate or not wlan.isconnected():
            return 0
        _wifi_pending = None
        profiles = [profile for profile in profiles if profile[0] != candidate[0]]
        if len(profiles) >= MAX_PROFILES:
            return 0
        write_profiles([candidate] + profiles)
        return 1
    if command == 8 and found:
        write_profiles([profile for profile in profiles if profile != found])
        return 1
    if command == 7 and found:
        _wifi_autojoin_paused = False
        start_profile(wlan, found)
        deadline = time.ticks_add(time.ticks_ms(), 15000)
        while not wlan.isconnected() and time.ticks_diff(deadline, time.ticks_ms()) > 0:
            time.sleep_ms(100)
        return int(wlan.isconnected())
    if command == 9 and profiles and not wlan.isconnected() and not globals().get("_wifi_autojoin_paused"):
        now = time.ticks_ms()
        next_attempt = globals().get("_wifi_next_attempt")
        if next_attempt is None or time.ticks_diff(now, next_attempt) >= 0:
            _wifi_next_attempt = time.ticks_add(now, 30000)
            wlan.active(True)
            visible = {result[0] for result in wlan.scan()}
            for profile in profiles:
                if bytes.fromhex(profile[0]) in visible:
                    start_profile(wlan, profile)
                    break
    return int(wlan.isconnected()) if command == 9 else 0
