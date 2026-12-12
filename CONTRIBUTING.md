# Contributing

This repository is the **X4 Pro fork** of CrossPoint Reader. Issues and PRs here should be about this fork: Pro hardware, sleep/wake, crash reports, highlights, Orbit, and keeping upstream merges from breaking those.

For general CrossPoint features (new devices, i18n, the core EPUB engine as used on X3/X4), prefer [upstream](https://github.com/crosspoint-reader/crosspoint-reader).

## First time

1. Read [README.md](README.md) and [MASTER_PLAN.md](MASTER_PLAN.md).
2. Follow [docs/contributing/getting-started.md](docs/contributing/getting-started.md).
3. Be respectful. [GOVERNANCE.md](GOVERNANCE.md) is the community bar.

## Pull requests

Use the PR template. Default branch is `main`. Default PlatformIO env is `x4pro` (ESP32-S3, app-only upload).

```sh
./bin/clang-format-fix
pio check -e x4pro
pio run -e x4pro
```

If you touch `freeink-sdk/`, `lib/hal/`, the bootloader, OTA, or recovery code, say so in the PR — those paths can brick a Pro.

## What not to commit

- `firmware-backups/*.bin` (full dumps can contain Wi-Fi passwords)
- `NOTES.local.md` / anything matching `*.local*`
- API keys, tokens, or `platformio.local.ini`

See [docs/local-notes.example.md](docs/local-notes.example.md) for where personal device notes go.

## Security

Do not file vulnerabilities as public issues. See [SECURITY.md](SECURITY.md).
