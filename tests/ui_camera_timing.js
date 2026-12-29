// Run with: node tests/ui_camera_timing.js
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const elements = new Map(), timers = [], handlers = {};
function element(id) {
  if (!elements.has(id)) elements.set(id, {
    value: '0', style: {}, addEventListener() {}, setAttribute() {}, removeAttribute(name) { delete this[name]; },
  });
  return elements.get(id);
}
const document = {hidden: false, querySelector: element, addEventListener(name, fn) { (handlers[name] ||= []).push(fn); }};
const script = fs.readFileSync('firmware/main/index.html', 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
vm.runInNewContext(script, {
  document, window: {addEventListener() {}}, location: {hostname: 'rover'}, navigator: {sendBeacon() {}},
  setInterval() {}, clearTimeout() {}, setTimeout(fn, delay) { timers.push({fn, delay}); },
});
const image = element('#camera');
assert.match(image.src, /^http:\/\/rover:81\/stream\?t=/);
image.onerror();
const retry = timers.shift();
assert.equal(retry.delay, 1000);
retry.fn();
assert.match(image.src, /\/stream\?/);
document.hidden = true;
handlers.visibilitychange.forEach(fn => fn());
assert.equal(image.src, undefined);
document.hidden = false;
handlers.visibilitychange.forEach(fn => fn());
assert.match(image.src, /\/stream\?/);
console.log('Camera stream reconnects and pauses while hidden.');
