import { verify } from './Lifecycle.mjs';
import { loadJellyCore } from './JellyCore.mjs';

async function read(path) {
    // Exported Unity mesh names can contain literal '#' characters.
    const response = await fetch(path.split('/').map(encodeURIComponent).join('/'));
    if (!response.ok) throw new Error(path + ' HTTP ' + response.status);
    return new Uint8Array(await response.arrayBuffer());
}

try {
    const report = await verify(loadJellyCore, read, (phase, index) => postMessage({ phase, index }));
    postMessage({ report });
} catch (error) {
    postMessage({ error: String(error), stack: error.stack });
}
