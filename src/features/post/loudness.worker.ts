import { measure } from './loudness';
onmessage = e => postMessage(measure(e.data.ch, e.data.sr));
