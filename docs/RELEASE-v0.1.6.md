# N0120 Pico Link v0.1.6

- Bundles the Slot B firmware with Pico Link, Manage Wi-Fi and the latest CalcGPT app.
- Uses single-packet USB reads and chunked replies. CalcGPT starts software USB recovery after 1.2 seconds for an unread send.
- Adds numbered maths prompt templates, a draft cursor, saved chats and model selection through gateway configuration.
- Displays roots as √[x], fractions as [a]/[b], and simple powers as superscripts with the matching relay formatter.
- Includes a checksum for the full Slot B DFU. The firmware starts with N0120 Pico Link branding. The release package passed structural verification.
