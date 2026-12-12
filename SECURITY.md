# Security policy

Please **do not** open a public GitHub issue for a vulnerability in this firmware (OTA, web server, USB, storage, crash dumps, or anything that could brick or expose a device).

## How to report

Email or message the maintainer privately: [@TropicalSoap](https://github.com/TropicalSoap).

Include:

- Affected build string (e.g. `1.6.0-x4pro-r8`) and device (X4 Pro unless otherwise)
- What an attacker would need (physical USB, same Wi-Fi, SD card, …)
- Steps to reproduce, or a proof of concept that does **not** include exploit payloads aimed at other people's devices

You should hear back within a few days. Please give us time to patch and, if needed, cut a release before posting publicly.

## Please do not

- File a public issue, discussion, or PR that includes a working exploit
- Commit full 16 MB flash dumps — they can contain NVS Wi-Fi passwords and device identifiers (`firmware-backups/*.bin` is gitignored on purpose)
- Point Settings → Check for updates at a random GitHub repo without reviewing the firmware

## Scope

This fork is based on [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). If the issue is in unchanged upstream code, we still want the private report here so we can patch the fork; we will also help get it to upstream maintainers.

The on-device web server has no authentication. Treat it as a trusted-network tool, not something to expose to the internet.
