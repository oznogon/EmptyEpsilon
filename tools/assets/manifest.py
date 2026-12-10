#!/usr/bin/env python3
"""Generate a deterministic asset manifest for the EmptyEpsilon web client.

The manifest lists every file the browser client can fetch, grouped so that
``ensure_group_loaded()`` can fetch only what a given screen/mode needs.  The
output format is defined in ``docs/web/contracts.md`` (section "Asset
manifest"):

    {
      "version": 1,
      "groups": [
        {
          "id": "core",
          "files": [{"path": "...", "size": 123, "sha256": "..."}],
          "bytes": 123
        }
      ]
    }

Paths are POSIX style and relative to the EmptyEpsilon repository root.  Files
are sorted by path, groups by id, and JSON keys are sorted so repeated runs on
the same tree produce byte-identical output.

Group definitions live in ``tools/assets/groups.json``.  A group's ``include``
entries are either directory paths (recursively included), file paths, or glob
patterns (``*``, ``?``, ``[abc]``, ``**``).  ``exclude`` entries are glob
patterns matched against the POSIX relative path.  See README.md for the full
config format.
"""

from __future__ import annotations

import argparse
import glob
import hashlib
import json
import os
import re
import sys
from functools import lru_cache
from pathlib import Path

MANIFEST_VERSION = 1

SCRIPT_DIR = Path(__file__).resolve().parent
# tools/assets/manifest.py -> tools/assets -> tools -> EmptyEpsilon
DEFAULT_ROOT = SCRIPT_DIR.parents[1]
DEFAULT_GROUPS = SCRIPT_DIR / "groups.json"
DEFAULT_OUT = Path("assets") / "manifest.json"

_GLOB_CHARS = set("*?[")
_ALLOWED_GROUP_KEYS = {"include", "exclude", "required", "expand"}
_CHUNK_SIZE = 1024 * 1024
_MODE_NAME_RE = re.compile(r"[^a-z0-9._-]+")


class ManifestError(Exception):
    """A configuration or input error (exit code 2)."""


class _MissingInput(Exception):
    def __init__(self, pattern: str) -> None:
        super().__init__(pattern)
        self.pattern = pattern


def _stderr_warn(message: str) -> None:
    print("warning: " + message, file=sys.stderr)


def _warn(warn, message: str) -> None:
    warn(message)


def _normalize_pattern(pattern: str) -> str:
    """Validate and normalize a config path/glob to POSIX style."""
    if not isinstance(pattern, str) or not pattern:
        raise ManifestError("empty or non-string path pattern in groups config")
    pattern = pattern.replace("\\", "/")
    while pattern.startswith("./"):
        pattern = pattern[2:]
    pattern = pattern.rstrip("/") or pattern
    if pattern.startswith("/"):
        raise ManifestError("absolute paths are not allowed in groups config: %r" % pattern)
    parts = [part for part in pattern.split("/") if part not in ("", ".")]
    if ".." in parts:
        raise ManifestError("parent references are not allowed in groups config: %r" % pattern)
    return "/".join(parts)


@lru_cache(maxsize=None)
def _pattern_regex(pattern: str):
    """Translate a glob to a regex where ``*`` does not cross ``/``."""
    out = []
    i = 0
    while i < len(pattern):
        char = pattern[i]
        if char == "*":
            if pattern.startswith("**/", i):
                out.append("(?:.*/)?")
                i += 3
            elif pattern.startswith("**", i):
                out.append(".*")
                i += 2
            else:
                out.append("[^/]*")
                i += 1
        elif char == "?":
            out.append("[^/]")
            i += 1
        elif char == "[":
            end = pattern.find("]", i + 1)
            if end == -1:
                out.append(re.escape(char))
                i += 1
            else:
                body = pattern[i + 1 : end]
                if body.startswith("!"):
                    body = "^" + body[1:]
                out.append("[" + body + "]")
                i = end + 1
        else:
            out.append(re.escape(char))
            i += 1
    return re.compile("^" + "".join(out) + "$")


