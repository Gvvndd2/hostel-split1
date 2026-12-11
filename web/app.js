// app.js - the user interface. All money rules live in the C core (core.js);
// this file only shows data and passes what the user typed to C.

import { loadCore, CoreError } from "./core.js";

const STORAGE_KEY = "hostel-split.group.v1";
const MAX_MEMBERS = 50; // same limit as the C code

// Same content as examples/sample-split.dat (all fictional).
const SAMPLE_DAT = `hostel-split 1
# SAMPLE DATA: every name and amount here is fictional.
# Amounts are in paise (100 paise = Rs 1).
member|Member A
member|Member B
member|Member C
member|Member D
expense|Monthly rent share|Member A|2000000|Member A=500000,Member B=500000,Member C=500000,Member D=500000
expense|Groceries|Member B|240050|Member A=60013,Member B=60013,Member C=60012,Member D=60012
expense|Movie night snacks|Member C|45000|Member A=15000,Member C=15000,Member D=15000
expense|Cab to station|Member D|36000|Member B=24000,Member D=12000
payment|Member C|Member A|50000
`;

const $ = (id) => document.getElementById(id);
let core;          // the wasm API
let state;         // latest { members, entries } from C
let pendingDelete = null; // entry index waiting for inline confirm

// ---------- small helpers ----------

// Build an element: h("p", {class: "x"}, "text", child...). Text goes in as
// text (never HTML), so names typed by users cannot inject markup.
function h(tag, attrs = {}, ...children) {
  const el = document.createElement(tag);
  for (const [key, value] of Object.entries(attrs)) {
    if (key === "class") el.className = value;
    else if (key.startsWith("on")) el.addEventListener(key.slice(2), value);
    else el.setAttribute(key, value);
  }
  for (const child of children) {
    el.append(child);
  }
  return el;
}

const rupeeGrouping = new Intl.NumberFormat("en-IN");

// paise (integer) -> "₹2,400.50". Pure integer maths: no floats for money.
function formatMoney(paise) {
  const sign = paise < 0 ? "-" : "";
  const abs = Math.abs(paise);
  const rupees = Math.floor(abs / 100);
  const part = String(abs % 100).padStart(2, "0");
  return sign + "₹" + rupeeGrouping.format(rupees) + "." + part;
}

// paise -> "123.45" text for the C parser.
function paiseToText(paise) {
  return Math.floor(paise / 100) + "." + String(paise % 100).padStart(2, "0");
}

// Only for the live "remaining" preview. The real check happens in C when
// the form is submitted. Returns paise, or null if the text is not a plain amount.
function previewParse(text) {
  const match = /^\s*(\d{1,10})(?:\.(\d{1,2}))?\s*$/.exec(text);
  if (!match) return null;
  const cents = match[2] === undefined ? 0 : Number(match[2].padEnd(2, "0"));
  return Number(match[1]) * 100 + cents;
}

function say(message, bad = false) {
  const el = $("status");
  el.textContent = message;
  el.className = "status" + (bad ? " bad" : "");
}

function showError(id, error) {
  $(id).textContent = error ? (error instanceof Error ? error.message : String(error)) : "";
}

// ---------- persistence (same text format as the command-line app) ----------

function persist() {
  try {
    localStorage.setItem(STORAGE_KEY, core.save());
  } catch (err) {
    say("Could not save in this browser (private mode or storage full). Use Export .dat to keep your data.", true);
  }
}

function restore() {
  let text = null;
  try {
    text = localStorage.getItem(STORAGE_KEY);
  } catch (err) {
    return; // storage blocked: start empty
  }
  if (!text) return;
  try {
    core.load(text);
  } catch (err) {
    say("Saved data could not be read (" + err.message + "). Starting empty.", true);
  }
}

// ---------- rendering ----------

function refresh() {
  state = core.state();
  renderMembers();
  renderForms();
  renderBalances();
  renderPlan();
  renderHistory();
}

function memberName(i) {
  return state.members[i] ? state.members[i].name : "?";
}

function renderMembers() {
  const list = $("member-list");
  list.replaceChildren();
  if (state.members.length === 0) {
    list.append(h("li", { class: "empty" }, "No members yet. Add the people in your room or load the sample group."));
  }
  for (const m of state.members) list.append(h("li", {}, m.name));
}

// Fill a <select> with members, keeping the current choice if possible.
function fillSelect(select, preferred) {
  const previous = preferred !== undefined ? preferred : select.value;
  select.replaceChildren();
  state.members.forEach((m, i) => select.append(h("option", { value: String(i) }, m.name)));
  if (previous !== "" && Number(previous) < state.members.length) select.value = String(previous);
}

