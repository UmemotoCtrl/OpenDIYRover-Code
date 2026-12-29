// Run with: node tests/ui_drive_pad.js
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const elements = new Map();
function element(id) {
  if (!elements.has(id)) elements.set(id, {
    value: '0', min: '-6000', max: '6000', style: {}, handlers: {},
    addEventListener(name, fn) { this.handlers[name] = fn; },
    setPointerCapture() {}, setAttribute() {},
    getBoundingClientRect() { return {left: 0, top: 0, width: 200, height: 200}; },
  });
  return elements.get(id);
}
const script = fs.readFileSync('firmware/main/index.html', 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
vm.runInNewContext(script, {
  document: {hidden: false, querySelector: element, addEventListener() {}},
  window: {addEventListener() {}}, location: {hostname: 'localhost'},
  navigator: {}, setInterval() {}, setTimeout() {},
});
const pad = element('#pad');
const event = (x, y) => ({button: 0, pointerId: 1, clientX: x, clientY: y, preventDefault() {}});
pad.handlers.pointerdown(event(100, 0));
assert.equal(element('#left').value, 6000);
assert.equal(element('#right').value, 6000);
pad.handlers.pointermove(event(200, 100));
assert.equal(element('#left').value, 6000);
assert.equal(element('#right').value, -6000);
pad.handlers.pointercancel(event(200, 100));
assert.equal(element('#left').value, 0);
assert.equal(element('#right').value, 0);
console.log('Portrait pad mixes drive values and stops on cancellation.');