def _matches(rel_path: str, pattern: str) -> bool:
    regex = _pattern_regex(pattern)
    if regex.match(rel_path):
        return True
    if "/" not in pattern:
        return bool(regex.match(rel_path.rsplit("/", 1)[-1]))
    return False


def _is_excluded(rel_path: str, patterns) -> bool:
    return any(_matches(rel_path, pattern) for pattern in patterns)


def _iter_directory(root: Path, rel_dir: str, excludes):
    """Yield (absolute path, relative POSIX path) for regular files."""
    base = root / rel_dir
    for dirpath, dirnames, filenames in os.walk(base, followlinks=False):
        # Never follow symlinked directories: they may point outside the tree.
        dirnames[:] = sorted(
            name
            for name in dirnames
            if not os.path.islink(os.path.join(dirpath, name))
        )
        for name in sorted(filenames):
            path = Path(dirpath) / name
            if path.is_symlink() or not path.is_file():
                continue
            rel_path = path.relative_to(root).as_posix()
            if not _is_excluded(rel_path, excludes):
                yield path, rel_path


def _collect(root: Path, pattern: str, excludes):
    """Collect files for one include entry, raising _MissingInput if absent."""
    target = root / pattern
    if _GLOB_CHARS.intersection(pattern):
        matches = sorted(glob.glob(str(target), recursive=True))
        found = False
        result = []
        for match in matches:
            path = Path(match)
            if path.is_symlink() or not path.is_file():
                continue
            found = True
            rel_path = path.relative_to(root).as_posix()
            if not _is_excluded(rel_path, excludes):
                result.append((path, rel_path))
        if not found:
            raise _MissingInput(pattern)
        return result

    if not target.exists() or target.is_symlink():
        raise _MissingInput(pattern)
    if target.is_dir():
        result = list(_iter_directory(root, pattern, excludes))
        return result
    if target.is_file():
        if _is_excluded(pattern, excludes):
            return []
        return [(target, pattern)]
    raise _MissingInput(pattern)  # sockets, fifos, etc.


def _validate_group_spec(group_id: str, spec) -> dict:
    if not isinstance(spec, dict):
        raise ManifestError("group %r must be an object" % group_id)
    unknown = set(spec) - _ALLOWED_GROUP_KEYS
    if unknown:
        raise ManifestError(
            "group %r has unknown keys: %s" % (group_id, ", ".join(sorted(unknown)))
        )
    include = spec.get("include")
    if not isinstance(include, list) or not include:
        raise ManifestError("group %r needs a non-empty 'include' list" % group_id)
    excludes = spec.get("exclude", [])
    if not isinstance(excludes, list):
        raise ManifestError("group %r 'exclude' must be a list" % group_id)
    required = spec.get("required", False)
    if not isinstance(required, bool):
        raise ManifestError("group %r 'required' must be true or false" % group_id)
    expand = spec.get("expand")
    if expand is not None and expand != "stem":
        raise ManifestError(
            "group %r has unsupported 'expand' value %r (only 'stem' is supported)"
            % (group_id, expand)
        )
    return {
        "include": [_normalize_pattern(item) for item in include],
        "exclude": [_normalize_pattern(item) for item in excludes],
        "required": required,
        "expand": expand,
    }