function renderForms() {
  fillSelect($("exp-payer"));
  fillSelect($("pay-from"));
  const toSelect = $("pay-to");
  const hadTo = toSelect.value;
  fillSelect(toSelect);
  // default "paid to" to the second person so it differs from "who paid"
  if (hadTo === "" && state.members.length > 1) toSelect.value = "1";

  // "Choose people" checkboxes (keep ticks across re-renders)
  const ticked = new Set([...document.querySelectorAll("#split-some input:checked")].map((c) => c.value));
  const checks = $("split-some");
  checks.replaceChildren();
  state.members.forEach((m, i) => {
    const box = h("input", { type: "checkbox", value: String(i), id: "chk-" + i });
    if (ticked.has(String(i))) box.checked = true;
    checks.append(h("label", { for: "chk-" + i }, box, m.name));
  });

  // Exact amount rows (keep typed values)
  const typed = [...document.querySelectorAll("#exact-rows input")].map((inp) => inp.value);
  const rows = $("exact-rows");
  rows.replaceChildren();
  state.members.forEach((m, i) => {
    const input = h("input", { type: "text", inputmode: "decimal", autocomplete: "off",
      id: "ex-" + i, placeholder: "0", "aria-label": "Amount owed by " + m.name });
    input.value = typed[i] || "";
    input.addEventListener("input", updateRemaining);
    rows.append(h("div", { class: "exact-row" }, h("label", { class: "nm", for: "ex-" + i }, m.name), input));
  });
  updateRemaining();
}

function splitMode() {
  return document.querySelector('input[name="split"]:checked').value;
}

function updateSplitVisibility() {
  const mode = splitMode();
  $("split-some").hidden = mode !== "some";
  $("split-exact").hidden = mode !== "exact";
  updateRemaining();
}

// Live "remaining to assign" for exact splits.
function updateRemaining() {
  const el = $("exact-remaining");
  const total = previewParse($("exp-amount").value);
  if (total === null) {
    el.className = "remaining";
    el.textContent = "Enter the total amount above to see what is left to assign.";
    return;
  }
  let assigned = 0;
  let bad = false;
  document.querySelectorAll("#exact-rows input").forEach((inp) => {
    if (inp.value.trim() === "") return;
    const p = previewParse(inp.value);
    if (p === null) bad = true;
    else assigned += p;
  });
  if (bad) {
    el.className = "remaining bad";
    el.textContent = "One of the amounts is not a valid number (use digits like 250 or 99.50).";
    return;
  }
  const left = total - assigned;
  if (left === 0) {
    el.className = "remaining ok";
    el.textContent = "Remaining to assign: " + formatMoney(0) + " (all assigned)";
  } else if (left > 0) {
    el.className = "remaining";
    el.textContent = "Remaining to assign: " + formatMoney(left);
  } else {
    el.className = "remaining bad";
    el.textContent = "Over by " + formatMoney(-left) + " (too much assigned)";
  }
}

function renderBalances() {
  const list = $("balances");
  list.replaceChildren();
  if (state.members.length === 0) {
    list.append(h("li", { class: "empty-note" }, "Add members to see balances."));
    return;
  }
  const biggest = Math.max(1, ...state.members.map((m) => Math.abs(m.balance)));
  for (const m of state.members) {
    const kind = m.balance > 0 ? "get" : m.balance < 0 ? "owe" : "even";
    const label = m.balance > 0 ? "Gets back" : m.balance < 0 ? "Owes" : "Settled";
    const width = Math.round((Math.abs(m.balance) / biggest) * 100);
    const li = h("li", { class: "bal " + kind },
      h("div", { class: "bal-head" },
        h("span", { class: "bal-name" }, h("span", { class: "tag" }, label), m.name),
        h("span", { class: "money" }, (m.balance > 0 ? "+" : "") + formatMoney(m.balance))));
    if (m.balance !== 0) {
      const fill = h("i", {});
      fill.style.width = width + "%";
      li.append(h("div", { class: "bar", "aria-hidden": "true" }, fill));
    }
    list.append(li);
  }
}

function renderPlan() {
  const list = $("plan");
  list.replaceChildren();
  if (state.members.length === 0) {
    list.append(h("li", { class: "empty-note" }, "Nothing to settle yet."));
    return;
  }
  const { transfers } = core.plan();
  if (transfers.length === 0) {
    list.append(h("li", { class: "empty-note" }, "Everyone is settled up."));
    return;
  }
  for (const t of transfers) {
    const button = h("button", { type: "button", class: "btn small",
      "aria-label": "Record that " + memberName(t.from) + " paid " + memberName(t.to) + " " + formatMoney(t.amount) },
      "Mark as paid");
    button.addEventListener("click", () => {
      try {
        core.addPayment(t.from, t.to, paiseToText(t.amount));
        changed("Payment recorded.");
      } catch (err) {
        say(err.message, true);
      }
    });
    list.append(h("li", {},
      h("span", { class: "who" }, h("strong", {}, memberName(t.from)), h("span", { class: "arrow" }, " pays "),
        h("strong", {}, memberName(t.to))),
      h("span", { class: "money" }, formatMoney(t.amount)),
      button));
  }
}

