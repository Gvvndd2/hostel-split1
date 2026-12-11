// core.js - loads hostel-split.wasm (the C core) and wraps its functions.
//
// Works in the browser and in Node (the tests use it from Node).
//
// How strings cross the boundary: WebAssembly only understands numbers.
// To pass text to C we ask C for some memory (wasm_alloc), copy the UTF-8
// bytes in, call the C function with the address, then free the memory.
// To get text back, C returns an address; we read bytes until the '\0'
// that ends every C string, decode them, and free the C memory.

const encoder = new TextEncoder();
const decoder = new TextDecoder();

/** Thrown whenever the C code reports a problem. message = the C message. */
export class CoreError extends Error {
  constructor(message) {
    super(message);
    this.name = "CoreError";
  }
}

/**
 * Load the wasm module and return the wrapped API.
 * `source` is either a URL string (browser) or the raw bytes (Node/tests).
 */
export async function loadCore(source) {
  let instance;
  if (typeof source === "string") {
    const response = await fetch(source);
    if (!response.ok) {
      throw new Error("could not load " + source + " (HTTP " + response.status + ")");
    }
    // Not instantiateStreaming: it needs the server to send the right
    // content type, and plain static hosts do not always do that.
    const bytes = await response.arrayBuffer();
    ({ instance } = await WebAssembly.instantiate(bytes, {}));
  } else {
    ({ instance } = await WebAssembly.instantiate(source, {}));
  }
  const c = instance.exports;
  // A "reactor" module has no main(); this sets up the C library once.
  if (c._initialize) c._initialize();

  // ---- helpers for strings and memory ----

  // Copy a JS string into wasm memory. Returns the address.
  function putString(text) {
    const bytes = encoder.encode(String(text));
    const ptr = c.wasm_alloc(bytes.length + 1);
    const view = new Uint8Array(c.memory.buffer, ptr, bytes.length + 1);
    view.set(bytes);
    view[bytes.length] = 0; // the C string terminator
    return ptr;
  }

  // Read a C string at `ptr` (without freeing it).
  function readString(ptr) {
    const memory = new Uint8Array(c.memory.buffer);
    let end = ptr;
    while (memory[end] !== 0) end++;
    return decoder.decode(memory.subarray(ptr, end));
  }

  // Read a malloc'ed C string, then free it.
  function takeString(ptr) {
    const text = readString(ptr);
    c.wasm_free(ptr);
    return text;
  }

  function lastError() {
    return readString(c.web_last_error()) || "unknown error";
  }

  // Call a C function that takes strings/ints and returns 0 or -1.
  // Strings are copied in first and always freed afterwards.
  function callStatus(fn, ...args) {
    const pointers = [];
    const prepared = args.map((arg) => {
      if (typeof arg === "string") {
        const ptr = putString(arg);
        pointers.push(ptr);
        return ptr;
      }
      return arg;
    });
    try {
      if (fn(...prepared) !== 0) throw new CoreError(lastError());
    } finally {
      pointers.forEach((ptr) => c.wasm_free(ptr));
    }
  }

  // Call a C function that returns a malloc'ed string (or 0 on failure).
  function callText(fn) {
    const ptr = fn();
    if (ptr === 0) throw new CoreError(lastError());
    return takeString(ptr);
  }

  // "*" = everyone, otherwise a list of member numbers -> "0,2,3".
  function whoToText(who) {
    return who === "*" ? "*" : who.join(",");
  }

  // ---- the friendly API ----

  return {
    /** Forget everything and start an empty group. */
    newGroup() {
      callStatus(c.web_new_group);
    },

    /** Load the .dat text format (same file the command-line app uses). */
    load(text) {
      callStatus(c.web_load, text);
    },

    /** The group as .dat text. */
    save() {
      return callText(c.web_save);
    },

    addMember(name) {
      callStatus(c.web_add_member, name);
    },

    /**
     * Equal split. `who` is "*" (everyone) or an array of member indexes.
     * `amount` is what the user typed in rupees, e.g. "250.50".
     */
    addExpenseEqual({ description, payer, who, amount }) {
      callStatus(c.web_add_expense_equal, description, payer, whoToText(who), amount);
    },

    /**
     * Exact split. `parts` is an array of { member, amount } where amount
     * is rupees text. They must add up to `total` (rupees text).
     */
    addExpenseExact({ description, payer, parts, total }) {
      const who = parts.map((p) => p.member).join(",");
      const amounts = parts.map((p) => p.amount).join(",");
      callStatus(c.web_add_expense_exact, description, payer, who, amounts, total);
    },

    addPayment(from, to, amount) {
      callStatus(c.web_add_payment, from, to, amount);
    },

    /** Delete the history entry at 0-based `index`. */
    deleteEntry(index) {
      callStatus(c.web_delete_entry, index);
    },

    /** { members: [{name, balance}], entries: [...] } - amounts in paise. */
    state() {
      return JSON.parse(callText(c.web_state_json));
    },

    /** { transfers: [{from, to, amount}] } - amounts in paise. */
    plan() {
      return JSON.parse(callText(c.web_plan_json));
    },

    /** Plain-text summary for pasting into a chat. */
    summary() {
      return callText(c.web_summary_text);
    },
  };
}
