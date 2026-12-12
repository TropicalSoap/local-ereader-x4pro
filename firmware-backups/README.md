# X4 Pro firmware backups

Local restore images. `*.bin` files are gitignored and **must stay that way**. A full 16 MB dump can contain NVS Wi-Fi passwords and device identifiers. Keep this folder on disk only.

Git firmware string is `1.6.0-x4pro-r27`. Copy the app image here after that build is flashed. The last on-disk app image is r26.

| File | What |
|---|---|
| `1.6.0-x4pro-r26-firmware.bin` | Latest on-disk app image (flash at `0x10000`) |
| `1.6.0-x4pro-r24-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r23-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r22-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r21-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r20-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r19-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r18-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r17-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r16-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r15-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r14-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r13-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r12-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r11-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r10-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r9-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r8-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r7-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r6-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r5-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r4-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r3-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r2-firmware.bin` | Previous app image |
| `1.6.0-x4pro-r2-bootloader.bin` | Bootloader (only if the chip will not enumerate) |
| `1.6.0-x4pro-r2-partitions.bin` | Partition table |
| `x4pro-full-flash-YYYY-MM-DD.bin` | Whole 16 MB chip dump from a working unit |

## Restore (preferred)

App only, on a Pro that still shows up as USB Serial/JTAG:

```sh
./scripts/flash-app-only.sh /dev/ttyACM0 firmware-backups/1.6.0-x4pro-r24-firmware.bin
```

## Restore (chip looks dead but USB enumerates)

Full dump back onto the chip — last resort, do not unplug:

```sh
esptool --chip esp32s3 --port /dev/ttyACM0 --baud 921600 write_flash 0x0 firmware-backups/x4pro-full-flash-YYYY-MM-DD.bin
```