function renderHistory() {
  const list = $("history");
  list.replaceChildren();
  if (state.entries.length === 0) {
    list.append(h("li", { class: "empty-note" }, "No entries yet."));
    return;
  }
  // newest first
  for (const e of [...state.entries].reverse()) {
    const isPayment = e.type === "payment";
    const title = isPayment
      ? memberName(e.payer) + " paid " + memberName(e.receiver)
      : e.description;
    const meta = isPayment
      ? "Settlement payment"
      : memberName(e.payer) + " paid. Split: " +
        e.participants.map((p) => memberName(p.member) + " " + formatMoney(p.amount)).join(", ");

    const actions = h("div", { class: "entry-actions" });
    if (pendingDelete === e.index) {
      actions.append(
        h("span", { class: "confirm-text" }, "Delete entry " + (e.index + 1) + "?"),
        h("button", { type: "button", class: "btn small danger", onclick: () => {
          pendingDelete = null;
          try {
            core.deleteEntry(e.index);
            changed("Entry deleted.");
          } catch (err) {
            say(err.message, true);
          }
        } }, "Yes, delete"),
        h("button", { type: "button", class: "btn small", onclick: () => { pendingDelete = null; renderHistory(); } }, "Cancel"));
    } else {
      actions.append(h("button", { type: "button", class: "btn small danger-outline",
        "aria-label": "Delete entry " + (e.index + 1) + ": " + title,
        onclick: () => { pendingDelete = e.index; renderHistory(); focusConfirm(); } }, "Delete"));
    }

    list.append(h("li", { class: "entry" },
      h("div", { class: "entry-head" },
        h("span", { class: "entry-title" }, h("span", { class: "entry-num" }, "#" + (e.index + 1)), title,
          h("span", { class: "kind" }, isPayment ? "payment" : "expense")),
        h("span", { class: "money" }, formatMoney(e.amount))),
      h("div", { class: "entry-meta" }, meta),
      actions));
  }
}

// After showing "Yes, delete", move keyboard focus to the safe "Cancel" button.
function focusConfirm() {
  const cancel = [...document.querySelectorAll("#history .entry-actions .btn")].find((b) => b.textContent === "Cancel");
  if (cancel) cancel.focus();
}

// Called after every successful change.
function changed(message) {
  persist();
  refresh();
  if (message) say(message);
}

// ---------- form handlers ----------

function onAddMember(event) {
  event.preventDefault();
  try {
    if (state.members.length >= MAX_MEMBERS) throw new CoreError("Too many members (limit is " + MAX_MEMBERS + ").");
    core.addMember($("member-name").value.trim());
    $("member-name").value = "";
    showError("member-error", null);
    changed("Member added.");
  } catch (err) {
    showError("member-error", err);
  }
  $("member-name").focus();
}

function onAddExpense(event) {
  event.preventDefault();
  try {
    if (state.members.length === 0) throw new CoreError("Add at least one member first.");
    const description = $("exp-desc").value.trim();
    const payer = Number($("exp-payer").value);
    const amount = $("exp-amount").value;
    const mode = splitMode();
    if (mode === "everyone") {
      core.addExpenseEqual({ description, payer, who: "*", amount });
    } else if (mode === "some") {
      const who = [...document.querySelectorAll("#split-some input:checked")].map((c) => Number(c.value));
      core.addExpenseEqual({ description, payer, who, amount });
    } else {
      const parts = [];
      document.querySelectorAll("#exact-rows input").forEach((inp, i) => {
        if (inp.value.trim() !== "") parts.push({ member: i, amount: inp.value.trim() });
      });
      core.addExpenseExact({ description, payer, parts, total: amount });
    }
    $("exp-desc").value = "";
    $("exp-amount").value = "";
    document.querySelectorAll("#exact-rows input").forEach((inp) => { inp.value = ""; });
    showError("expense-error", null);
    changed("Expense added.");
    $("exp-desc").focus();
  } catch (err) {
    showError("expense-error", err);
  }
}

function onAddPayment(event) {
  event.preventDefault();
  try {
    if (state.members.length === 0) throw new CoreError("Add at least one member first.");
    core.addPayment(Number($("pay-from").value), Number($("pay-to").value), $("pay-amount").value);
    $("pay-amount").value = "";
    showError("payment-error", null);
    changed("Payment recorded.");
  } catch (err) {
    showError("payment-error", err);
  }
}

