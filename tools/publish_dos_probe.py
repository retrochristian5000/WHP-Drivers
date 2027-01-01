#!/usr/bin/env python3
"""Publish one validated, source-pinned WHPPROBE CI prerelease."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import stat
import subprocess
import tarfile
import tempfile
import zipfile

from verify_dos_mz import verify_mz

MEMBERS = {"WHPPROBE/" + name for name in
           ("WHPPROBE.EXE", "README.TXT", "BUILD.TXT", "LICENSE.TXT")}
LIMIT = 16 * 1024 * 1024


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def validate(directory: Path, source: str, watcom: str) -> list[Path]:
    for sha in (source, watcom):
        if not re.fullmatch(r"[0-9a-f]{40}", sha):
            raise ValueError("expected full lowercase source and toolchain commit IDs")
    stem = f"WHPPROBE-{source[:12]}"
    tgz, zip_path, checksums = (directory / f for f in
                                 (stem + ".tgz", stem + ".zip", "SHA256SUMS"))
    paths = [tgz, zip_path, checksums]
    if {p.name for p in directory.iterdir()} != {p.name for p in paths}:
        raise ValueError("unexpected or missing release assets")
    if any(p.is_symlink() or not p.is_file() or p.stat().st_size > LIMIT
           for p in paths):
        raise ValueError("nonregular or oversized release asset")
    expected = "".join(f"{digest(p.read_bytes())}  {p.name}\n" for p in paths[:2])
    if checksums.read_text(encoding="ascii") != expected:
        raise ValueError("package SHA256SUMS mismatch")
    with tarfile.open(tgz, "r:gz") as archive:
        entries = archive.getmembers()
        if (len(entries) != len(MEMBERS) or {e.name for e in entries} != MEMBERS
                or any(not e.isfile() or e.size > LIMIT for e in entries)):
            raise ValueError("unexpected TGZ members")
        tar_files = {e.name: archive.extractfile(e).read() for e in entries}
    with zipfile.ZipFile(zip_path) as archive:
        entries = archive.infolist()
        if (len(entries) != len(MEMBERS) or {e.filename for e in entries} != MEMBERS
                or any(e.is_dir() or e.file_size > LIMIT or
                       not stat.S_ISREG(e.external_attr >> 16) for e in entries)):
            raise ValueError("unexpected ZIP members")
        if any(archive.read(e) != tar_files[e.filename] for e in entries):
            raise ValueError("TGZ and ZIP disagree")
    binary = tar_files["WHPPROBE/WHPPROBE.EXE"]
    verify_mz(binary)
    manifest = tar_files["WHPPROBE/BUILD.TXT"].decode("ascii").splitlines()
    for line in (f"Source commit: {source}", f"Pinned OpenWatcom commit: {watcom}",
                 f"WHPPROBE.EXE SHA256: {digest(binary)}"):
        if manifest.count(line) != 1:
            raise ValueError("build manifest does not identify validated source/toolchain/binary")
    if tar_files["WHPPROBE/LICENSE.TXT"] != (Path(__file__).resolve().parents[1] / "LICENSE").read_bytes():
        raise ValueError("license notice missing or inconsistent")
    return paths


def gh(repo: str, *args: str, check: bool = True):
    return subprocess.run(["gh", *args, "--repo", repo], check=check,
                          text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def view(repo: str, tag: str):
    result = gh(repo, "release", "view", tag, "--json",
                "tagName,isDraft,isPrerelease,targetCommitish,assets,url", check=False)
    if result.returncode:
        return None
    return json.loads(result.stdout)


def tag_target(repo: str, tag: str, allow_missing: bool = False) -> str | None:
    # gh api has no --repo option: use the fully qualified endpoint.
    result = subprocess.run(["gh", "api", f"repos/{repo}/git/ref/tags/{tag}",
                             "--jq", ".object.sha"], check=False, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        if allow_missing and "HTTP 404" in result.stderr:
            return None
        result.check_returncode()
    return result.stdout.strip()


def verify_remote_assets(repo: str, tag: str, release: dict, paths: list[Path],
                         allow_missing: bool) -> list[Path]:
    remote = [item["name"] for item in release["assets"]]
    wanted = {p.name for p in paths}
    if len(remote) != len(set(remote)) or not set(remote) <= wanted:
        raise ValueError("release has unexpected or duplicate assets")
    missing = [p for p in paths if p.name not in remote]
    if missing and not allow_missing:
        raise ValueError("published release has missing assets")
    with tempfile.TemporaryDirectory() as temp:
        for path in paths:
            if path.name in remote:
                gh(repo, "release", "download", tag, "--pattern", path.name,
                   "--dir", temp)
                if (Path(temp) / path.name).read_bytes() != path.read_bytes():
                    raise ValueError(f"existing release asset differs: {path.name}")
    return missing


def publish(repo: str, source: str, paths: list[Path]) -> str:
    tag = f"whpprobe-{source}"
    existing_target = tag_target(repo, tag, allow_missing=True)
    if existing_target is not None and existing_target != source:
        raise ValueError("existing tag points to another source revision")
    release = view(repo, tag)
    if release is None:
        gh(repo, "release", "create", tag, "--target", source,
           "--draft", "--prerelease", "--latest=false",
           "--title", f"WHPPROBE DOS {source[:12]}",
           "--notes", f"Source: {source}. CI-built 16-bit DOS diagnostic utility; "
                      "MZ structure and simulated probe tests passed. Not an "
                      "installable driver; physical hardware has not been tested.")
        release = view(repo, tag)
    if (not release or release["tagName"] != tag or not release["isPrerelease"]):
        raise ValueError("release identity or prerelease policy mismatch")
    if release["isDraft"]:
        if release["targetCommitish"] != source:
            raise ValueError("draft belongs to another source revision")
        for path in verify_remote_assets(repo, tag, release, paths, True):
            gh(repo, "release", "upload", tag, str(path))
        release = view(repo, tag)
        if not release or not release["isDraft"] or release["targetCommitish"] != source:
            raise ValueError("draft identity changed during upload")
        verify_remote_assets(repo, tag, release, paths, False)
        existing_target = tag_target(repo, tag, allow_missing=True)
        if existing_target is not None and existing_target != source:
            raise ValueError("existing tag changed during draft publication")
        gh(repo, "release", "edit", tag, "--draft=false", "--latest=false")
    release = view(repo, tag)
    if (not release or release["isDraft"] or not release["isPrerelease"]
            or release["tagName"] != tag or tag_target(repo, tag) != source):
        raise ValueError("published tag does not point to exact source")
    verify_remote_assets(repo, tag, release, paths, False)
    return release["url"]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory", required=True, type=Path)
    parser.add_argument("--source-sha", required=True)
    parser.add_argument("--watcom-sha", required=True)
    parser.add_argument("--repo", required=True)
    args = parser.parse_args()
    try:
        paths = validate(args.directory, args.source_sha, args.watcom_sha)
        url = publish(args.repo, args.source_sha, paths)
    except (OSError, ValueError, subprocess.CalledProcessError,
            tarfile.TarError, zipfile.BadZipFile) as error:
        parser.error(str(error) + (f": {error.stderr}" if
                     isinstance(error, subprocess.CalledProcessError) else ""))
    print(f"Verified WHPPROBE prerelease: {url}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
