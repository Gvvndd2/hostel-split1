# Changelog

All notable changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [0.1.0] - 2026-12-10

### Added
- Group members stored in a dynamically grown array (names validated, case-insensitive duplicate check).
- Expenses split equally (everyone or a chosen subset) or by exact amounts; leftover paise go to the first members.
- Settlement payments between members.
- Balances recomputed from the history; settle-up plan using the greedy largest-creditor / largest-debtor heuristic.
- History list with delete-by-number.
- Human-readable save file (`split.dat`, `-f` to change) written via temp file + rename; line-numbered errors for corrupt files.
- Plain-text summary export for pasting into a group chat.
- Interactive numbered menu using `fgets`; clean handling of end of input.
- Unit tests, a scripted end-to-end test, `make asan` target and GitHub Actions CI.
