# ESP32-DAP

[中文](README.md) · [PC-DAP desktop client](https://github.com/makabaka2240/PC-DAP) · [Pinout](docs/hardware/pinout.md) · [Test record](docs/TESTING.md) · [License](LICENSE)

An ESP32-S3 debug probe for SWD programming and debugging, with USB CDC and optional Wi-Fi access to the target UART.

**v0.1.0 is a test build.** The default firmware enables USB only. The USB and wireless configurations have been compiled locally. Hardware compatibility is still unverified.

![SWD, reset and UART wiring](docs/images/wiring.svg)

## USB quick start

1. Use an ESP32-S3 with 16 MiB flash, 80 MHz octal PSRAM and a native USB port. Adjust the partition table and PSRAM settings before building for different hardware.
2. In an ESP-IDF v5.5.4 shell, run the commands below from the project root. Substitute the download port of the probe.

   ```bash
   idf.py build
   idf.py -p /dev/ttyACM0 flash
   ```

   If a USB release ZIP is available, verify its SHA-256 checksum and extract it. With esptool 4.x, run the following from the extracted directory. **The merged image overwrites the partition table, NVS (including stored Wi-Fi settings) and application. Back up first.**

   ```bash
   python -m esptool --chip esp32s3 --port /dev/ttyACM0 write_flash 0x0 firmware/esp32_dap_merged.bin
   ```

3. Connect the native USB port (GPIO19/20) to the PC. Expect CMSIS-DAP HID and a CDC serial port. With the target disconnected, bridge GPIO17 and GPIO18 to test serial loopback at 115200 8N1 with DTR asserted and local echo off. Remove the jumper before connecting a target.
4. Power down before wiring. Use 3.3 V logic, a common ground and separate target power. Connect GPIO15 to SWCLK, GPIO16 to SWDIO and GPIO6 to NRST. Optionally connect GPIO17 to target RX and GPIO18 to target TX.
5. Select CMSIS-DAP HID and SWD in your debugger. Start at 1 MHz. The host tool must support your target and its flash algorithm. USB Bulk, JTAG and SWO are unavailable.

## Optional Wi-Fi

Use `idf.py menuconfig` → **ESP32-DAP** to enable wireless services. Set a unique WPA2 passphrase (8–63 bytes), rebuild and flash. The passphrase is embedded in local configuration and firmware. Keep both private. Connect to `ESP32-DAP-Setup` and visit `http://192.168.4.1/`. The access point stays active after joining a router.

**Use an isolated, trusted network.** HTTP (80), EDAP v1 (3240) and RFC2217 (2217) have no application authentication or TLS. EDAP requires a compatible client such as [PC-DAP](https://github.com/makabaka2240/PC-DAP). When using the prebuilt USB firmware, select wired USB in PC-DAP instead of its default Wi-Fi mode. USB and EDAP share exclusive SWD access. An open CDC port takes priority over RFC2217.

Run `python3 -m unittest discover -s tests -v` with a host C compiler. In an activated ESP-IDF environment, `python scripts/release.py` creates a clean USB-only ZIP and checksum under `dist/`.

Original work is licensed under Apache-2.0. See [third-party notices](THIRD_PARTY_NOTICES.md) and [security guidance](SECURITY.md).
