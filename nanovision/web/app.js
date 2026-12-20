"use strict";
const $ = s => document.querySelector(s);
const sleep = ms => new Promise(r => setTimeout(r, ms));
const logEl = $("#log"), prog = $("#prog"), bar = document.querySelector(".bar"), goBtn = $("#go"), sel = $("#fw");
function log(t, cls) { logEl.textContent = t; logEl.className = cls || ""; }
function setP(f) { prog.style.width = (f * 100).toFixed(0) + "%"; bar.setAttribute("aria-valuenow", (f * 100).toFixed(0)); }

/* ---------- versions ---------- */
async function loadVersions() {
  let list = [];
  try { list = (await (await fetch("versions.json", { cache: "no-store" })).json()).versions || []; } catch (e) {}
  const box = $("#vlist");
  box.textContent = "";
  sel.textContent = "";
  if (!list.length) { box.textContent = "No versions published yet."; sel.add(new Option("No firmware available", "")); goBtn.disabled = true; return; }
  list.forEach((v, i) => {
    const c = document.createElement("article"); c.className = "card ver";
    const left = document.createElement("div");
    const h = document.createElement("h3"); h.textContent = "v" + v.version + " - " + v.name;
    const d = document.createElement("p"); d.textContent = v.date + (i === 0 ? " (latest)" : "");
    const n = document.createElement("p"); n.textContent = v.notes || "";
    left.append(h, d, n);
    const ul = document.createElement("ul");
    (v.files || []).forEach(f => {
      const li = document.createElement("li"), a = document.createElement("a");
      a.href = f.path; a.textContent = f.label; a.download = ""; li.append(a); ul.append(li);
      if (f.path.endsWith(".hex")) sel.add(new Option("v" + v.version + " - " + f.label, f.path));
    });
    c.append(left, ul); box.append(c);
  });
}

/* ---------- Intel HEX ---------- */
function parseHex(t) {
  const mem = []; let ext = 0;
  for (const ln of t.split(/\r?\n/)) {
    if (ln[0] !== ":") continue;
    const n = parseInt(ln.substr(1, 2), 16), a = parseInt(ln.substr(3, 4), 16), ty = parseInt(ln.substr(7, 2), 16);
    if (ty === 0) for (let i = 0; i < n; i++) mem[ext + a + i] = parseInt(ln.substr(9 + i * 2, 2), 16);
    else if (ty === 2) ext = parseInt(ln.substr(9, 4), 16) * 16;
    else if (ty === 4) ext = parseInt(ln.substr(9, 4), 16) << 16;
    else if (ty === 1) break;
  }
  const out = new Uint8Array(Math.ceil(mem.length / 128) * 128).fill(255);
  mem.forEach((v, i) => { out[i] = v; });
  return out;
}

/* ---------- STK500v1 (the protocol of the Nano bootloader) ---------- */
let CMD_MS = 2500, INIT_MS = 500;
const hex = a => a.slice(0, 10).map(b => b.toString(16).padStart(2, "0")).join(" ");

class Link {
  constructor(port) {
    this.port = port; this.buf = []; this.waiter = null; this.seen = [];
    this.w = port.writable.getWriter(); this.r = port.readable.getReader();
    this.pump();
  }
  async pump() {
    try {
      for (;;) {
        const { value, done } = await this.r.read();
        if (done) break;
        for (const b of value) this.buf.push(b);
        if (this.waiter) { const f = this.waiter; this.waiter = null; f(); }
      }
    } catch (e) {}
  }
  write(a) { return this.w.write(new Uint8Array(a)); }
  // wait until pred() returns something truthy (wakes up as soon as bytes arrive)
  async until(pred, ms) {
    const t = Date.now();
    for (;;) {
      const r = pred(); if (r) return r;
      const left = ms - (Date.now() - t);
      if (left <= 0) throw new Error("timeout");
      await new Promise(res => { this.waiter = res; setTimeout(res, Math.min(left, 50)); });
    }
  }
  // send a command, wait for 0x14 ... 0x10 (ignores stray bytes in front)
  async cmd(bytes, reply = 2, ms = CMD_MS) {
    this.buf.length = 0;
    await this.write([...bytes, 0x20]);
    try {
      return await this.until(() => {
        const i = this.buf.indexOf(0x14);
        if (i >= 0 && this.buf.length >= i + reply && this.buf[i + reply - 1] === 0x10) return this.buf.splice(0, i + reply).slice(i);
        return null;
      }, ms);
    } catch (e) {
      throw new Error("timeout (" + (this.buf.length ? "received " + hex(this.buf) : "nothing received") + ")");
    }
  }
  async close() {
    try { await this.r.cancel(); } catch (e) {}
    try { this.r.releaseLock(); } catch (e) {}
    try { this.w.releaseLock(); } catch (e) {}
    try { await this.port.close(); } catch (e) {}
  }
}

async function trySync(link, tries) {
  for (let i = 0; i < tries; i++) {
    link.buf.length = 0;
    await link.write([0x30, 0x20]);
    try {
      await link.until(() => { const k = link.buf.indexOf(0x14); return k >= 0 && link.buf[k + 1] === 0x10; }, 120);
      return true;
    } catch (e) { if (link.buf.length) link.seen = link.buf.slice(0, 8); }
    await sleep(20);
  }
  return false;
}

