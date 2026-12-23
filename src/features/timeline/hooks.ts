// Extension points for other features that draw in the edit window.
import type { Clip, Session, Track } from '../../model/types';
export interface ClipBox { /** visible part of the clip in canvas pixels */ x0: number; x1: number; y: number; h: number; /** session samples per pixel */ zoom: number; /** timeline sample at canvas x = 0 */ scroll: number; session: Session; track: Track }
export type ClipPainter = (g: CanvasRenderingContext2D, clip: Clip, box: ClipBox) => void;
const painters = new Map<Clip['kind'], ClipPainter>(); let redraw: () => void = () => {};
/** Draw the body of a clip kind yourself, e.g. video thumbnails. The area is already clipped and filled with the clip colour. */
export const registerClipPainter = (kind: Clip['kind'], f: ClipPainter) => void painters.set(kind, f);
export const clipPainter = (kind: Clip['kind']) => painters.get(kind);
/** Ask the timeline to repaint, e.g. when a thumbnail finishes loading */
export const repaintTimeline = () => redraw(); export const setRepaint = (f: () => void) => { redraw = f; };
/** Drag type for media from a list or browser: dataTransfer.setData(MEDIA_DRAG, ids joined with commas) */
export const MEDIA_DRAG = 'application/x-daw-media';
