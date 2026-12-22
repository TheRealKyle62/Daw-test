import * as wam from './wam'; import * as script from './script'; import { Mackie, dbToPos, posToDb } from './mackie';
Object.assign((window as any).daw_ws ??= {}, wam, script, { Mackie, dbToPos, posToDb });