def load_group_config(path: Path) -> dict:
    try:
        text = Path(path).read_text(encoding="utf-8")
    except OSError as error:
        raise ManifestError("cannot read groups config %s: %s" % (path, error))
    try:
        config = json.loads(text)
    except ValueError as error:
        raise ManifestError("invalid JSON in groups config %s: %s" % (path, error))
    if not isinstance(config, dict):
        raise ManifestError("groups config must contain a JSON object")
    version = config.get("version", MANIFEST_VERSION)
    if version != MANIFEST_VERSION:
        raise ManifestError(
            "unsupported groups config version %r (expected %d)"
            % (version, MANIFEST_VERSION)
        )
    excludes = config.get("exclude", [])
    if not isinstance(excludes, list):
        raise ManifestError("'exclude' must be a list of glob patterns")
    groups = config.get("groups")
    if not isinstance(groups, dict) or not groups:
        raise ManifestError("'groups' must be a non-empty object")

    validated = {}
    wildcard_ids = []
    for group_id, spec in groups.items():
        if not isinstance(group_id, str) or not group_id:
            raise ManifestError("group ids must be non-empty strings")
        if "*" in group_id:
            wildcard_ids.append(group_id)
        validated[group_id] = _validate_group_spec(group_id, spec)
        if "*" in group_id and validated[group_id]["expand"] is None:
            raise ManifestError(
                "group %r contains '*', so it needs \"expand\": \"stem\"" % group_id
            )
    if len(wildcard_ids) > 1:
        raise ManifestError(
            "at most one wildcard group is supported, found: %s"
            % ", ".join(sorted(wildcard_ids))
        )
    return {
        "version": version,
        "exclude": [_normalize_pattern(item) for item in excludes],
        "groups": validated,
    }


def _file_entry(path: Path, rel_path: str) -> dict:
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as handle:
        while True:
            chunk = handle.read(_CHUNK_SIZE)
            if not chunk:
                break
            digest.update(chunk)
            size += len(chunk)
    return {"path": rel_path, "size": size, "sha256": digest.hexdigest()}


def _collect_group(root: Path, group_id: str, spec: dict, global_excludes, warn):
    excludes = list(global_excludes) + spec["exclude"]
    files = {}
    missing = []
    for pattern in spec["include"]:
        try:
            for path, rel_path in _collect(root, pattern, excludes):
                files[rel_path] = path
        except _MissingInput:
            missing.append(pattern)

    for pattern in missing:
        _warn(
            warn,
            "group %r: input %r does not exist%s"
            % (group_id, pattern, "" if spec["required"] else " (optional)"),
        )

    if spec["required"]:
        if missing:
            raise ManifestError(
                "required group %r is missing inputs: %s"
                % (group_id, ", ".join(missing))
            )
        if not files:
            raise ManifestError(
                "required group %r produced no files" % group_id
            )
    elif not files:
        _warn(warn, "group %r has no files; omitting it" % group_id)
        return None
    return files


def _mode_name(stem: str, pattern: str) -> str:
    name = _MODE_NAME_RE.sub("-", stem.lower()).strip("-")
    if not name:
        raise ManifestError(
            "cannot derive a mode name from %r matched by group %r"
            % (stem, pattern)
        )
    return name


