// Lazy asset loader for the Plan A Emscripten client.
//
// Implements the browser side of the "Asset manifest" contract in
// docs/web/contracts.md:
//
//   * the manifest is fetched once per loader instance;
//   * `ensureGroup(id)` downloads only the files of that group;
//   * downloads are cached in Cache Storage keyed by SHA-256, so a second
//     `ensureGroup(id)` with matching hashes makes no network request;
//   * size and SHA-256 are verified when the manifest provides them;
//   * files are installed into the Emscripten FS when `Module.FS` exists.
//
// No framework, no build step. Plain ES module.

const CACHE_NAME = 'ee-assets-v1';
// Cache Storage needs a URL key. A reserved .invalid origin never collides
// with a real resource, so a hash-keyed entry cannot be confused with a
// network request for the same path.
const CACHE_ORIGIN = 'https://ee-assets.invalid';
const MANIFEST_VERSION = 1;

export class AssetError extends Error {
  /**
   * @param {string} code stable machine-readable code
   * @param {string} message human-readable description
   * @param {{path?: string, status?: number, cause?: unknown}} [detail]
   */
  constructor(code, message, detail = {}) {
    super(message);
    this.name = 'AssetError';
    this.code = code;
    if (detail.path !== undefined) this.path = detail.path;
    if (detail.status !== undefined) this.status = detail.status;
    if (detail.cause !== undefined) this.cause = detail.cause;
  }
}

function documentBase() {
  if (typeof document !== 'undefined' && document.baseURI) return document.baseURI;
  if (typeof location !== 'undefined' && location.href) return location.href;
  return 'http://localhost/';
}

function toHex(buffer) {
  const view = new Uint8Array(buffer);
  let hex = '';
  for (let i = 0; i < view.length; i += 1) {
    hex += view[i].toString(16).padStart(2, '0');
  }
  return hex;
}

/**
 * Normalize a manifest path to a safe relative POSIX path.
 * Rejects absolute paths and `..` segments so a manifest cannot write outside
 * the Emscripten FS root.
 */
function normalizePath(path) {
  if (typeof path !== 'string' || path.length === 0) {
    throw new AssetError('invalid-path', 'manifest file entry has an empty path');
  }
  const replaced = path.replace(/\\/g, '/');
  const parts = replaced.split('/').filter((part) => part !== '' && part !== '.');
  if (replaced.startsWith('/')) {
    throw new AssetError('invalid-path', `absolute asset paths are not allowed: ${path}`, { path });
  }
  if (parts.includes('..')) {
    throw new AssetError('invalid-path', `asset path escapes the root: ${path}`, { path });
  }
  if (parts.length === 0) {
    throw new AssetError('invalid-path', `asset path has no file name: ${path}`, { path });
  }
  return parts.join('/');
}

function isAbort(error, signal) {
  if (signal && signal.aborted) return true;
  return Boolean(error && error.name === 'AbortError');
}

function report(callback, event) {
  if (typeof callback !== 'function') return;
  try {
    callback(event);
  } catch (error) {
    // A broken progress listener must not break the download.
  }
}

export class AssetLoader {
  /**
   * @param {{
   *   manifestUrl?: string,
   *   baseUrl?: string,
   *   cacheName?: string,
   *   fetch?: typeof fetch,
   *   cacheStorage?: CacheStorage | null,
   *   fs?: object | null,
   * }} [options]
   */
  constructor(options = {}) {
    this.manifestUrl = new URL(
      options.manifestUrl || 'assets/manifest.json',
      documentBase(),
    ).href;
    // Explicit base for file paths. When omitted, the manifest's top-level
    // `base_url` is used, then the document base (manifest paths are relative
    // to the repository root, so this matches the generator's output).
    this.baseUrl = options.baseUrl;
    this.cacheName = options.cacheName || CACHE_NAME;
    this.fetchImpl = options.fetch
      ? options.fetch.bind(globalThis)
      : (...args) => globalThis.fetch(...args);
    this.cacheStorage = options.cacheStorage !== undefined
      ? options.cacheStorage
      : (globalThis.caches || null);
    this.fs = options.fs || null;

    this._manifest = null;
    this._manifestPromise = null;
    this._cachePromise = undefined;
    this._inflight = new Map();
  }

  /** True when Cache Storage is usable; when false, files are re-fetched. */
  get cacheSupported() {
    return Boolean(this.cacheStorage);
  }

