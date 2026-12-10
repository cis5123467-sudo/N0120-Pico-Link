# N0120 Pico Link v0.1.9

- **Diagnostics → Reconnect Bridge** restarts the calculator’s USB bridge and waits for the Mac relay to respond.
- **P + Q + Back** uses the same reconnect operation from the Epsilon home screen and built-in apps. P and Q are the two parenthesis keys, as in the existing Epsilon theme shortcuts.
- The centred popup reports progress, success, or a timeout. Press OK, EXE, or Back to dismiss the result.
- The shortcut requires the updated Slot B firmware. Reconnect Bridge is also accessible from the combined app’s Diagnostics menu. The reconnect action keeps the Pico’s Wi-Fi connection and saved profiles in place.

Validation includes a simulated Diagnostics navigation and reconnect response, firmware and app builds, and inspection of the packaged Slot B image. Physical reconnect and keyboard behaviour await calculator testing.
