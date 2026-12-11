// Tests for the real compiled wasm, run through core.js. Run: make web-test
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

import { loadCore, CoreError } from "../core.js";

const here = dirname(fileURLToPath(import.meta.url));
const wasmBytes = readFileSync(join(here, "..", "hostel-split.wasm"));
const sampleText = readFileSync(join(here, "..", "..", "examples", "sample-split.dat"), "utf8");

// Every test gets its own fresh module instance, so groups never leak
// from one test into another.
async function freshGroup(names = ["Asha", "Ben", "Chitra"]) {
  const core = await loadCore(wasmBytes);
  core.newGroup();
  for (const name of names) core.addMember(name);
  return core;
}

const sum = (list) => list.reduce((a, b) => a + b, 0);
const balancesOf = (core) => core.state().members.map((m) => m.balance);

test("equal split gives leftover paise to the first people", async () => {
  const core = await freshGroup();
  core.addExpenseEqual({ description: "Tea", payer: 1, who: "*", amount: "100.00" });
  const entry = core.state().entries[0];
  // 10000 paise / 3 = 3333 each, 1 paise left over -> first member
  assert.deepEqual(entry.participants.map((p) => p.amount), [3334, 3333, 3333]);
  assert.equal(sum(entry.participants.map((p) => p.amount)), 10000);
  assert.equal(entry.type, "expense");
  assert.equal(entry.payer, 1);
  assert.equal(entry.amount, 10000);
});

test("equal split with two leftover paise (Rs 2400.50 over 4)", async () => {
  const core = await freshGroup(["A", "B", "C", "D"]);
  core.addExpenseEqual({ description: "Groceries", payer: 1, who: "*", amount: "2400.50" });
  assert.deepEqual(core.state().entries[0].participants.map((p) => p.amount),
    [60013, 60013, 60012, 60012]);
});

test("subset split only involves the chosen people", async () => {
  const core = await freshGroup();
  core.addExpenseEqual({ description: "Snacks", payer: 0, who: [0, 2], amount: "90" });
  const entry = core.state().entries[0];
  assert.deepEqual(entry.participants, [
    { member: 0, amount: 4500 },
    { member: 2, amount: 4500 },
  ]);
  assert.deepEqual(balancesOf(core), [4500, 0, -4500]);
});

test("exact split uses the given amounts", async () => {
  const core = await freshGroup();
  core.addExpenseExact({
    description: "Dinner", payer: 2, total: "300",
    parts: [{ member: 0, amount: "100.50" }, { member: 1, amount: "199.50" }],
  });
  assert.deepEqual(balancesOf(core), [-10050, -19950, 30000]);
});

test("exact split that does not add up is refused", async () => {
  const core = await freshGroup();
  assert.throws(
    () => core.addExpenseExact({
      description: "Dinner", payer: 2, total: "300",
      parts: [{ member: 0, amount: "100" }, { member: 1, amount: "100" }],
    }),
    (err) => err instanceof CoreError && /add up/i.test(err.message));
  assert.equal(core.state().entries.length, 0);
});

test("a payment moves balances", async () => {
  const core = await freshGroup();
  core.addExpenseEqual({ description: "Rent", payer: 0, who: [0, 1], amount: "1000" });
  assert.deepEqual(balancesOf(core), [50000, -50000, 0]);
  core.addPayment(1, 0, "200");
  assert.deepEqual(balancesOf(core), [30000, -30000, 0]);
  const entry = core.state().entries[1];
  assert.equal(entry.type, "payment");
  assert.equal(entry.payer, 1);
  assert.equal(entry.receiver, 0);
  assert.equal(entry.amount, 20000);
});

test("deleting an entry recomputes balances", async () => {
  const core = await freshGroup();
  core.addExpenseEqual({ description: "One", payer: 0, who: "*", amount: "30" });
  core.addExpenseEqual({ description: "Two", payer: 1, who: "*", amount: "60" });
  core.deleteEntry(0);
  const state = core.state();
  assert.equal(state.entries.length, 1);
  assert.equal(state.entries[0].description, "Two");
  assert.equal(state.entries[0].index, 0); // indexes are renumbered
  assert.deepEqual(balancesOf(core), [-2000, 4000, -2000]);
  assert.throws(() => core.deleteEntry(5), CoreError);
});

test("balances always add up to zero", async () => {
  const core = await freshGroup(["A", "B", "C", "D", "E"]);
  core.addExpenseEqual({ description: "x", payer: 0, who: "*", amount: "100.01" });
  core.addExpenseEqual({ description: "y", payer: 3, who: [1, 2, 4], amount: "7.07" });
  core.addPayment(4, 2, "1.33");
  assert.equal(sum(balancesOf(core)), 0);
});

