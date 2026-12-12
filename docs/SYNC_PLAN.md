# Phone <-> e-reader sync: protocol and architecture

This is the shared design for syncing between the Xteink X4 Pro firmware
([local-ereader-x4pro](https://github.com/TropicalSoap/local-ereader-x4pro)) and its companion Android app
([local-ereader-android](https://github.com/TropicalSoap/local-ereader-android)).

The two projects keep this document in sync. Anything that touches both sides is agreed here first.
Status: under active development. Both sides implement the wire format below; end-to-end behaviour on real
hardware is still being verified, so treat details as subject to change.

## Principles
- **Own your books and own your sync.** No third-party or hosted sync server. Sync is direct phone-to-reader
  over Bluetooth Low Energy (BLE), and/or a server you run yourself (KOReader sync protocol, optional).
- **Never silently move a reading spot backward** on either device. If the two spots disagree, keep the
  further one, or ask.
- **Local files are the data.** Both sides keep plain, readable files locally (a "vault"). No cloud, no export step.
- Reader-neutral: the book id and progress format work for any KOReader-compatible reader.

## What syncs
| What | Transport |
|---|---|
| Reading spot | BLE (see Wire protocol). The KOReader sync client also exists in the firmware (`lib/KOReaderSync`) as an optional self-hosted path. |
| Goals, goal progress, daily chunks, streaks, rewards | Same BLE link and the same vault files |
| Highlights, notes, bookmarks | Same BLE link and the same vault files |
| Book files | Not over BLE (too slow). Use USB Drive mode or Wi-Fi file transfer. |

## Security notes
- The reader's optional KOReader sync client does not verify the server certificate (`setInsecure`) and stores its
  credentials only lightly obfuscated. Do not call that path secure.
- BLE: all characteristics require encryption with MITM protection, and only bonded links are served.

## Shared UI vocabulary and math
Both devices use the Aurelius visual system: high-contrast, monospace HUD labels (`AURELIUS // LABEL`).
- Vocabulary: `Continue reading`, `Library` (`All / Reading / Unread / Finished`), `Goals` (off by default, up to 10 books),
  `Highlights`, `Streak`, `Pair phone` / `Pair e-reader`, `Synced Xm ago`.
- `pct` is the shared progress truth. Furthest spot wins and never moves backward.
- Daily chunks count `1000 chars = 1 page`, with identical `start% -> target%` boundaries, so both devices
  reach "chunk done" at the same spot.
- Progress readout: `Ch X of N · NN% · ~Nm left` (250 words per minute).
- Streak is derived from `days.jsonl`, never stored.
- Jump prompts name a percent, never a page (page layout differs by device): `Phone is at NN% - jump?`.
- Pairing shows the same 60 s numeric-code copy on both screens.

## Local data format (the vault)
- Folder: `/.crosspoint/sync/` on the reader's SD card; the same file set in the Android app's local storage.
- Every file starts with `"v":1`.
- Whole-file JSON: `meta.json` (device name, per-device counter `n`, last `n` seen from each other device) and
  `goals.json` (up to 10 goals with a `deleted` marker; highest `n` wins).
- One record per line (JSONL):
  - `books.jsonl`: id (32-char lowercase KOReader partial MD5), title, author, local path, size, pct, upd, by, n.
  - `spots.jsonl`: one per book; furthest percentage wins, never backward.
  - `days.jsonl`: one per date and device with pages; each device writes only its own lines; the daily total is the sum.
  - `chunks.jsonl`: one per goal and date.
  - `rewards.jsonl`: add-only with ids; merge keeps the union.
- Newest edit is decided by the per-device counter `n`. `upd` (UTC seconds) is only a hint because the reader's clock can be unset.
- Reader limits: whole-file JSON at most 8 KB and parsed only with Bluetooth off; JSONL lines at most 512 bytes,
  read line by line; records over BLE at most 2 KB, buffered to `.tmp` and committed after Bluetooth is released.
  Saves use temp file, backup, then rename with rollback.
- The vault folder is hidden and is not browsable over the reader's Wi-Fi file sharing.

### Reader-neutral spots
- Book id is the KOReader partial-MD5 doc id (32 hex, lowercase), so any KOReader-based reader matches books without renaming.
- `pct` (0..1, 4 decimals) is the cross-device truth and alone decides furthest-wins.
- A `spots.jsonl` line is `{"v":1,"id","pct","upd","by","n","loc"}`. `loc` is an optional list of device-native exact
  spots, each `{"k":kind,"x":value}`, at most one per kind: `xpointer` (KOReader/CrossPoint
  `/body/DocFragment[N]/body/p[M]` style), `cfi` (EPUB CFI), or `page` (`"<page>/<count>"`, informational only).
- A device ignores kinds it does not understand and keeps them unchanged when it rewrites the line. Each `x` is at most
  96 bytes. A longer `xpointer` is trimmed to the `/body/DocFragment[N]/body/p[M]` form.
- In the short form, `M` counts every `<p>` in that chapter's body in document order, at any depth, starting at 1.
  `pageInSection` and page numbers are hints only.
- TXT/XTC books have no xpointer: the reader sends `/body/DocFragment[1]/body/p[1]` with `pageInSection` set to the page
  number and writes only the `page` kind. For these books `pct` is the truth and a phone must never answer with a
  spot that would move the reader backward.

## Wire protocol (BLE)
- Roles: the reader is the BLE central; the phone is the peripheral and GATT server (an Android foreground service of
  type `connectedDevice`, paired through CompanionDeviceManager).
- Service UUID `7e4a0001-5b9c-4c3f-9d72-4e2b8c1f0a00`.
  - `spot_push` `7e4a0002-5b9c-4c3f-9d72-4e2b8c1f0a00` (reader writes its spot)
  - `spot_query` `7e4a0003-5b9c-4c3f-9d72-4e2b8c1f0a00` (reader writes a doc id)
  - `spot_result` `7e4a0004-5b9c-4c3f-9d72-4e2b8c1f0a00` (phone answers by notify or read)
- Pairing: LE Secure Connections with numeric comparison. The reader's "Pair phone" mode advertises for about 60 s
  (only the sync service UUID and its name, with no GATT service until bonded); the phone pairs through
  CompanionDeviceManager and the code is shown on both screens. After bonding, the reader connects as central.
- Framing: `0x01` + UTF-8 JSON for a single frame; `0x81`, seq, total, JSON slice for larger messages (max 64 KB).
  Negotiate MTU 247+ and use write-with-response.
- Spot JSON: `{docId, progress, percentage, spineIndex, pageInSection, timestamp, device, deviceId, counter}`.
  Query: `{"docId":...}`. Result adds `status` (`ok` or `not_found`) and `phoneAhead`.
  Furthest spot is decided by percentage, not timestamp.
- Reader progress string: `/body/DocFragment[spine+1]/body/p[para]`, plus `spineIndex` and `pageInSection`.

## Sync behaviour
- The reader is fully off in deep sleep (no radio). It pushes its spot to the phone right before sleep and pulls a
  newer spot right after wake.
- Never blocks: the page shows instantly on wake and BLE runs in the background. If the phone is further and no page
  has been turned yet, the reader jumps; otherwise it shows a small "Phone is on NN%, jump?" note.
- Reader-side status badge: `Synced Xm ago`.

## Open questions
- How do book files move phone to reader safely (authentication on the transfer)?
- Whether and when to document a self-hosted KOSync setup for other e-readers.