  /**
   * Ensure every file of `group` is downloaded, verified, cached and (when
   * `Module.FS` exists) installed into the Emscripten FS.
   *
   * @param {string} id group id from the manifest
   * @param {{
   *   onProgress?: (event: {
   *     group: string,
   *     phase: 'manifest' | 'file' | 'done',
   *     path: string | null,
   *     loaded: number,
   *     total: number,
   *     bytes: number,
   *     totalBytes: number,
   *     cached: number,
   *     fromCache?: boolean,
   *   }) => void,
   *   signal?: AbortSignal,
   * }} [options]
   * @returns {Promise<{group: string, files: number, bytes: number, cached: number}>}
   */
  async ensureGroup(id, options = {}) {
    if (typeof id !== 'string' || id.length === 0) {
      throw new AssetError('invalid-group', 'ensureGroup() needs a non-empty group id');
    }
    const { onProgress = null, signal = null } = options;
    if (signal && signal.aborted) {
      throw new AssetError('aborted', `loading group "${id}" was aborted`, { path: id });
    }

    // Concurrent calls for the same group share one download; the first
    // caller's progress callback and signal win.
    if (this._inflight.has(id)) return this._inflight.get(id);
    const task = this._loadGroup(id, onProgress, signal)
      .finally(() => this._inflight.delete(id));
    this._inflight.set(id, task);
    return task;
  }

  // -------------------------------------------------------------------------
  // Manifest
  // -------------------------------------------------------------------------

  /** Fetch (once) and validate the manifest. */
  async loadManifest(signal = null) {
    if (this._manifest) return this._manifest;
    if (!this._manifestPromise) {
      this._manifestPromise = this._fetchManifest(signal).catch((error) => {
        // Allow a later call to retry after a transient failure.
        this._manifestPromise = null;
        throw error;
      });
    }
    return this._manifestPromise;
  }

  async _fetchManifest(signal) {
    let response;
    try {
      response = await this.fetchImpl(this.manifestUrl, { signal });
    } catch (error) {
      if (isAbort(error, signal)) {
        throw new AssetError('aborted', 'fetching the asset manifest was aborted', {
          path: this.manifestUrl,
          cause: error,
        });
      }
      throw new AssetError(
        'manifest-unavailable',
        `cannot fetch asset manifest ${this.manifestUrl}: ${error && error.message ? error.message : error}`,
        { path: this.manifestUrl, cause: error },
      );
    }

    if (!response.ok) {
      throw new AssetError(
        'manifest-unavailable',
        `cannot fetch asset manifest ${this.manifestUrl}: HTTP ${response.status}`,
        { path: this.manifestUrl, status: response.status },
      );
    }

    let manifest;
    try {
      manifest = await response.json();
    } catch (error) {
      throw new AssetError(
        'manifest-invalid',
        `asset manifest ${this.manifestUrl} is not valid JSON: ${error && error.message ? error.message : error}`,
        { path: this.manifestUrl, cause: error },
      );
    }

    if (!manifest || typeof manifest !== 'object' || Array.isArray(manifest)) {
      throw new AssetError(
        'manifest-invalid',
        `asset manifest ${this.manifestUrl} must be a JSON object`,
        { path: this.manifestUrl },
      );
    }
    if (manifest.version !== undefined && manifest.version !== MANIFEST_VERSION) {
      throw new AssetError(
        'manifest-invalid',
        `asset manifest version ${manifest.version} is not supported (expected ${MANIFEST_VERSION})`,
        { path: this.manifestUrl },
      );
    }
    if (!Array.isArray(manifest.groups)) {
      throw new AssetError(
        'manifest-invalid',
        `asset manifest ${this.manifestUrl} has no "groups" list`,
        { path: this.manifestUrl },
      );
    }

    this._manifest = manifest;
    return manifest;
  }

  _findGroup(manifest, id) {
    const group = manifest.groups.find((entry) => entry && entry.id === id);
    if (!group) {
      const known = manifest.groups
        .map((entry) => (entry && entry.id) || '?')
        .join(', ');
      throw new AssetError(
        'unknown-group',
        `asset group "${id}" is not in the manifest (known: ${known || 'none'})`,
        { path: id },
      );
    }
    if (!Array.isArray(group.files)) {
      throw new AssetError(
        'manifest-invalid',
        `asset group "${id}" has no "files" list`,
        { path: id },
      );
    }
    return group;
  }

  // -------------------------------------------------------------------------
  // Group loading
  // -------------------------------------------------------------------------

