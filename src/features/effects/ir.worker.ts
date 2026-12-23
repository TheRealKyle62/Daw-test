import { deconvolve, integrated, shapeIr, sweep, synthIr, thirdOctaves } from './irdsp';
const fns: Record<string, (...a: any[]) => any> = { synthIr, shapeIr, deconvolve, sweep, thirdOctaves, integrated };
onmessage = e => { const { id, fn, args } = e.data; try { postMessage({ id, out: fns[fn](...args) }); } catch (x) { postMessage({ id, error: (x as Error).message }); } };