async function flash(data, port, bauds, opts = {}) {
  let link = null, ok = false, diag = [];
  for (const baud of bauds) {
    log(opts.manual ? "Press the RESET button on the Arduino now ... (" + baud + " baud)" : "Connecting to the bootloader at " + baud + " baud ...");
    await port.open({ baudRate: baud });
    link = new Link(port);
    if (!opts.manual) {
      try { await port.setSignals({ dataTerminalReady: false, requestToSend: false }); } catch (e) {}
      await sleep(250);
      try { await port.setSignals({ dataTerminalReady: true, requestToSend: true }); } catch (e) {}
      await sleep(120);
    }
    ok = await trySync(link, opts.manual ? 60 : 25);
    if (ok) break;
    diag.push(baud + " baud: " + (link.seen.length ? "got bytes " + hex(link.seen) : "no reply"));
    await link.close();
  }
  if (!ok) throw new Error("The Arduino bootloader did not answer (" + diag.join("; ") + "). Try another Board type above, the reset-button option, another USB cable, or install with the Arduino IDE.");

  let stage = "starting";
  const retry = async fn => {
    for (let i = 0; ; i++) {
      try { return await fn(); } catch (e) { if (i >= 2) throw e; await sleep(120); link.buf.length = 0; }
    }
  };
  const soft = async (b, r = 2) => { try { await link.cmd(b, r, INIT_MS); } catch (e) {} };   // best effort
  try {
    await sleep(40);
    // same start-up talk that avrdude uses (the bootloader ignores what it does not need)
    stage = "starting the conversation";
    await soft([0x30]); await soft([0x30]);
    await soft([0x41, 0x81], 3); await soft([0x41, 0x82], 3);
    await soft([0x42, 0x86, 0, 0, 1, 1, 1, 1, 3, 0xff, 0xff, 0xff, 0xff, 0x00, 0x80, 0x04, 0x00, 0x00, 0x00, 0x80, 0x00]);
    await soft([0x45, 5, 4, 0xd7, 0xc2, 0]);
    stage = "entering programming mode";
    await retry(() => link.cmd([0x50]));
    const pages = data.length / 128;
    for (let p = 0; p < pages; p++) {
      stage = "writing page " + (p + 1) + " of " + pages;
      const w = p * 64;
      await retry(async () => {
        await link.cmd([0x55, w & 255, w >> 8]);
        await link.cmd([0x64, 0, 128, 0x46, ...data.subarray(p * 128, p * 128 + 128)]);
      });
      setP(p / pages * 0.5); log("Writing page " + (p + 1) + " of " + pages);
    }
    for (let p = 0; p < pages; p++) {
      stage = "checking page " + (p + 1) + " of " + pages;
      const w = p * 64;
      await retry(async () => {
        await link.cmd([0x55, w & 255, w >> 8]);
        const r = await link.cmd([0x74, 0, 128, 0x46], 130);
        for (let i = 0; i < 128; i++) if (r[1 + i] !== data[p * 128 + i]) throw new Error("Verify failed on page " + (p + 1));
      });
      setP(0.5 + p / pages * 0.5); log("Checking page " + (p + 1) + " of " + pages);
    }
    stage = "finishing";
    try { await link.cmd([0x51]); } catch (e) { /* data is already verified; the board may restart without replying */ }
  } catch (e) {
    throw new Error("Stopped while " + stage + ": " + (e.message.startsWith("timeout") ? "the board stopped answering " + e.message.slice(7) : e.message) +
      ". Try again, try the other Board type or the reset-button option, use a short data USB cable, or install with the Arduino IDE.");
  } finally { await link.close(); }
}

goBtn.addEventListener("click", async () => {
  if (!("serial" in navigator)) { log("This browser cannot flash. Open this page in Chrome or Edge on a computer.", "err"); return; }
  if (!sel.value) return;
  goBtn.disabled = true; setP(0);
  try {
    log("Downloading firmware ...");
    const res = await fetch(sel.value, { cache: "no-store" });
    if (!res.ok) throw new Error("Could not download the firmware file.");
    const data = parseHex(await res.text());
    log("Choose your Arduino in the port list ...");
    const port = await navigator.serial.requestPort();
    await flash(data, port, ({ auto: [115200, 57600], old: [57600], new: [115200] })[$("#board").value] || [115200, 57600], { manual: $("#manual").checked });
    setP(1); log("Done! The Arduino now shows NANO ARCADE. Open the Play page next.", "ok");
  } catch (e) {
    setP(0);
    log(e.name === "NotFoundError" ? "No port was chosen."
      : e.name === "NetworkError" || e.name === "InvalidStateError" ? "Cannot open the port. Close the Arduino IDE Serial Monitor and other programs that use it, then unplug and replug the Arduino and try again."
      : (e.message || String(e)), "err");
  } finally { goBtn.disabled = false; }
});

if (!("serial" in navigator)) log("This browser cannot talk to the Arduino. Please use Chrome or Edge on a computer.", "err");
loadVersions();
