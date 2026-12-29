// Run with: node tests/ui_audio_buffer.js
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
const posts = [], gets = [], scheduled = [];
let processor, gainNode;
class AudioContext {
    constructor() { this.sampleRate = 8000; this.currentTime = 10; this.destination = {}; }
    resume() { return Promise.resolve(); }
    createGain() { return gainNode = { gain: { value: 1 }, connect() {} }; }
    createMediaStreamSource() { return { connect() {}, disconnect() {} }; }
    createScriptProcessor(size) { assert.equal(size, 1024, 'microphone callbacks should arrive frequently'); return processor = { connect() {}, disconnect() {} }; }
    createBuffer(channels, length, rate) {
        return { duration: length / rate, getChannelData: () => new Float32Array(length) };
    }
    createBufferSource() {
        return { connect() {}, start(time) { scheduled.push(time); }, stop() {}, disconnect() {} };
    }
}
const stream = { getTracks: () => [{ stop() {} }] };
const script = fs.readFileSync('firmware/main/index.html', 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
vm.runInNewContext(script, {
    document: { hidden: false, querySelector: element, addEventListener() {} },
    AudioContext, location: { hostname: 'localhost' },
    navigator: { mediaDevices: { getUserMedia: async () => stream } },
    window: { addEventListener() {} }, setInterval() {}, setTimeout() {},
    fetch(url, options = {}) {
        return new Promise(resolve => {
            (options.method === 'POST' ? posts : gets).push({ url, options, resolve });
        });
    },
});
const tick = () => new Promise(resolve => setImmediate(resolve));
const input = value => processor.onaudioprocess({ inputBuffer: { getChannelData: () => new Float32Array(400).fill(value) } });
const sample = post => new DataView(post.options.body).getInt16(0, true);
async function run() {
    element('#talk').onclick();
    await tick();
    for (const value of [0.1, 0.2, 0.3, 0.4]) input(value);
    await tick();
    assert.equal(posts.length, 1, 'only one audio POST may be in flight');
    assert.equal(posts[0].options.body.byteLength, 800, 'audio is split into 50 ms packets');
    posts[0].resolve({ ok: true });
    await tick();
    assert.equal(posts.length, 2, 'queued audio is sent without another microphone callback');
    assert.ok(sample(posts[1]) > sample(posts[0]), 'queued audio keeps FIFO order');
    element('#talk').onclick();
    posts[1].resolve({ ok: true });
    await tick();
    assert.equal(posts.length, 2, 'stopping cancels queued audio');

    element('#listen').onclick();
    await tick();
    assert.equal(gainNode.gain.value, 2, 'receive volume starts at twice the original level');
    element('#volume').onclick();
    assert.equal(gainNode.gain.value, 4, 'receive volume can be increased');
    element('#volume').onclick();
    assert.equal(gainNode.gain.value, 1, 'receive volume can be restored');
    for (let i = 0; i < 6; i++) {
        assert.equal(gets.length, i + 1);
        gets[i].resolve({ ok: true, arrayBuffer: async () => new ArrayBuffer(800) });
        await tick();
        if (i < 5) assert.equal(scheduled.length, 0, 'playback waits for buffered audio');
    }
    assert.equal(scheduled.length, 6);
    assert.ok(scheduled[0] > 10, 'playback is scheduled in the future');
    assert.ok(Math.abs(scheduled[5] - scheduled[0] - 0.25) < 1e-8, 'buffered packets play consecutively');
    element('#listen').onclick();
    console.log('Audio packets are queued, cancelled, and buffered for playback.');
}
run().catch(error => { console.error(error); process.exitCode = 1; });
