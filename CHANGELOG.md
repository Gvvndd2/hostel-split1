# Changelog

All notable changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Fixed
- The service worker deleted the offline files of every other app on the same `github.io` address. It now only removes old copies of its own.

## [0.2.0] - 2026-12-11

### Added
- Web version (`web/`): the same C core compiled to WebAssembly, with a plain JavaScript page. Members, equal/subset/exact expenses, payments, balances, settle-up plan, history with delete, copy summary, sample group, reset, import/export of the `.dat` file, saving in `localStorage`, offline support, light and dark themes.
- `src/web_api.c`: functions exported to JavaScript.
- `storage_parse` and `storage_format`: load/save from text in memory. The file functions now use them, so there is one implementation of the file format.
- `src/strbuf.c`: small growable text buffer.
- `make web`, `make web-test`, JavaScript tests, GitHub Pages workflow.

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
