import { exposeMore } from '../../model/debug';
import * as wam from './wam'; import * as script from './script'; import * as trust from './trust'; import { Mackie, dbToPos, posToDb } from './mackie';
exposeMore('daw_ws', wam, script, trust, { Mackie, dbToPos, posToDb });