def build_manifest(root, config: dict, base_url=None, warn=None) -> dict:
    """Build the manifest dictionary for ``root`` using a loaded config."""
    root = Path(root).resolve()
    if warn is None:
        warn = _stderr_warn
    if not root.is_dir():
        raise ManifestError("root directory does not exist: %s" % root)

    group_files = {}  # group id -> {rel_path: absolute path}
    wildcard_id = None
    wildcard_spec = None

    for group_id, spec in config["groups"].items():
        if "*" in group_id:
            wildcard_id = group_id
            wildcard_spec = spec
            continue
        collected = _collect_group(
            root, group_id, spec, config["exclude"], warn
        )
        if collected is not None:
            group_files[group_id] = collected

    if wildcard_id is not None:
        # Expand e.g. "mode:*" into one group per matched file, using the
        # lower-cased file stem as the name.  Keeping this deterministic means
        # adding a pack changes exactly one group id.
        excludes = list(config["exclude"]) + wildcard_spec["exclude"]
        matches = {}
        missing = []
        for pattern in wildcard_spec["include"]:
            try:
                for path, rel_path in _collect(root, pattern, excludes):
                    matches[rel_path] = path
            except _MissingInput:
                missing.append(pattern)
        for pattern in missing:
            _warn(
                warn,
                "group %r: input %r does not exist%s"
                % (wildcard_id, pattern, "" if wildcard_spec["required"] else " (optional)"),
            )
        if wildcard_spec["required"] and missing:
            raise ManifestError(
                "required group %r is missing inputs: %s"
                % (wildcard_id, ", ".join(missing))
            )
        if not matches:
            _warn(warn, "group %r matched no files; omitting it" % wildcard_id)
        for rel_path in sorted(matches):
            stem = Path(rel_path).stem
            name = _mode_name(stem, wildcard_id)
            expanded_id = wildcard_id.replace("*", name)
            if expanded_id in group_files:
                raise ManifestError(
                    "wildcard group %r expands to duplicate group id %r"
                    % (wildcard_id, expanded_id)
                )
            group_files[expanded_id] = {rel_path: matches[rel_path]}

    # A file may only belong to one group; otherwise the browser cache would
    # store it twice and the download plan would be ambiguous.
    owners = {}
    for group_id in sorted(group_files):
        for rel_path in group_files[group_id]:
            if rel_path in owners:
                raise ManifestError(
                    "file %r is included in both group %r and group %r"
                    % (rel_path, owners[rel_path], group_id)
                )
            owners[rel_path] = group_id

    groups = []
    entries_cache = {}
    for group_id in sorted(group_files):
        files = []
        total = 0
        for rel_path in sorted(group_files[group_id]):
            path = group_files[group_id][rel_path]
            entry = entries_cache.get(rel_path)
            if entry is None:
                entry = _file_entry(path, rel_path)
                entries_cache[rel_path] = entry
            files.append(dict(entry))
            total += entry["size"]
        groups.append({"id": group_id, "files": files, "bytes": total})

    manifest = {"version": MANIFEST_VERSION, "groups": groups}
    if base_url:
        manifest["base_url"] = str(base_url).rstrip("/")
    return manifest


def manifest_bytes(manifest: dict) -> bytes:
    """Serialize deterministically (sorted keys, two-space indent, final LF)."""
    text = json.dumps(manifest, indent=2, sort_keys=True)
    return (text + "\n").encode("utf-8")


def load_manifest(path: Path) -> dict:
    try:
        text = Path(path).read_text(encoding="utf-8")
    except OSError as error:
        raise ManifestError("cannot read manifest %s: %s" % (path, error))
    try:
        manifest = json.loads(text)
    except ValueError as error:
        raise ManifestError("invalid JSON in manifest %s: %s" % (path, error))
    if not isinstance(manifest, dict):
        raise ManifestError("manifest %s is not a JSON object" % path)
    return manifest


def _group_index(manifest: dict, problems) -> dict:
    groups = manifest.get("groups")
    if not isinstance(groups, list):
        problems.append("manifest has no 'groups' list")
        return {}
    index = {}
    for group in groups:
        if not isinstance(group, dict) or "id" not in group:
            problems.append("manifest contains a malformed group entry")
            continue
        group_id = group["id"]
        if group_id in index:
            problems.append("manifest contains duplicate group %r" % group_id)
            continue
        index[group_id] = group
    return index


def _file_index(group: dict, group_id: str, problems) -> dict:
    files = group.get("files")
    if not isinstance(files, list):
        problems.append("group %r has no 'files' list" % group_id)
        return {}
    index = {}
    for entry in files:
        if not isinstance(entry, dict) or "path" not in entry:
            problems.append("group %r contains a malformed file entry" % group_id)
            continue
        index[entry["path"]] = entry
    return index


