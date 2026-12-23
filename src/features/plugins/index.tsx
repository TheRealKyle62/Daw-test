import { exposeMore } from '../../model/debug';
import * as wam from './wam'; import * as script from './script'; import { Mackie, dbToPos, posToDb } from './mackie';
exposeMore('daw_ws', wam, script, { Mackie, dbToPos, posToDb });
