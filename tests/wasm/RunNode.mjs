import { readFile } from 'node:fs/promises';
import { loadJellyCore } from './JellyCore.mjs';
import { verify } from './Lifecycle.mjs';

const report = await verify(loadJellyCore, path =>
    readFile(new URL(path.split('/').map(encodeURIComponent).join('/'), import.meta.url)));
console.log(JSON.stringify(report));
