# Setup and maintenance

## Hardware and flash

Connect the N0120 and Pico 2 W to the Mac with data-capable USB cables. Put the calculator in the LibreCalc bootloader's DFU mode. The release image writes the firmware and three app sectors in Slot B. It is not a stock Epsilon update file.

```sh
dfu-util -l
dfu-util -d 0483:a291 -a 0 -D N0120-Pico-Link-v0.1.6-slot-b.dfu
```

Verify the image with `shasum -a 256 -c SHA256SUMS.txt` before writing. Boot Slot B and open Pico Link to confirm a PONG before testing CalcGPT.

## Gateway

Copy `gateway/.env.example` to `gateway/.env`. Start with the mock provider. For live use, set the provider, its exact model ID and corresponding key. Use a separate random device token in `local/device.env`. Set `CALCGPT_HOST` to the Mac's reachable LAN address and `CALCGPT_PORT` to 8443. Use a TLS certificate valid for that address and export its public certificate in DER form for the Pico. Keep private configuration files readable only by your account.

For a local test, create a self-signed certificate for the Mac's LAN IP
with OpenSSL. Run from the repository root.

```sh
umask 077
mkdir -p local
ip=$(ipconfig getifaddr en0)
test -n "$ip"
printf 'CALCGPT_HOST=%s\nCALCGPT_PORT=8443\nCALCGPT_DEVICE_TOKEN=%s\n' \
  "$ip" "$(openssl rand -hex 32)" > local/device.env
openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 \
  -nodes -days 365 -subj "/CN=$ip" -addext "subjectAltName=IP:$ip" \
  -keyout local/gateway.key -out local/gateway.pem
openssl x509 -in local/gateway.pem -outform der -out local/gateway.der
```


```sh
set -a
. gateway/.env
. local/device.env
set +a
python3 gateway/server.py --bind "$CALCGPT_HOST" --port "$CALCGPT_PORT" \
  --database local/chats.db --cert local/gateway.pem --key local/gateway.key
```

The gateway provides authenticated health, chat-list, transcript, active-chat and send endpoints. Request IDs prevent duplicate model calls on retries. Chat context is compacted for the provider while full transcripts remain in SQLite.

## Mac relay

Install PyUSB and libusb for the Python runtime you use. Load device settings without loading provider credentials into the relay.

```sh
set -a
. local/device.env
set +a
export CALCGPT_CA_DER="$PWD/local/gateway.der"
python3 -u bridge/relay.py --setup-reply --wifi
```

The relay discovers a unique USB modem port and waits for it to return after unplugging. Use `--pico-port` when multiple devices expose serial ports. For persistent operation, run this command as a user LaunchAgent with KeepAlive. On macOS, place its runtime under Application Support if the service cannot access Downloads.

## Development

Use ARM GCC and nwlink. Set `NWLINK` and `EADK_INCLUDE` explicitly on a fresh checkout. Run `sh build-calculator.sh` and `sh bridge/build-app.sh` to build the calculator apps. The Epsilon build target is `userland.onboarding.allow3rdparty.B.dfu` with `PLATFORM=n0120`, from `os/epsilon-numai/epsilon`. The full local packager expects the matching baseline kernel image and all three app artifacts under `artifacts/`. Run it from the enclosing workspace as `python3 calcgpt/package-slot-b.py`. Upstream firmware and toolchain inputs must match the target build.

Run the USB regression with `PYTHONPATH=bridge python3 bridge/tests/test_chat_usb_request.py` after installing PyUSB. The test exercises long request reassembly through the relay.

If CalcGPT cannot load chats, check Pico Link first, then the Pico's Wi-Fi/IP, then gateway reachability. The Pico must trust the gateway certificate and be able to reach the Mac's LAN IP. The relay syncs the Pico clock before HTTPS.