  async _loadGroup(id, onProgress, signal) {
    const manifest = await this.loadManifest(signal);
    const group = this._findGroup(manifest, id);
    const entries = group.files.map((entry) => {
      if (!entry || typeof entry !== 'object') {
        throw new AssetError('manifest-invalid', `asset group "${id}" has a malformed file entry`, { path: id });
      }
      return { ...entry, path: normalizePath(entry.path) };
    });

    const total = entries.length;
    const totalBytes = entries.reduce(
      (sum, entry) => sum + (typeof entry.size === 'number' ? entry.size : 0),
      0,
    );

    let loaded = 0;
    let bytes = 0;
    let cached = 0;

    report(onProgress, {
      group: id,
      phase: 'manifest',
      path: null,
      loaded,
      total,
      bytes,
      totalBytes,
      cached,
    });

    for (const entry of entries) {
      if (signal && signal.aborted) {
        throw new AssetError('aborted', `loading group "${id}" was aborted`, { path: entry.path });
      }
      const file = await this._loadFile(entry, id, signal);
      bytes += file.bytes.byteLength;
      if (file.cached) cached += 1;
      this._install(entry.path, file.bytes);
      loaded += 1;
      report(onProgress, {
        group: id,
        phase: 'file',
        path: entry.path,
        loaded,
        total,
        bytes,
        totalBytes,
        cached,
        fromCache: file.cached,
      });
    }

    report(onProgress, {
      group: id,
      phase: 'done',
      path: null,
      loaded,
      total,
      bytes,
      totalBytes,
      cached,
    });

    return { group: id, files: total, bytes, cached };
  }

  async _loadFile(entry, groupId, signal) {
    const key = this._cacheKey(entry);
    const stored = await this._cacheRead(key);
    if (stored) {
      try {
        await this._verify(entry, stored);
        return { bytes: stored, cached: true };
      } catch (error) {
        // A corrupt cache entry is dropped and fetched again.
        await this._cacheDelete(key);
      }
    }

    const bytes = await this._download(entry, groupId, signal);
    await this._verify(entry, bytes);
    await this._cacheWrite(key, bytes);
    return { bytes, cached: false };
  }

  async _download(entry, groupId, signal) {
    const url = this._fileUrl(entry.path);
    let response;
    try {
      response = await this.fetchImpl(url, { signal });
    } catch (error) {
      if (isAbort(error, signal)) {
        throw new AssetError('aborted', `download of "${entry.path}" was aborted`, {
          path: entry.path,
          cause: error,
        });
      }
      throw new AssetError(
        'network-error',
        `cannot fetch "${entry.path}" (group "${groupId}"): ${error && error.message ? error.message : error}`,
        { path: entry.path, cause: error },
      );
    }

    if (!response.ok) {
      throw new AssetError(
        'http-error',
        `cannot fetch "${entry.path}" (group "${groupId}"): HTTP ${response.status}`,
        { path: entry.path, status: response.status },
      );
    }

    try {
      return new Uint8Array(await response.arrayBuffer());
    } catch (error) {
      if (isAbort(error, signal)) {
        throw new AssetError('aborted', `download of "${entry.path}" was aborted`, {
          path: entry.path,
          cause: error,
        });
      }
      throw new AssetError(
        'network-error',
        `cannot read "${entry.path}" (group "${groupId}"): ${error && error.message ? error.message : error}`,
        { path: entry.path, cause: error },
      );
    }
  }

  /** Verify size then SHA-256 (when the manifest provides them). */
  async _verify(entry, bytes) {
    if (typeof entry.size === 'number' && bytes.byteLength !== entry.size) {
      throw new AssetError(
        'size-mismatch',
        `size mismatch for "${entry.path}": got ${bytes.byteLength} bytes, manifest says ${entry.size}`,
        { path: entry.path },
      );
    }

    if (entry.sha256) {
      const subtle = globalThis.crypto && globalThis.crypto.subtle;
      if (!subtle) {
        throw new AssetError(
          'crypto-unavailable',
          `cannot verify "${entry.path}": crypto.subtle is unavailable`,
          { path: entry.path },
        );
      }
      const expected = String(entry.sha256).toLowerCase();
      let actual;
      try {
        actual = toHex(await subtle.digest('SHA-256', bytes));
      } catch (error) {
        throw new AssetError(
          'hash-mismatch',
          `cannot hash "${entry.path}": ${error && error.message ? error.message : error}`,
          { path: entry.path, cause: error },
        );
      }
      if (actual !== expected) {
        throw new AssetError(
          'hash-mismatch',
          `SHA-256 mismatch for "${entry.path}": got ${actual}, manifest says ${expected}`,
          { path: entry.path },
        );
      }
    }
  }

