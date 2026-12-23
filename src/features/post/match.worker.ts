import { matchCuts } from './videomatch';
onmessage = e => postMessage({ m: matchCuts(e.data.a, e.data.b, p => postMessage({ p })) });
