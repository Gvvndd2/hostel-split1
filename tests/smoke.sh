#!/bin/sh
# End-to-end test: feeds a scripted conversation to the real program and
# checks the output and the saved file. Usage: sh tests/smoke.sh build/hostel-split
set -e
APP="$1"
DIR=$(mktemp -d)
trap 'rm -rf "$DIR"' EXIT
FAILED=0

expect() { # expect FILE TEXT
    if ! grep -qF -- "$2" "$1"; then
        echo "  FAIL smoke: expected '$2' in $1"
        FAILED=1
    fi
}

# --- Run 1: new group, add everything, quit normally -------------------
cat > "$DIR/input1.txt" <<'EOF'
1
Member A
1
Member B
1
Member C
1
member a
2
Groceries
1
100
1
2
Pizza
member b
50.01
2
1,3
2
Taxi
3
90
3
1,2
60
30
3
3
1
10
4
5
6
7
3
y
8
DIR_PLACEHOLDER/summary.txt
0
n
EOF
sed "s|DIR_PLACEHOLDER|$DIR|" "$DIR/input1.txt" > "$DIR/in1.txt"
"$APP" -f "$DIR/group.dat" < "$DIR/in1.txt" > "$DIR/out1.txt"
expect "$DIR/out1.txt" "No data file"
expect "$DIR/out1.txt" "A member with that name already exists"
expect "$DIR/out1.txt" "Expense added:"
expect "$DIR/out1.txt" "Member A owes Rs 33.34"
expect "$DIR/out1.txt" "Member A owes Rs 25.01"
expect "$DIR/out1.txt" "Payment recorded."
expect "$DIR/out1.txt" "Entry deleted."
expect "$DIR/out1.txt" "Summary written to"
expect "$DIR/out1.txt" "Bye!"
expect "$DIR/summary.txt" "Suggested payments to settle up:"
# We answered "n" to the save question, so no data file should exist.
if [ -e "$DIR/group.dat" ]; then
    echo "  FAIL smoke: file saved although user said no"
    FAILED=1
fi

# --- Run 2: same steps, but let EOF end the input: it must auto-save ----
head -n 31 "$DIR/in1.txt" > "$DIR/in2.txt"
"$APP" -f "$DIR/group.dat" < "$DIR/in2.txt" > "$DIR/out2.txt"
expect "$DIR/out2.txt" "Input ended - saving your changes."
expect "$DIR/group.dat" "hostel-split 1"
expect "$DIR/group.dat" "member|Member C"
expect "$DIR/group.dat" "expense|Groceries|Member A|10000|Member A=3334,Member B=3333,Member C=3333"
expect "$DIR/group.dat" "payment|Member C|Member A|1000"

# --- Run 3: reload the saved file and show balances ---------------------
printf '4\n0\n' > "$DIR/in3.txt"
"$APP" -f "$DIR/group.dat" < "$DIR/in3.txt" > "$DIR/out3.txt"
expect "$DIR/out3.txt" "Loaded 3 member(s) and 4 entries"
expect "$DIR/out3.txt" "Member A"

# --- Run 4: corrupt file is refused with a line number -------------------
printf 'hostel-split 1\nmember|A\nbogus|line\n' > "$DIR/bad.dat"
if "$APP" -f "$DIR/bad.dat" < /dev/null > "$DIR/out4.txt" 2> "$DIR/err4.txt"; then
    echo "  FAIL smoke: corrupt file should give a non-zero exit code"
    FAILED=1
fi
expect "$DIR/err4.txt" "bad.dat:3: unknown record type 'bogus'"

# --- Run 5: bad input never crashes ---------------------------------------
printf 'x\n99\n\n2\n1\nAlice\n1\nBob\n2\nTea\n9\n1\n-5\n12.345\nabc\n0\n20\n1\n2\nTea\n1\n20\n7\n0\n' > "$DIR/in5.txt"
"$APP" -f "$DIR/new.dat" < "$DIR/in5.txt" > "$DIR/out5.txt" 2>&1 || true
expect "$DIR/out5.txt" "Amount cannot be negative."
expect "$DIR/out5.txt" "Use at most 2 decimal places"
expect "$DIR/out5.txt" "Amount must be more than zero."
expect "$DIR/out5.txt" "Bye!"

if [ "$FAILED" -ne 0 ]; then
    echo "smoke: FAILED"
    exit 1
fi
echo "smoke: all scripted checks passed"