def diff_manifests(expected: dict, actual: dict):
    """Return human-readable drift descriptions (empty means identical)."""
    problems = []
    if actual.get("version") != expected.get("version"):
        problems.append(
            "version: manifest has %r, expected %r"
            % (actual.get("version"), expected.get("version"))
        )
    if expected.get("base_url") is not None and actual.get("base_url") != expected.get("base_url"):
        problems.append(
            "base_url: manifest has %r, expected %r"
            % (actual.get("base_url"), expected.get("base_url"))
        )

    expected_groups = _group_index(expected, problems)
    actual_groups = _group_index(actual, problems)

    for group_id in sorted(set(expected_groups) - set(actual_groups)):
        problems.append("missing group %r" % group_id)
    for group_id in sorted(set(actual_groups) - set(expected_groups)):
        problems.append("unexpected group %r" % group_id)

    for group_id in sorted(set(expected_groups) & set(actual_groups)):
        expected_files = _file_index(expected_groups[group_id], group_id, problems)
        actual_files = _file_index(actual_groups[group_id], group_id, problems)
        for rel_path in sorted(set(expected_files) - set(actual_files)):
            problems.append("group %r: missing file %r" % (group_id, rel_path))
        for rel_path in sorted(set(actual_files) - set(expected_files)):
            problems.append("group %r: unexpected file %r" % (group_id, rel_path))
        for rel_path in sorted(set(expected_files) & set(actual_files)):
            want = expected_files[rel_path]
            have = actual_files[rel_path]
            if have.get("size") != want.get("size"):
                problems.append(
                    "group %r: %r size is %r, expected %r"
                    % (group_id, rel_path, have.get("size"), want.get("size"))
                )
            elif have.get("sha256") != want.get("sha256"):
                problems.append(
                    "group %r: %r sha256 mismatch" % (group_id, rel_path)
                )

        expected_bytes = expected_groups[group_id].get("bytes")
        actual_bytes = actual_groups[group_id].get("bytes")
        if expected_bytes != actual_bytes:
            problems.append(
                "group %r: bytes is %r, expected %r"
                % (group_id, actual_bytes, expected_bytes)
            )
    return problems


def _resolve_path(root: Path, value: str) -> Path:
    path = Path(value).expanduser()
    if not path.is_absolute():
        path = root / path
    return path


def _summarize(manifest: dict) -> str:
    groups = manifest.get("groups", [])
    files = sum(len(group.get("files", [])) for group in groups)
    total = sum(group.get("bytes", 0) for group in groups)
    return "%d groups, %d files, %d bytes" % (len(groups), files, total)


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Generate the EmptyEpsilon web-client asset manifest.",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    parser.add_argument(
        "--root",
        default=str(DEFAULT_ROOT),
        help="EmptyEpsilon repository root (inputs are relative to it)",
    )
    parser.add_argument(
        "--out",
        default=None,
        help="manifest output path (default: <root>/assets/manifest.json)",
    )
    parser.add_argument(
        "--groups",
        default=None,
        help="group config path; relative paths resolve against --root "
        "(default: tools/assets/groups.json)",
    )
    parser.add_argument(
        "--base-url",
        default=None,
        help="optional URL prefix stored as top-level 'base_url'",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="verify --out matches the tree instead of writing it (exit 1 on drift)",
    )
    return parser


def main(argv=None) -> int:
    args = _build_parser().parse_args(argv)
    root = Path(args.root).expanduser().resolve()
    groups_path = (
        _resolve_path(root, args.groups) if args.groups is not None else DEFAULT_GROUPS
    )
    out_path = (
        _resolve_path(root, args.out) if args.out is not None else root / DEFAULT_OUT
    )

    try:
        config = load_group_config(groups_path)
        manifest = build_manifest(root, config, base_url=args.base_url)

        if args.check:
            actual = load_manifest(out_path)
            problems = diff_manifests(manifest, actual)
            if problems:
                shown = problems[:40]
                for problem in shown:
                    print("drift: " + problem, file=sys.stderr)
                if len(problems) > len(shown):
                    print(
                        "drift: ... and %d more" % (len(problems) - len(shown)),
                        file=sys.stderr,
                    )
                print(
                    "manifest is out of date: %s (%d difference%s)"
                    % (out_path, len(problems), "" if len(problems) == 1 else "s"),
                    file=sys.stderr,
                )
                return 1
            print("manifest is up to date: %s (%s)" % (out_path, _summarize(manifest)))
            return 0

        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(manifest_bytes(manifest))
        print("wrote %s (%s)" % (out_path, _summarize(manifest)))
        return 0
    except ManifestError as error:
        print("error: %s" % error, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
