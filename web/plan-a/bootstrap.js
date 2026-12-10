// Plan A / WebGPU bootstrap.
//
// Default: load the static HUD with no native bridge (mock/offline).
// ?wasm=1&server=ws://...: load EmptyEpsilon.js, connect as a client, then HUD.
// ?wasm=1&render=1: load core assets and run the 2D GUI render smoke.
// ?wasm=1&gui=1&server=ws://...: run the 2D-only native GUI client screen.

const params = new URLSearchParams(window.location.search);
const sdlCanvas = document.getElementById('canvas');
if (sdlCanvas) {
  sdlCanvas.addEventListener('pointerdown', () => sdlCanvas.focus());
  sdlCanvas.focus();
}
// Suppress the browser's context menu on right-click anywhere on WebGPU.
document.addEventListener('contextmenu', (event) => event.preventDefault(), true);

// Only explicitly allowlisted URL parameters may override options.ini.
const URL_PREFERENCE_ALLOWLIST = new Map([
  ['lang', 'language'],
  ['language', 'language'],
]);
function allowedPreferenceArgs() {
  const args = [];
  for (const [param, preference] of URL_PREFERENCE_ALLOWLIST) {
    const value = params.get(param);
    if (!value) continue;
    // Locale codes such as "fr", "en_GB", and "pt_BR".
    if (param === 'lang' && !/^[A-Za-z]{2,8}(?:_[A-Za-z0-9]{2,8})?$/.test(value)) continue;
    args.push(`${preference}=${value}`);
  }
  return args;
}
const useWasm = params.get('wasm') === '1';
const renderMode = params.get('render') === '1' || params.get('render_smoke') === '1';
const guiMode = params.get('gui') === '1';
const canvasMode = renderMode || guiMode;

// The launcher stores the server password in sessionStorage instead of the URL
// so it never lands in browser history, proxy logs, or Referer headers. It is
// per-tab and survives reloads, keeping autoconnect reconnect working.
function sessionPassword() {
  try {
    return window.sessionStorage.getItem('ee.server_password') || '';
  } catch (error) {
    return '';
  }
}

function setStatus(text, isError) {
  const node = document.querySelector('[data-testid="connection-status"]') ||
    document.querySelector('#status');
  if (node) {
    node.textContent = text;
    node.dataset.status = isError ? 'error' : 'connecting';
  }
}

if (!useWasm) {
  import('./app.js');
} else {
  const server = params.get('server') || '';
  const password = sessionPassword();
  if (!canvasMode && !server) {
    setStatus('missing ?server=ws://...', true);
    import('./app.js');
  } else {
    setStatus(renderMode ? 'loading wasm renderer' : (guiMode ? 'loading wasm GUI client' : 'loading wasm bridge'));
    let args;
    if (renderMode) {
      args = ['render_smoke=1', 'fullscreen=0'];
      if (params.get('post')) args.push(`test_post_effect=${params.get('post')}`);
      if (params.get('frames')) args.push(`frames=${params.get('frames')}`);
      if (params.get('fixed_delta')) args.push(`fixed_delta=${params.get('fixed_delta')}`);
    } else if (guiMode) {
      args = [
        'gui_client=1',
        'fullscreen=0',
        `server_url=${server}`,
        `crew_position=${params.get('position') || 'helms'}`,
        `ship=${params.get('ship') || ''}`,
      ];
      if (password) args.push(`server_password=${password}`);
      if (params.get('autoconnect') === '1') args.push('autoconnect=1');
      if (params.get('frames')) args.push(`frames=${params.get('frames')}`);
      if (params.get('fixed_delta')) args.push(`fixed_delta=${params.get('fixed_delta')}`);
    } else {
      args = [
        'client_only=1',
        `server_url=${server}`,
        `crew_position=${params.get('position') || 'helms'}`,
        `ship=${params.get('ship') || ''}`,
      ];
      if (password) args.push(`server_password=${password}`);
    }
    args.push(...allowedPreferenceArgs());

    window.Module = {
      // SDL's Emscripten WebGPU surface binds to Module.canvas. The Plan A HUD
      // has no SDL window; render.html supplies an explicit canvas.
      canvas: canvasMode ? document.getElementById('canvas') : undefined,
      // Assets must be installed before the game reads fonts/theme. Holding
      // main() until the core group is in the Emscripten FS keeps startup
      // deterministic and is required for the GUI renderer.
      noInitialRun: true,
      arguments: args,
      print: (text) => console.log(text),
      printErr: (text) => console.error(text),
      onAbort: (what) => {
        setStatus(`wasm aborted: ${what}`, true);
        console.error('wasm aborted:', what);
      },
      onRuntimeInitialized: async () => {
        setStatus(renderMode || guiMode ? 'loading core assets' : 'bridge ready, connecting');
        if (params.get('assets') === '1' || params.get('assets') === 'required' || guiMode) {
          try {
            setStatus('loading core assets');
            const { defaultAssets } = await import('./assets.js');
            const groups = (guiMode || renderMode)
              ? ['core', 'gui', 'sfx', 'mesh', 'skybox']
              : ['core'];
            if (guiMode) {
              // Ship/station/asteroid meshes and their textures live in the
              // resource packs, which native builds load wholesale from packs/.
              // A server-driven client cannot know which scenario ships will
              // appear, so install every available mode pack before main().
              const manifest = await defaultAssets.loadManifest();
              const modeGroups = manifest.groups
                .map((group) => group && group.id)
                .filter((id) => typeof id === 'string' && id.startsWith('mode:'));
              groups.push(...modeGroups);
            }
            for (const group of groups)
              await defaultAssets.ensureGroup(group);
            window.__assetsInstalledBeforeMain = true;
          } catch (error) {
            // Assets are optional for the DOM HUD; the renderer and the native
            // GUI client require them. ?assets=required makes failure fatal.
            if (params.get('assets') === 'required' || guiMode) throw error;
            console.warn('core assets unavailable:', error);
          }
        }
        try {
          if (typeof Module.callMain !== 'function') {
            throw new Error('wasm build does not export Module.callMain (stale build?): rebuild/repackage with current CMake EXPORTED_RUNTIME_METHODS');
          }
          Module.callMain(args);
        } catch (error) {
          if (!error || error.name !== 'ExitStatus') {
            setStatus(`wasm startup failed: ${error}`, true);
            console.error('wasm startup failed:', error);
            return;
          }
        }
        if (guiMode) window.__guiMainStarted = true;
        else if (!renderMode) import('./app.js');
        else window.__renderMainStarted = true;
        if (guiMode || renderMode) {
          const status = document.getElementById('status');
          if (status) status.style.display = 'none';
        }
      },
    };

    const script = document.createElement('script');
    script.src = 'EmptyEpsilon.js';
    script.async = true;
    script.onerror = () => setStatus('failed to load EmptyEpsilon.js', true);
    document.body.appendChild(script);
  }
}
