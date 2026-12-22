import createJellyModule from './JellyGameWasm.mjs';

const encoder = new TextEncoder();
const decoder = new TextDecoder();

export async function loadJellyCore(options = {}) {
    const module = await createJellyModule(options);
    if (module._JellyApiVersion() !== 1) throw new Error('Unsupported JellyGame WASM ABI');
    return {
        create() { return new Game(module); },
        memory() {
            return { allocatedBytes: module._JellyAllocatedBytes(), linearBytes: module.HEAPU8.byteLength };
        }
    };
}

class Game {
    #module;
    #handle;

    constructor(module) {
        this.#module = module;
        this.#handle = module._JellyCreate();
        this.#check(this.#handle);
    }

    #output() {
        const m = this.#module;
        const ptr = m._JellyOutput(this.#handle);
        const bytes = m._JellyOutputSize(this.#handle);
        return decoder.decode(m.HEAPU8.subarray(ptr, ptr + bytes));
    }

    #check(status) {
        if (status < 0) {
            const error = new Error(this.#output() || 'Invalid or disposed game handle');
            error.code = status;
            throw error;
        }
        return status;
    }

    #upload(text, bytes = null) {
        const m = this.#module;
        const header = encoder.encode(text);
        const size = header.length + (bytes?.byteLength ?? 0);
        if (size > 64 * 1024 * 1024) throw new RangeError('JellyGame upload exceeds 64 MiB');
        // Reserve may grow linear memory and detach all previous heap views.
        const ptr = this.#check(m._JellyReserve(this.#handle, size));
        m.HEAPU8.set(header, ptr);
        if (bytes) m.HEAPU8.set(bytes, ptr + header.length);
        return header.length;
    }

    putAsset(path, bytes) {
        if (bytes instanceof ArrayBuffer) bytes = new Uint8Array(bytes);
        if (typeof path !== 'string' || !(bytes instanceof Uint8Array)) {
            throw new TypeError('Expected a path and a Uint8Array or ArrayBuffer');
        }
        const length = this.#upload(path, bytes);
        this.#check(this.#module._JellyPutAsset(this.#handle, length));
    }

    initialize({ config, participants }) {
        this.#upload(JSON.stringify({ config, participants }));
        this.#check(this.#module._JellyInitialize(this.#handle));
    }

    start() {
        this.#check(this.#module._JellyStart(this.#handle));
    }

    submit(senderId, input) {
        this.#upload(JSON.stringify({ ...input, senderId }));
        return this.#check(this.#module._JellySubmit(this.#handle)) === 1;
    }

    step(ticks = 1) {
        if (!Number.isInteger(ticks) || ticks < 1 || ticks > 50) throw new RangeError('Expected 1 to 50 ticks');
        return this.#check(this.#module._JellyStep(this.#handle, ticks));
    }

    readFrame() {
        this.#check(this.#module._JellyReadFrame(this.#handle));
        return JSON.parse(this.#output());
    }

    reset() {
        this.#check(this.#module._JellyReset(this.#handle));
    }

    dispose() {
        if (this.#handle) {
            this.#check(this.#module._JellyDestroy(this.#handle));
            this.#handle = 0;
        }
    }
}