test("settle-up plan brings every balance to zero", async () => {
  const core = await freshGroup(["A", "B", "C", "D"]);
  core.addExpenseEqual({ description: "x", payer: 0, who: "*", amount: "1234.57" });
  core.addExpenseEqual({ description: "y", payer: 2, who: [0, 1, 3], amount: "99.99" });
  const balances = balancesOf(core);
  const { transfers } = core.plan();
  assert.ok(transfers.length > 0 && transfers.length <= 3);
  for (const t of transfers) {
    assert.ok(t.amount > 0);
    balances[t.from] += t.amount; // payer of the transfer is a debtor
    balances[t.to] -= t.amount;
  }
  assert.deepEqual(balances, [0, 0, 0, 0]);
});

test("empty plan when everyone is settled", async () => {
  const core = await freshGroup();
  assert.deepEqual(core.plan(), { transfers: [] });
});

test("save then load gives an identical group", async () => {
  const core = await freshGroup();
  core.addExpenseEqual({ description: "Tea, \"special\"", payer: 1, who: "*", amount: "100" });
  core.addExpenseExact({
    description: "Dinner", payer: 2, total: "50",
    parts: [{ member: 0, amount: "20" }, { member: 1, amount: "30" }],
  });
  core.addPayment(0, 2, "5.50");
  const text = core.save();
  const other = await loadCore(wasmBytes);
  other.load(text);
  assert.deepEqual(other.state(), core.state());
  assert.equal(other.save(), text);
});

test("loads examples/sample-split.dat (the file the CLI uses)", async () => {
  const core = await loadCore(wasmBytes);
  core.load(sampleText);
  const state = core.state();
  assert.deepEqual(state.members.map((m) => m.name), ["Member A", "Member B", "Member C", "Member D"]);
  assert.equal(state.entries.length, 5);
  assert.deepEqual(state.members.map((m) => m.balance), [1374987, -343963, -480012, -551012]);
  assert.equal(sum(state.members.map((m) => m.balance)), 0);
});

test("a bad file is refused with a line number and keeps the current group", async () => {
  const core = await freshGroup();
  assert.throws(() => core.load("hostel-split 1\nmember|X\nbogus|1\n"),
    (err) => err instanceof CoreError && /line 3.*unknown record type/.test(err.message));
  assert.deepEqual(core.state().members.map((m) => m.name), ["Asha", "Ben", "Chitra"]);
  assert.throws(() => core.load(""), /empty/);
  assert.throws(() => core.load("hello\n"), /header/);
});

test("bad money gives the C error message", async () => {
  const core = await freshGroup();
  const add = (amount) => core.addExpenseEqual({ description: "x", payer: 0, who: "*", amount });
  assert.throws(() => add("12.345"), /at most 2 decimal/);
  assert.throws(() => add("abc"), /Not a valid amount/);
  assert.throws(() => add("-5"), /negative/);
  assert.throws(() => add(""), /empty/);
  assert.throws(() => add("0"), CoreError);
  assert.throws(() => core.addPayment(0, 1, "1,5"), /Not a valid amount/);
});

test("unknown member gives an error", async () => {
  const core = await freshGroup();
  assert.throws(() => core.addExpenseEqual({ description: "x", payer: 9, who: "*", amount: "5" }),
    (err) => err instanceof CoreError && /member/i.test(err.message));
  assert.throws(() => core.addExpenseEqual({ description: "x", payer: 0, who: [0, 7], amount: "5" }),
    /member/i);
  assert.throws(() => core.addPayment(0, 0, "5"), /different people/);
  assert.throws(() => core.addMember("asha"), /already|duplicate/i);
});

test("summary text matches the command-line wording", async () => {
  const core = await loadCore(wasmBytes);
  core.load(sampleText);
  const text = core.summary();
  assert.match(text, /^Shared expenses summary/);
  assert.match(text, /Member A\s+\+Rs 13749\.87/);
  assert.match(text, /Member D pays Member A: Rs 5510\.12/);
});

test("non-ASCII descriptions survive the round trip", async () => {
  const core = await freshGroup();
  core.addExpenseEqual({ description: "Chai ☕ ചായ", payer: 0, who: "*", amount: "30" });
  const other = await loadCore(wasmBytes);
  other.load(core.save());
  assert.equal(other.state().entries[0].description, "Chai ☕ ചായ");
});
