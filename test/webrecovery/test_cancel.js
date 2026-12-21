// SPDX-License-Identifier: GPL-2.0+
"use strict";
const assert = require("node:assert/strict");
const page = require("node:fs").readFileSync("../../net/webrecovery/index.html", "utf8");
let uploadId, cancelId;
const elements = {}, events = [];
require("node:vm").runInNewContext(page.split("<script>")[1].split("</script>")[0], {
  document: {getElementById: id => elements[id] ||= {}},
  crypto: require("node:crypto").webcrypto,
  sessionStorage: {getItem() {}, setItem() {}},
  setInterval() {},
  XMLHttpRequest: class {
    constructor() { this.upload = {}; }
    open() {}
    setRequestHeader(k,v) { if (k === "X-Client-Id") uploadId = v; }
    send() { events.push("upload"); }
    abort() { events.push("abort"); this.onloadend?.(); }
  },
  async fetch(path, options) {
    if (path === "/cancel") cancelId = options.headers["X-Client-Id"];
    events.push((options.method || "GET") + " " + path);
    return {ok:true, json: async () => ({phase:"idle"})};
  }
});
setImmediate(() => {
  elements.file.onchange({target:{files:[{size:1,name:"test.img"}]}});
  elements.cancel.onclick();
  assert.match(uploadId, /^[0-9a-f]{32}$/);
  assert.equal(cancelId, uploadId);
  setImmediate(() => assert.deepEqual(events,
    ["GET /status", "upload", "abort", "POST /cancel", "GET /status"]));
});
