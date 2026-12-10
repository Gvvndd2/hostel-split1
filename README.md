# hostel-split

A tiny offline expense splitter for roommates and flatmates, written in C: add expenses, see who owes whom, and get a short list of payments that settles everything.

[![CI](https://github.com/Gvvndd2/hostel-split1/actions/workflows/ci.yml/badge.svg)](https://github.com/Gvvndd2/hostel-split1/actions)

## What it does

Think of a very small Splitwise that runs in the terminal and keeps everything in one text file. You add the people in your room or flat, record who paid for what, and the program works out each person's balance and suggests who should pay whom.

## Features

- Group of members (max 30 bytes per name, up to 50 members, no duplicates, case-insensitive match), kept in an array grown with `malloc`/`realloc`.
- Money is stored as integer paise (`long long`) and typed as rupees with up to 2 decimals. The parser uses no floats and rejects `12.345`, negatives, empty and non-numeric input.
- Expenses split equally among everyone, equally among a chosen subset, or by exact amounts (the parts must add up to the total).
- When an equal split does not divide evenly, the leftover paise go one each to the first members of the split (in group order), so the parts always add up exactly.
- Settlement payments ("A paid B Rs X").
- Balances per member (positive = should receive). They always add up to zero.
- Settle-up: a short list of suggested payments (greedy heuristic, see below).
- History with numbers, and delete by number. Balances are recomputed from the history, so history is the source of truth.
- Save and load to a human-readable text file (`split.dat` by default, `-f` to change). Saving writes a temp file and renames it. Corrupt files give an error with the line number. A missing file means a new group.
- Export a plain-text summary you can paste into a group chat.
- Numbered menu, input read with `fgets`, end of input (Ctrl-D) handled cleanly.

## Quick start

You need `gcc` and `make` (valgrind is optional).

```sh
make                                   # builds build/hostel-split
./build/hostel-split                   # uses ./split.dat
./build/hostel-split -f examples/sample-split.dat   # try the fictional sample group
./build/hostel-split -h                # help
```

On Windows, use WSL. The save step uses `rename()`, which on native Windows will not replace an existing file.

## Usage examples

Loading the sample file (`examples/sample-split.dat`, all fictional) and choosing menu options 4 (balances), 5 (settle up) and 6 (history). This is real output, trimmed of the repeated menu:

```text
Loaded 4 member(s) and 5 entries from examples/sample-split.dat.
Balances (+ = should receive, - = owes):
  Member A  +Rs 13749.87
  Member B  -Rs 3439.63
  Member C  -Rs 4800.12
  Member D  -Rs 5510.12

Suggested payments:
  Member D pays Member A: Rs 5510.12
  Member C pays Member A: Rs 4800.12
  Member B pays Member A: Rs 3439.63

   2. expense  Groceries - Member B paid Rs 2400.50
      split: Member A Rs 600.13, Member B Rs 600.13, Member C Rs 600.12, Member D Rs 600.12
```

Note the groceries: Rs 2400.50 over 4 people is 600.125 each, which cannot be paid exactly, so the two leftover paise go to Member A and Member B.

Corrupt data files are refused (the program never overwrites them):

```text
$ ./build/hostel-split -f bad.dat
error: bad.dat:3: unknown record type 'bogus'
```

### The data file

```text
hostel-split 1
member|Member A
member|Member B
expense|Groceries|Member B|240050|Member A=60013,Member B=60013,...
payment|Member C|Member A|50000
```

One record per line, fields separated by `|`. Amounts are whole paise. Lines starting with `#` and blank lines are ignored.

## Project structure

```text
src/money.[ch]     parse "12.50" to 1250 paise, format paise as "Rs 12.50"
src/ledger.[ch]    members, entries (expenses/payments), validation, equal split
src/balance.[ch]   balances from history, greedy settle-up (pure logic)
src/storage.[ch]   save/load text file, temp file + rename, line-numbered errors
src/report.[ch]    balances, plan, history, chat summary as text
src/ui.[ch]        numbered menu, fgets input helpers
src/main.c         command line (-f, -h), load, run menu
tests/             test_*.c unit tests, testutil.h, smoke.sh (scripted run of the app)
examples/          sample-split.dat (fictional data)
```

## How it works

1. The `Ledger` holds a dynamic array of members and a dynamic array of entries. An expense entry owns a small `Share` array (who owes how many paise), allocated with `malloc` and freed in `ledger_free`.
2. Splits are computed when the expense is added and stored as exact paise in the entry, so history never changes meaning later.
3. `balance_compute` walks the history: a payer gets `+amount`, each share gets `-share`; a payment A to B gives A `+X` and B `-X`. Every entry adds up to zero, so the balances always sum to zero.
4. Logic (`money`, `ledger`, `balance`) never prints or reads input, which is why it is easy to test.

### Why not floats for money?

Binary floats cannot store most decimal fractions exactly (0.10 is slightly off), and the errors add up. The zero-sum check would sometimes fail. Integers are exact, so paise are integers and only become "12.50" text when displayed.

### Settle-up is a heuristic

The suggested plan repeatedly makes the person who owes the most pay the person who is owed the most (the larger amount that fits, so at least one of the two is cleared each time). This always gives a correct plan with at most n - 1 payments for n members, and it is fast.

It is not always the smallest possible plan. Finding the true minimum is a hard problem (it means splitting people into the largest number of groups that settle among themselves, which is like the subset-sum / partition problems). Example from `tests/test_balance.c`: balances -9, -8, +2, +7, +8 (rupees) have a 3-payment solution ({+7, +2, -9} and {+8, -8}), but the greedy method suggests 4. For a flat of a few people this rarely matters.

## Tech stack

C11, `make`, gcc (tested with gcc 13), valgrind and AddressSanitizer for memory checks. No external libraries.

## Running tests

```sh
make test    # unit tests + scripted end-to-end run of the real program
make asan    # the same, built with -fsanitize=address,undefined
```

The tests use a tiny home-made runner (`tests/testutil.h`) and cover money parsing edge cases, uneven split remainders, subset and exact splits, the zero-sum invariant (also on random ledgers), settle-up correctness, deleting entries, save/load round trip and corrupt files.

To check for leaks with valgrind:

```sh
valgrind --leak-check=full ./build/hostel-split -f examples/sample-split.dat < your-script.txt
```

## Your turn: good first issues

These are small features left for you to build. Do not copy a solution: try it yourself first.

1. **Rename a member.** Entries refer to members by index, so renaming only changes `members[i].name`. Add `ledger_rename_member()` in `src/ledger.c` (reuse `ledger_check_name` and the duplicate check from `ledger_add_member`), a menu option in `src/ui.c`, and tests in `tests/test_ledger.c`.
2. **Filter history by member.** Add a function in `src/report.c` that prints only the entries where a chosen member paid, received or has a share, then call it from a new menu option in `src/ui.c`. Start by copying `report_write_history`.
3. **Show totals per member.** In `src/balance.c`, add a function that computes how much each member has paid in total and how much their shares add up to. Print it as a table from `src/report.c`. Check that total paid equals total shares.

## Roadmap

- Split by percentage or shares.
- Remove members who have no entries.
- Edit an existing entry.
- Dates on entries.
- CSV export.

## Known limitations

- Case-insensitive matching is ASCII only. Name length is counted in bytes.
- The few paise left over in an equal split always go to the same early members; they are not rotated.
- Not safe for two people editing the same file at once.
- Saving does not call `fsync`, so a power cut at the wrong moment could still lose the latest save.

## License

MIT, see [LICENSE](LICENSE).

## Acknowledgements

Built with help from Claude (AI).

## Suggested GitHub description and topics

**Description:** Tiny offline expense splitter for roommates, written in C: integer-paise money, settle-up suggestions, plain-text save file.

**Topics:** `c`, `c11`, `expense-splitter`, `splitwise`, `cli`, `personal-finance`, `makefile`, `learning-project`
