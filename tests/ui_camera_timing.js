// Run with: node tests/ui_camera_timing.js
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const elements = new Map(), timers = [], handlers = {};
function element(id) {
  if (!elements.has(id)) elements.set(id, {
    value: '0', style: {}, addEventListener() {}, setAttribute() {},
  });
  return elements.get(id);
}
const document = {hidden: false, querySelector: element, addEventListener(name, fn) { (handlers[name] ||= []).push(fn); }};
const script = fs.readFileSync('firmware/main/index.html', 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
vm.runInNewContext(script, {
  document, window: {addEventListener() {}}, location: {hostname: 'rover'}, navigator: {sendBeacon() {}},
  setInterval() {}, setTimeout(fn, delay) { timers.push({fn, delay}); },
});
const image = element('#camera');
assert.match(image.src, /^http:\/\/rover:81\/camera\.jpg\?t=/);
image.onload();
assert.equal(timers.shift().delay, 0);
image.onerror();
assert.equal(timers.shift().delay, 1000);
document.hidden = true;
handlers.visibilitychange.forEach(fn => fn());
image.onload();
const next = timers.shift();
next.fn();
assert.equal(timers.shift().delay, 300);
console.log('Camera refreshes without a fixed success delay and backs off on errors or hidden pages.');
