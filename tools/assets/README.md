# Web asset manifest

`manifest.py` scans the EmptyEpsilon asset tree and writes a deterministic
`assets/manifest.json` describing every file the browser client can fetch. The
format is frozen in [`docs/web/contracts.md`](../../../docs/web/contracts.md)
(section **Asset manifest**):

```json
{
  "version": 1,
  "groups": [
    {
      "id": "core",
      "files": [
        {
          "path": "resources/gui/default.theme.txt",
          "size": 2424,
          "sha256": "…"
        }
      ],
      "bytes": 2424
    }
  ]
}
```

- `path` is POSIX style and relative to the EmptyEpsilon repository root.
- `size` is the byte length and `sha256` the lowercase hex digest.
- `bytes` is the sum of the group's file sizes.
- Files are sorted by `path`; groups are sorted by `id`.
- JSON keys are sorted and indented with two spaces, and the file ends with a
  newline, so the same tree always produces the same bytes.

## Usage

Run from anywhere; the default root is the EmptyEpsilon checkout containing
this directory:

```sh
cd EmptyEpsilon
python3 tools/assets/manifest.py
```

Common invocations:

```sh
# Write somewhere else (useful for sanity checks; don't commit a giant manifest).
python3 tools/assets/manifest.py --out /tmp/ee-assets-manifest.json

# Prefix paths with a CDN/base URL in the emitted manifest.
python3 tools/assets/manifest.py --base-url https://cdn.example/ee/assets

# Fail if assets/manifest.json is stale (CI / pre-commit).
python3 tools/assets/manifest.py --check

# Use an alternate group config or root.
python3 tools/assets/manifest.py --root /path/to/EmptyEpsilon \
  --groups /path/to/groups.json
```

| Flag | Default | Meaning |
|---|---|---|
| `--root` | directory containing `EmptyEpsilon/` (this repo) | Input tree; all config paths are relative to it. |
| `--out` | `<root>/assets/manifest.json` | Output manifest path. |
| `--groups` | `tools/assets/groups.json` | Group config. Relative values resolve against `--root`. |
| `--base-url` | unset | Stored as top-level `base_url` (one trailing `/` is removed). |
| `--check` | off | Compare `--out` with a freshly generated manifest; do not write. |

Exit codes:

- `0` — manifest written, or `--check` found no drift.
- `1` — `--check` found drift (missing/extra/changed groups or files, size or
  SHA-256 changes, wrong version). Each difference is printed as `drift: …`.
- `2` — configuration/input error (bad config JSON, missing required input,
  unreadable/missing manifest under `--check`).

Missing **optional** inputs print a `warning:` and are skipped. Missing
**required** inputs fail with exit code `2`.

When `--check` is used without `--base-url`, the existing `base_url` is
ignored; pass `--base-url` to check it too.

## Group config format

`groups.json`:

```json
{
  "version": 1,
  "exclude": ["**/.DS_Store", "**/Thumbs.db", "**/*~", "*.swp"],
  "groups": {
    "core": {
      "required": true,
      "include": [
        "resources/locale",
        "resources/gui/fonts",
        "resources/gui/*.theme.txt",
        "resources/*.png"
      ]
    },
    "music": {
      "required": false,
      "include": ["resources/music"]
    },
    "mode:*": {
      "required": false,
      "include": ["packs/*.pack"],
      "expand": "stem"
    }
  }
}
```

- `groups` maps a group id to a spec.
- `include` entries are directories (recursively walked), individual files, or
  globs. `*`, `?`, `[...]` and `**` are supported. A directory/file path that
  does not exist counts as a missing input.
- `exclude` entries are globs matched against the POSIX relative path. A
  pattern without `/` also matches the basename. `*` never crosses `/`;
  `**/` matches any number of leading directories.
- `required: true` fails the run if any input is missing or the group ends up
  empty. `required: false` (the default) warns and omits an empty group.