function selectTab(which) {
  const expense = which === "expense";
  $("tab-expense").setAttribute("aria-selected", String(expense));
  $("tab-payment").setAttribute("aria-selected", String(!expense));
  $("tab-expense").tabIndex = expense ? 0 : -1;
  $("tab-payment").tabIndex = expense ? -1 : 0;
  $("expense-form").hidden = !expense;
  $("payment-form").hidden = expense;
}

// ---------- header actions ----------

function loadText(text, message) {
  try {
    core.load(text);
    persist();
    pendingDelete = null;
    refresh();
    say(message);
  } catch (err) {
    say("Could not load: " + err.message, true);
  }
}

function onExport() {
  const blob = new Blob([core.save()], { type: "text/plain" });
  const url = URL.createObjectURL(blob);
  const link = h("a", { href: url, download: "split.dat" });
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
  say("Exported split.dat. The terminal app can open it with: hostel-split -f split.dat");
}

async function onCopy() {
  const text = core.summary();
  try {
    await navigator.clipboard.writeText(text);
    say("Summary copied.");
    $("summary-fallback").hidden = true;
    return;
  } catch (err) {
    // fall through to the older method
  }
  const box = $("summary-text");
  box.value = text;
  $("summary-fallback").hidden = false;
  box.focus();
  box.select();
  let copied = false;
  try {
    copied = document.execCommand("copy");
  } catch (err) {
    copied = false;
  }
  if (copied) {
    say("Summary copied.");
    $("summary-fallback").hidden = true;
  } else {
    say("Copy was blocked. The summary is shown below; select it and copy.", true);
  }
}

function showResetConfirm() {
  const area = $("reset-area");
  area.replaceChildren(
    h("span", { class: "confirm-text" }, "Erase this group?"),
    h("button", { type: "button", class: "btn small danger", onclick: () => {
      core.newGroup();
      pendingDelete = null;
      changed("Group reset.");
      hideResetConfirm();
    } }, "Yes, reset"),
    h("button", { type: "button", class: "btn small", id: "reset-cancel", onclick: () => { hideResetConfirm(); $("btn-reset").focus(); } }, "Cancel"));
  $("reset-cancel").focus();
}

function hideResetConfirm() {
  $("reset-area").replaceChildren(
    h("button", { type: "button", id: "btn-reset", class: "btn small danger-outline", onclick: showResetConfirm }, "Reset group"));
}

// ---------- start ----------

async function start() {
  try {
    core = await loadCore("hostel-split.wasm");
  } catch (err) {
    say("Could not start the calculator: " + err.message, true);
    return;
  }
  restore();
  refresh();

  $("member-form").addEventListener("submit", onAddMember);
  $("expense-form").addEventListener("submit", onAddExpense);
  $("payment-form").addEventListener("submit", onAddPayment);
  $("exp-amount").addEventListener("input", updateRemaining);
  // an old error message should not linger once the user edits the form
  $("expense-form").addEventListener("input", () => showError("expense-error", null));
  $("payment-form").addEventListener("input", () => showError("payment-error", null));
  document.querySelectorAll('input[name="split"]').forEach((r) => r.addEventListener("change", updateSplitVisibility));
  $("tab-expense").addEventListener("click", () => selectTab("expense"));
  $("tab-payment").addEventListener("click", () => selectTab("payment"));
  // arrow keys move between the two tabs
  for (const id of ["tab-expense", "tab-payment"]) {
    $(id).addEventListener("keydown", (ev) => {
      if (ev.key === "ArrowRight" || ev.key === "ArrowLeft") {
        const next = id === "tab-expense" ? "payment" : "expense";
        selectTab(next);
        $("tab-" + next).focus();
      }
    });
  }
  $("btn-sample").addEventListener("click", () => loadText(SAMPLE_DAT, "Sample group loaded (fictional data)."));
  $("btn-import").addEventListener("click", () => $("file-input").click());
  $("file-input").addEventListener("change", async (ev) => {
    const file = ev.target.files[0];
    ev.target.value = ""; // allow picking the same file again
    if (!file) return;
    loadText(await file.text(), "Imported " + file.name + ".");
  });
  $("btn-export").addEventListener("click", onExport);
  $("btn-copy").addEventListener("click", onCopy);
  $("btn-reset").addEventListener("click", showResetConfirm);

  // Offline support: a tiny service worker caches the site files.
  if ("serviceWorker" in navigator) {
    navigator.serviceWorker.register("sw.js").catch(() => { /* not available: fine */ });
  }
}

start();
