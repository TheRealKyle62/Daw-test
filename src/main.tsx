import { expose } from './model/debug';
import '@fontsource/barlow-semi-condensed/500.css'; import '@fontsource/barlow-semi-condensed/600.css'; import './ui/theme.css'; import './ui/phone/phone.css'; import './ui/phone/hold';
import { createRoot } from 'react-dom/client';
import * as store from './model/store'; import * as commands from './model/commands'; import * as engine from './audio/engine'; import * as factory from './model/factory'; import * as storage from './storage/session'; import * as importer from './storage/import'; import * as time from './model/time'; import * as fx from './fx/registry'; import * as ui from './ui/registry';
import { App } from './ui/App'; import './visit';
import.meta.glob(['./features/*/index.ts', './features/*/index.tsx'], { eager: true });
let theme: 'dark' | 'light' = 'dark'; try { theme = localStorage.getItem('daw.theme') === 'light' ? 'light' : 'dark'; } catch { /* storage unavailable */ }
store.setUI({ home: true, theme });
/** Scripting and test access from the browser console */
expose('daw', { ...store, ...commands, ...factory, ...storage, ...importer, engine, time, fx, ui });
createRoot(document.getElementById('root')!).render(<App />);
void import('./storage/session').then(m => m.sweepTemp()).catch(() => {});