- `expand: "stem"` is required for a group id containing `*`. Each matched
  file becomes its own group, with `*` replaced by the lower-cased file stem,
  e.g. `packs/Angryfly.pack` → group `mode:angryfly`. At most one wildcard
  group is supported. Non-alphanumeric characters other than `.`, `_` and `-`
  become `-`.
- A file may belong to only one group; overlaps are a configuration error.
- Paths must be relative and may not contain `..`. Symlinked files and
  directories are ignored so a manifest can never escape the repository root.

### Current mapping

| Group | Inputs | Why / when loaded |
|---|---|---|
| `core` | `resources/locale`, `resources/gui/fonts`, `resources/gui/*.theme.txt`, top-level `resources/*.png` | Required before first paint: translations, fonts, theme metadata, and the base artwork referenced by the theme/screens. |
| `gui` | `resources/gui` (minus fonts/theme), `resources/cursors`, `resources/images`, `resources/radar` | Fetched when the GUI is first used. Radar icons/cursors are GUI-only. |
| `mode:<name>` | one `packs/*.pack` per mode | Fetched when a scenario/mode backed by that pack is selected. Pack stems are lower-cased for URL-friendly ids. |
| `music` | `resources/music` | Fetched only when music playback is enabled. |
| `mesh` | `resources/mesh` | Fetched only when 3D meshes are used. |
| `skybox` | `resources/skybox` | Fetched only when a skybox is used. |

Assumptions:

- **Locale**: `core` carries `resources/locale/**/*.po`. Scenario-specific
  translations under `scripts/locale/` are not part of this manifest; they
  travel with the Lua script bundle (a different lane).
- **Top-level art**: `resources/*.png` (logos, nebulae, particles, etc.) is in
  `core` because the theme and initial screens reference it directly. The rest
  of `resources/` (`texture/`, `planets/`, `shaders/`) is not assigned here;
  those are renderer assets and will need groups when the renderer lane lands.
  Pointing a group at them is a config-only change.
- **Audio**: `resources/sfx` and `resources/audio` are deliberately excluded
  from the six contract groups. They are large and plan-specific; if the audio
  lane needs them, add `audio`/`sfx` groups to the config.
- **Packs** are treated as opaque blobs. The manifest hashes the `.pack` file,
  not its contents; the browser fetches the pack and the existing
  `PackResourceProvider` reads it as before.
- **Excluded files**: editor/OS droppings (`.DS_Store`, `Thumbs.db`, `*~`,
  `*.swp`) never appear in the manifest. Symlinks are skipped.

## Web loader consumption

The browser loader (`src/client/…`) fetches `assets/manifest.json` once, then
implements the contract:

```cpp
bool ensure_group_loaded(const std::string& group, ProgressCallback progress);
```

1. Look up `group` in the manifest. Unknown groups are a programming error;
   empty groups simply succeed.
2. Fetch each `path` (joined with `base_url` when present) unless Cache
   Storage/IndexedDB already has an entry for its `sha256`. Hashes are the
   cache key, so identical bytes are downloaded once even across groups or
   builds.
3. Verify the downloaded bytes hash to the manifest value; a mismatch is a
   hard error (stale manifest or corrupted cache).
4. Resolve in-game resource requests against the fetched files (the manifest
   maps the same `resources/…` paths the native `DirectoryResourceProvider`
   uses).

Startup loads `core` before first paint. The GUI layer loads `gui` on first
use; scenario selection loads the matching `mode:<name>`; `music`, `mesh` and
`skybox` load lazily when their feature is enabled. A reload with matching
hashes performs no network requests.

## Tests

```sh
cd EmptyEpsilon
python3 -m unittest discover -s tools/assets -p 'test_*.py' -v
```

The tests build temporary asset trees and cover group contents, hashing,
sorting, deterministic output, `--check` drift detection, optional/required
missing inputs, base URLs, symlink/exclude handling, and the shipped config.
