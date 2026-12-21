// SPDX-License-Identifier: GPL-2.0+
"use strict";
const assert = require("node:assert/strict");
const page = require("node:fs").readFileSync("../../net/webrecovery/index.html", "utf8");
const elements = {}, events = [];
require("node:vm").runInNewContext(page.split("<script>")[1].split("</script>")[0], {
  document: {getElementById: id => elements[id] ||= {}},
  setInterval() {},
  XMLHttpRequest: class {
    constructor() { this.upload = {}; }
    open() {}
    setRequestHeader() {}
    send() { events.push("upload"); }
    abort() { events.push("abort"); this.onloadend?.(); }
  },
  async fetch(path, options) {
    events.push((options.method || "GET") + " " + path);
    return {ok:true, json: async () => ({phase:"idle"})};
  }
});
setImmediate(() => {
  elements.file.onchange({target:{files:[{size:1,name:"test.img"}]}});
  elements.cancel.onclick();
  setImmediate(() => assert.deepEqual(events,
    ["GET /status", "upload", "abort", "POST /cancel", "GET /status"]));
});
