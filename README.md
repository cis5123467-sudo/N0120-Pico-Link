# N0120 Pico Link

A NumWorks N0120 Slot B firmware project that connects the calculator to a Raspberry Pi Pico 2 W through a Mac. It includes **Pico Link**, **Manage Wi-Fi**, and **CalcGPT**.

## How it works

```text
NumWorks N0120 <-- USB --> Mac relay <-- USB --> Pico 2 W
                                                   |
                                            Wi-Fi and HTTPS
                                                   |
                                     CalcGPT gateway on the Mac
                                                   |
                                        Configured AI provider
```

Both devices connect to the Mac over USB. The Pico makes HTTPS requests over its Wi-Fi connection. The Mac gateway stores chats and sends model requests to OpenAI, Claude or Gemini. Provider keys stay on the Mac. Mock mode exercises the chat workflow without a provider key.

## Calculator apps

| App | What it does |
| --- | --- |
| Pico Link | Press OK to test the USB relay and look for a PONG reply. |
| Manage Wi-Fi | Scan, join and disconnect networks. Shows SSID, IPv4 address and observed connection duration. EXE pings 1.1.1.1 when connected. |
| CalcGPT | Compose prompts, select saved chats using VAR and send with EXE. Uses the gateway's selected model, keeps conversation context and renders common maths notation. |

CalcGPT supports native Shift and Alpha input, a Toolbox keyboard and numbered maths prompt menus on Shift+1–6. Left/Right moves the draft cursor. Up loads older messages when you reach the top of the transcript. The apps use the shared Epsilon status where available. CalcGPT is disabled in exam mode.

## Install and run

Use an **N0120 with a compatible LibreCalc bootloader** and a **Pico 2 W running MicroPython**. Back up Slot B before installing. From the LibreCalc bootloader, select DFU and install the Slot B release. Boot Slot B, run the Mac relay and gateway, and use Manage Wi-Fi to join a network that can reach the Mac. See the [setup guide](docs/SETUP.md) for commands and configuration.

## Source map

| Path | Contents |
| --- | --- |
| `calculator/` | CalcGPT app source, icon and maths templates |
| `bridge/` | Mac relay, serial transport, Pico Link and Manage Wi-Fi sources, firmware interface and USB regression tests |
| `gateway/` | Authenticated HTTPS server, SQLite chat storage and provider adapters |
| `pico/` | MicroPython HTTPS client executed by the relay |
| `os/epsilon-numai/` | Active Epsilon-derived firmware source and N0120 integration |
| `docs/` | Setup, architecture decisions and release notes |

The configured API key, device token, TLS private key, chat database, logs, build caches and device backups belong in local ignored directories. Release images are distributed as GitHub Release assets.

## Credits

Inspired by [elaralia/N0120-Claude](https://github.com/elaralia/N0120-Claude), particularly its Pico bridge concept. The base OS is [NumAI OS](https://github.com/cis5123467-sudo/numai-os), which builds on NumWorks Epsilon and Salty-OS. This project also draws on the Tel Aviv OS work. The bundled firmware source retains upstream attribution and licence notices.
