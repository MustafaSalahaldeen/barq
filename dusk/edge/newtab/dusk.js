// The new tab page and its panel. Nothing here talks to a server: the search is handed to Edge, which uses the
// search engine the user has chosen.
"use strict";
const $ = (s) => document.querySelector(s);
const T = (k) => chrome.i18n.getMessage(k) || k;
const COLORS = { blue: ["24 39 65", "#8BCEFF"], purple: ["44 34 78", "#AC91FF"], green: ["18 56 60", "#65E2B8"], amber: ["66 48 36", "#FFC478"] };
const START = { solid: false, sites: true, clock: true, tint: 62, color: "blue", name: "", picture: "" };
let set = { ...START };

function el(tag, props = {}, ...kids) {
  const e = Object.assign(document.createElement(tag), props);
  e.append(...kids);
  return e;
}
function save(change) {
  Object.assign(set, change);
  show();
  return chrome.storage.local.set(change);
}
function show() {
  const root = document.documentElement;
  root.classList.toggle("solid", set.solid);
  root.style.setProperty("--k", set.tint / 100);
  root.style.setProperty("--tint", (COLORS[set.color] || COLORS.blue)[0]);
  if (!$("main")) return;
  $("#wall").hidden = !set.picture;
  if (set.picture && $("#wall").src !== set.picture) $("#wall").src = set.picture;
  $("#clock").hidden = !set.clock;
  $("#sites").hidden = !set.sites;
  time();
}
function time() {
  const now = new Date(), h = now.getHours(), lang = chrome.i18n.getUILanguage();
  const hello = T(h >= 4 && h < 12 ? "morning" : h >= 12 && h < 17 ? "day" : "evening");
  $("h1").textContent = set.name ? hello + (T("dir") === "rtl" ? "، " : ", ") + set.name : hello;
  $("#clock b").textContent = now.toLocaleTimeString(lang, { hour: "2-digit", minute: "2-digit" });
  $("#clock span").textContent = now.toLocaleDateString(lang, { weekday: "long", day: "numeric", month: "long" });
}
function line(name, control, about) {
  control.setAttribute("aria-label", T(name));
  return el("div", { className: "line" }, el("div", {}, el("b", { textContent: T(name) }), el("small", { textContent: about ? T(about) : "" })), control);
}
function toggle(key) {
  return line(key, el("input", { type: "checkbox", checked: set[key], onchange: (e) => save({ [key]: e.target.checked }) }), key + "_about");
}
/** Made no larger than the screen needs, so that a new tab opens at once. */
async function picture(file) {
  const b = await createImageBitmap(file);
  const k = Math.min(1, 2560 / b.width, 1600 / b.height);
  const c = new OffscreenCanvas(Math.round(b.width * k), Math.round(b.height * k));
  c.getContext("2d").drawImage(b, 0, 0, c.width, c.height);
  const r = new FileReader();
  const done = new Promise((ok, no) => { r.onload = () => ok(r.result); r.onerror = no; });
  r.readAsDataURL(await c.convertToBlob({ type: "image/jpeg", quality: 0.88 }));
  return done;
}
function panel() {
  const p = $("#panel"), tab = !!$("main");
  const head = el("div", { className: "head" }, T("panel"));
  if (tab) head.append(el("button", { textContent: "✕", title: T("close"), onclick: () => { p.hidden = true; $("#open").focus(); } }));
  const range = el("input", { type: "range", min: 0, max: 100, value: set.tint, oninput: (e) => { set.tint = +e.target.value; show(); }, onchange: (e) => save({ tint: +e.target.value }) });
  const dots = el("div", { role: "radiogroup" });
  for (const [k, c] of Object.entries(COLORS)) {
    const d = el("button", { className: "dot", title: k, onclick: () => { save({ color: k }); panel(); } });
    d.setAttribute("role", "radio");
    d.setAttribute("aria-checked", set.color === k);
    d.style.backgroundColor = c[1];
    dots.append(d);
  }
  const file = el("input", { type: "file", accept: "image/*", hidden: true });
  const note = el("small");
  file.onchange = async () => {
    try { await save({ picture: await picture(file.files[0]) }); panel(); } catch { note.textContent = T("bad"); }
  };
  const pick = el("div", {}, file, el("button", { className: "b", textContent: T("choose"), onclick: () => file.click() }));
  if (set.picture) pick.append(" ", el("button", { className: "b", textContent: T("remove"), onclick: () => { save({ picture: "" }); panel(); } }));
  p.replaceChildren(head, toggle("solid"), toggle("sites"), toggle("clock"), line("tint", range), line("color", dots),
    line("named", el("input", { type: "text", maxLength: 40, value: set.name, onchange: (e) => save({ name: e.target.value.trim() }) })), line("picture", pick), note);
}
async function sites() {
  const all = await chrome.topSites.get();
  $("#sites").replaceChildren(...all.slice(0, 5).map((s) => {
    const u = new URL(chrome.runtime.getURL("/_favicon/"));
    u.searchParams.set("pageUrl", s.url);
    u.searchParams.set("size", "32");
    return el("a", { href: s.url, title: s.title }, el("i", { className: "glass" }, el("img", { src: u.href, alt: "" })), el("span", { textContent: s.title || new URL(s.url).hostname }));
  }));
}
(async () => {
  document.documentElement.dir = T("dir");
  document.documentElement.lang = chrome.i18n.getUILanguage();
  set = { ...START, ...(await chrome.storage.local.get(Object.keys(START))) };
  show();
  panel();
  chrome.storage.onChanged.addListener((c) => { for (const k in c) set[k] = c[k].newValue ?? START[k]; show(); });
  if (!$("main")) return;
  document.title = T("title");
  document.querySelectorAll("[data-tip]").forEach((e) => { e.title = T(e.dataset.tip); e.setAttribute("aria-label", e.title); });
  const q = $("#find input");
  q.placeholder = T("search");
  q.setAttribute("aria-label", T("search"));
  $("#find").onsubmit = (e) => {
    e.preventDefault();
    if (q.value.trim()) chrome.search.query({ text: q.value.trim(), disposition: "CURRENT_TAB" });
  };
  $("#open").onclick = () => { $("#panel").hidden = !$("#panel").hidden; };
  addEventListener("keydown", (e) => { if (e.key === "Escape") $("#panel").hidden = true; });
  setInterval(time, 5000);
  sites();
})();
