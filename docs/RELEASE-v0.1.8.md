# N0120 Pico Link v0.1.8

This build targets the N0120 with the project's Epsilon 26.4.0 Slot B firmware. The full Slot B DFU includes the firmware, the unified Pico Link app, and the separate NumAI × CalcGPT build in the reserved Calculation app area. The Mac relay and gateway should run this version for the new commands.

## Calculator changes

- **Diagnostics** opens Connection Health, Ping Pico, and Connection Log. Press OK in Connection Health to check the Mac relay, Pico, Wi-Fi, and gateway in order.
- **Manage Wi-Fi** asks whether to save a network after a successful join. Press VAR to show saved networks. OK connects, Left opens the Forget confirmation, and Back returns. The Pico stores the profiles locally. Disconnect pauses automatic reconnection until a manual join or Pico restart.
- **Show Wi-Fi Icon** in Epsilon Settings controls the shared header icon and defaults to on. The USB-disconnected indicator remains available with the Wi-Fi icon hidden.
- **CalcGPT** saves one unsent draft and cursor position for the current chat. Switching chats clears the draft. Shift+1–8 opens the expanded generic maths prompt menus. The Probability menu includes editable nCr, nPr, factorial, and binomial inserts. Shift+9 selects Short, Worked steps, or Full explanation for the next reply.
- **NumAI × CalcGPT** keeps the NumAI app name for the Calculation tile. Press Shift+OK from a result, Equations and CAS, or course reading to open Ask CalcGPT. Choose an action, review the prefilled prompt, and press EXE when ready to send. Back returns to the NumAI screen. An offline handoff still opens the composer with the prompt ready for manual sending after reconnecting.

## Validation

The firmware and both NWA files built locally. The package was linked for the N0120 Slot B flash and RAM layout, then unpacked to verify its regions and checksums. Local tests covered Diagnostics navigation, Connection Health results, the reply-format protocol, USB chat transport, and saved profiles with a simulated wireless interface. Physical boot, Calculation tile loading, Pico reconnection, and end-to-end handoff still need device verification.
