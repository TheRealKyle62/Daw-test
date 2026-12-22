// Example Web Audio Module (WAM 2.0), built with the official SDK. Also a template for writing your own.
import { WebAudioModule, WamNode, addFunctionModule } from '../../vendor/wam-sdk.js';
const ID = 'browser-daw.example.tremolo';
function processor(moduleId) {
  const scope = globalThis, { WamProcessor, WamParameterInfo } = scope.webAudioModules.getModuleScope(moduleId);
  class Tremolo extends WamProcessor {
    constructor(o) { super(o); this.phase = 0; }
    _generateWamParameterInfo() { return { rate: new WamParameterInfo('rate', { type: 'float', label: 'Rate', defaultValue: 5, minValue: 0.1, maxValue: 20, units: 'Hz' }), depth: new WamParameterInfo('depth', { type: 'float', label: 'Depth', defaultValue: 0.5, minValue: 0, maxValue: 1 }) }; }
    _process(start, end, inputs, outputs) {
      const i = inputs[0], o = outputs[0], rate = this._parameterInterpolators.rate.values, depth = this._parameterInterpolators.depth.values;
      for (let n = start; n < end; n++) { const g = 1 - depth[n] * (0.5 - 0.5 * Math.cos(6.283185307 * this.phase)); this.phase = (this.phase + rate[n] / scope.sampleRate) % 1; for (let c = 0; c < o.length; c++) o[c][n] = i.length ? (i[c] ?? i[0])[n] * g : 0; }
    }
    _onTransport() {} _onMidi() {} _onSysex() {} _onMpe() {} _onOsc() {}
  }
  try { scope.registerProcessor(moduleId, Tremolo); } catch { /* registered by an earlier instance */ }
}
export default class TremoloWam extends WebAudioModule {
  constructor(g, c) { super(g, c); Object.assign(this._descriptor, { identifier: ID, name: 'Example Tremolo', vendor: 'Browser DAW', version: '1.0.0' }); }
  async createAudioNode(state) { await WamNode.addModules(this.audioContext, this.moduleId); await addFunctionModule(this.audioContext.audioWorklet, processor, this.moduleId); const n = new WamNode(this, { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2] }); await n._initialize(); if (state) await n.setState(state); return n; }
  async createGui() { const e = document.createElement('div'), info = await this.audioNode.getParameterInfo(), vals = await this.audioNode.getParameterValues(); e.style.cssText = 'padding:14px;display:grid;grid-template-columns:auto 1fr;gap:8px 12px;font:inherit'; for (const id in info) { const l = document.createElement('label'), r = document.createElement('input'); l.textContent = info[id].label; r.type = 'range'; r.min = info[id].minValue; r.max = info[id].maxValue; r.step = 'any'; r.value = vals[id].value; r.setAttribute('aria-label', info[id].label); r.oninput = () => this.audioNode.setParameterValues({ [id]: { id, value: +r.value, normalized: false } }); e.append(l, r); } return e; }
}
