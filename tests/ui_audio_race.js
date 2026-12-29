// Run with: node tests/ui_audio_race.js
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const elements = new Map();
function element(id) {
    if (!elements.has(id)) elements.set(id, {
        value: '0', textContent: '', handlers: {},
        addEventListener(name, fn) { this.handlers[name] = fn; },
        setPointerCapture() {}, setAttribute() {},
    });
    return elements.get(id);
}
const requests = [];
const document = {
    hidden: false,
    querySelector: element,
    addEventListener() {},
};
class AudioContext {
    resume() { return Promise.resolve(); }
    createGain() { return { gain: { value: 1 }, connect() {} }; }
    createMediaStreamSource() { return { connect() {}, disconnect() {} }; }
    createScriptProcessor() { return { connect() {}, disconnect() {} }; }
}
const script = fs.readFileSync('firmware/main/index.html', 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
vm.runInNewContext(script, {
    document, AudioContext, WebSocket: class { constructor() { this.readyState=0; } close() {} }, location: { hostname: 'localhost' },
    navigator: { mediaDevices: { getUserMedia: () => new Promise((resolve, reject) => requests.push({ resolve, reject })) } },
    window: { addEventListener() {} }, setInterval() {}, setTimeout() {},
});
const tick = () => new Promise(resolve => setImmediate(resolve));
const stream = () => {
    const track = { stopped: false, stop() { this.stopped = true; } };
    return { track, getTracks: () => [track] };
};
async function run() {
    const talk = element('#talk');
    const down = () => talk.onclick();
    down(); await tick();
    down();
    down(); await tick();
    assert.equal(requests.length, 2);
    const oldStream = stream(), currentStream = stream();
    requests[1].resolve(currentStream); await tick();
    requests[0].resolve(oldStream); await tick();
    assert.equal(oldStream.track.stopped, true);
    assert.equal(currentStream.track.stopped, false);
    down();
    assert.equal(currentStream.track.stopped, true);
    console.log('Overlapping microphone requests are cleaned up correctly.');
}
run().catch(error => { console.error(error); process.exitCode = 1; });
