import { showMenu } from '../../ui/controls';
import { trackMenuItems } from './menu';
export const showMenuFor = (x: number, y: number, id: string) => showMenu(x, y, trackMenuItems(id));
