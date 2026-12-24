// Audio input: opening a device with all voice processing off, and checking what the browser really gave us.
import { audioContext, soundKind, onEngine, startAudio, workletNode } from '../../audio/engine';
import { getUI, onUI, setUI } from '../../model/store';
export interface InputInfo { label: string; deviceId: string; channels: number; rate: number; contextRate: number; processing: { echoCancellation: boolean; noiseSuppression: boolean; autoGainControl: boolean }; reportedLatencyMs: number | null; warnings: string[] }
let stream: MediaStream | null = null, source: MediaStreamAudioSourceNode | null = null, bound: AudioWorkletNode | null = null, info: InputInfo | null = null; const ls = new Set<() => void>();
export const onInput = (f: () => void) => (ls.add(f), () => void ls.delete(f)); export const inputInfo = () => info; const emit = () => ls.forEach(f => f());
export async function listInputs() { return (await navigator.mediaDevices.enumerateDevices()).filter(d => d.kind === 'audioinput'); }
const pref = (k: string) => { try { return localStorage.getItem(k) ?? ''; } catch { return ''; } }, setPref = (k: string, v: string) => { try { localStorage.setItem(k, v); } catch { /* storage unavailable */ } };
export const preferredInput = () => pref('daw.input');
function describe(s: MediaStream, rate: number): InputInfo {
  const t = s.getAudioTracks()[0], g = t.getSettings() as MediaTrackSettings & { latency?: number }; const p = { echoCancellation: !!g.echoCancellation, noiseSuppression: !!g.noiseSuppression, autoGainControl: !!g.autoGainControl }, w: string[] = [];
  const on = Object.entries({ echoCancellation: 'echo cancellation', noiseSuppression: 'noise suppression', autoGainControl: 'automatic gain' }).filter(([k]) => (p as any)[k]).map(x => x[1]); if (on.length) w.push(`The browser kept ${on.join(' and ')} on. Recordings will be altered.`);
  if (g.sampleRate && g.sampleRate !== rate) w.push(`The device runs at ${g.sampleRate / 1000} kHz and the session at ${rate / 1000} kHz, so the browser converts it.`);
  const ch = g.channelCount ?? 1; if (ch <= 2) w.push(`Your browser exposes ${ch === 1 ? 'one input' : 'two inputs'} on this device, even if the interface has more.`);
  return { label: t.label || 'Audio input', deviceId: g.deviceId ?? '', channels: ch, rate: g.sampleRate ?? rate, contextRate: rate, processing: p, reportedLatencyMs: g.latency != null ? g.latency * 1000 : null, warnings: w };
}
function connect() { const c = audioContext(), n = workletNode(); if (!stream || !c || !n || bound === n) return; source?.disconnect(); source = c.createMediaStreamSource(stream); source.connect(n, 0, 0); bound = n; info = describe(stream, c.sampleRate); emit(); }
/** Opens an input. Pass a stream to use it instead of a device (used for virtual loopback). */
export async function openInput(deviceId = preferredInput(), given?: MediaStream): Promise<InputInfo> {
  await startAudio(); if (!given) soundKind(true); const off = { echoCancellation: false, noiseSuppression: false, autoGainControl: false }; let s = given;
  if (!s) { const base = { ...off, channelCount: { ideal: 8 }, sampleRate: { ideal: audioContext()!.sampleRate }, latency: { ideal: 0 } } as MediaTrackConstraints; try { s = await navigator.mediaDevices.getUserMedia({ audio: { ...base, ...(deviceId && { deviceId: { exact: deviceId } }) } }); } catch (e) { const n = (e as Error).name; if (deviceId && n === 'OverconstrainedError') s = await navigator.mediaDevices.getUserMedia({ audio: base }); else { soundKind(!!stream); throw new Error(n === 'NotAllowedError' ? 'the browser was not given permission to use an input. Allow the microphone in the address bar' : n === 'NotFoundError' ? 'no audio input was found' : (e as Error).message); } } }
  closeInput(); soundKind(true); stream = s; const id = s.getAudioTracks()[0].getSettings().deviceId; if (!given && id) setPref('daw.input', id); s.getAudioTracks()[0].addEventListener('ended', () => { if (stream === s) { closeInput(); } }); connect(); setUI({ inputOpen: true }); return info!;
}
export function closeInput() { source?.disconnect(); source = null; bound = null; stream?.getTracks().forEach(t => t.stop()); stream = null; info = null; soundKind(false); setUI({ inputOpen: false }); emit(); }
/** The connection recordings come through. Calibration has to measure this one: a second connection to the same device can wait a different time */ export const inputNode = () => source;
/** The open input, for talkback */ export const inputStream = () => stream; export const inputOpen = () => !!stream && stream.active;
onEngine('viz', () => { if (stream && bound !== workletNode()) connect(); });
// Calibration, saved per device and sample rate
const calKey = () => `daw.latency.${info?.deviceId || 'default'}.${audioContext()?.sampleRate ?? 0}`;
export const calibration = (): number | null => { const v = pref(calKey()); return v ? Number(v) : null; };
export const setCalibration = (v: number | null) => { if (v == null) { try { localStorage.removeItem(calKey()); } catch { /* storage unavailable */ } } else setPref(calKey(), String(v)); emit(); };
/** Samples between the engine producing a sound and that sound coming back in */
export function roundTrip(): { samples: number; measured: boolean } { const c = audioContext(), sr = c?.sampleRate ?? 48000, m = calibration(), man = Number(getUI().recordOffset ?? 0); if (m != null) return { samples: m + man, measured: true }; const est = (c?.outputLatency || c?.baseLatency || 0) + (info?.reportedLatencyMs ?? 10) / 1000; return { samples: Math.round(est * sr) + man, measured: false }; }
let autoOn = false; onUI(() => { const u = getUI(); if (!u.autoMonitor && !autoOn) return; const want: Record<string, boolean> = {}; if (u.autoMonitor) for (const k in u.armed) if (u.armed[k]) want[k] = true; if (JSON.stringify(want) !== JSON.stringify(u.monitor)) setUI({ monitor: want }); autoOn = !!u.autoMonitor; });
