// The one way files leave the app: starts the download and always says the name and size.
import { toast } from '../../model/store';
/** 812 bytes, 34 KB, 5.2 MB, 1.31 GB */
export const sizeText = (n: number) => (n < 1000 ? `${n} bytes` : n < 999500 ? `${Math.round(n / 1000)} KB` : n < 999.95e6 ? `${(n / 1e6).toFixed(1)} MB` : `${(n / 1e9).toFixed(2)} GB`);
/** `note` is added to the message, and `bad` shows it as a warning */
export function deliver(b: Blob, name = (b as File).name, note = '', bad = false) { const a = document.createElement('a'); a.href = URL.createObjectURL(b); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 600000); toast(`Exported ${name}, ${sizeText(b.size)}${note ? `. ${note}` : ''}`, bad ? 'error' : 'info'); }
export const deliverText = (name: string, text: string, type = 'text/plain') => deliver(new Blob([text], { type }), name);
/** The same message for files written into a folder */
export const delivered = (n: number, bytes: number, folder?: string) => toast(`Saved ${n} ${n === 1 ? 'file' : 'files'}, ${sizeText(bytes)}${folder ? `, to ${folder}` : ''}`);