  _fileUrl(path) {
    return new URL(path, this._baseUrl()).href;
  }

  _baseUrl() {
    if (this.baseUrl !== undefined && this.baseUrl !== null) {
      return new URL(this.baseUrl, documentBase());
    }
    if (this._manifest && this._manifest.base_url) {
      return new URL(this._manifest.base_url, documentBase());
    }
    return new URL(documentBase());
  }

  // -------------------------------------------------------------------------
  // Cache Storage
  // -------------------------------------------------------------------------

  _cacheKey(entry) {
    const hash = typeof entry.sha256 === 'string' && /^[0-9a-f]{64}$/i.test(entry.sha256)
      ? entry.sha256.toLowerCase()
      : null;
    const key = hash
      ? `sha256/${hash}`
      : `path/${encodeURIComponent(entry.path)}`;
    return `${CACHE_ORIGIN}/${this.cacheName}/${key}`;
  }

  async _cache() {
    if (this._cachePromise !== undefined) return this._cachePromise;
    this._cachePromise = (async () => {
      if (!this.cacheStorage) return null;
      try {
        return await this.cacheStorage.open(this.cacheName);
      } catch (error) {
        // Private mode or a blocked storage partition: degrade to network.
        return null;
      }
    })();
    return this._cachePromise;
  }

  async _cacheRead(key) {
    const cache = await this._cache();
    if (!cache) return null;
    try {
      const response = await cache.match(key);
      if (!response) return null;
      return new Uint8Array(await response.arrayBuffer());
    } catch (error) {
      return null;
    }
  }

  async _cacheWrite(key, bytes) {
    const cache = await this._cache();
    if (!cache) return;
    try {
      await cache.put(key, new Response(bytes));
    } catch (error) {
      // Quota or a storage partition failure: the download still succeeded.
    }
  }

  async _cacheDelete(key) {
    const cache = await this._cache();
    if (!cache) return;
    try {
      await cache.delete(key);
    } catch (error) {
      // Best effort.
    }
  }

  // -------------------------------------------------------------------------
  // Emscripten FS
  // -------------------------------------------------------------------------

  _currentFs() {
    if (this.fs) return this.fs;
    const Module = globalThis.Module;
    return (Module && Module.FS) || null;
  }

  /**
   * Write a verified file into the Emscripten FS at its manifest path.
   * Manifest paths are repo-root relative; they are installed under `/` so the
   * result does not depend on the FS working directory.
   */
  _install(path, bytes) {
    const FS = this._currentFs();
    if (!FS) return false;
    if (typeof FS.writeFile !== 'function') {
      throw new AssetError(
        'fs-error',
        `cannot install "${path}": Module.FS.writeFile is not a function`,
        { path },
      );
    }

    const target = `/${path}`;
    const dir = target.slice(0, target.lastIndexOf('/')) || '/';
    try {
      this._ensureDir(FS, dir);
      FS.writeFile(target, bytes);
    } catch (error) {
      throw new AssetError(
        'fs-error',
        `cannot install "${path}" into the Emscripten FS: ${error && error.message ? error.message : error}`,
        { path, cause: error },
      );
    }
    return true;
  }

  _ensureDir(FS, dir) {
    if (!dir || dir === '/') return;
    if (typeof FS.mkdirTree === 'function') {
      FS.mkdirTree(dir);
      return;
    }
    const createPath = typeof FS.FS_createPath === 'function'
      ? FS.FS_createPath.bind(FS)
      : (typeof FS.createPath === 'function'
        ? FS.createPath.bind(FS)
        : (typeof globalThis.FS_createPath === 'function'
          ? globalThis.FS_createPath
          : null));
    if (!createPath) {
      throw new AssetError(
        'fs-error',
        `cannot create "${dir}": Module.FS has no mkdirTree/FS_createPath`,
        { path: dir },
      );
    }
    createPath('/', dir.replace(/^\/+/, ''), true, true);
  }
}

// Default singleton for pages that do not need a custom configuration.
export const defaultAssets = new AssetLoader();

if (typeof window !== 'undefined') {
  window.EEAssets = defaultAssets;
}

export default defaultAssets;
