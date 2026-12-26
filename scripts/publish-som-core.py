#!/usr/bin/env python3
"""Publish standalone SOM Ultimate core packages as their own GitHub release.

    publish-som-core.py --channel testing|stable --targets LIST|all [--dry-run]

Reads dist/som-core/som-ultimate-VERSION-COMMIT-TARGET.tar.gz (+ .sha256) for
the checked-out commit and:

1. creates the immutable release som-core-VERSION-COMMIT (pre-release on the
   testing channel) holding the packages, their checksums and
   som-core-manifest.json, or keeps it when it already exists;
2. moves the channel pointer: release som-core-channel-CHANNEL carries one
   asset, som-core-channel.json, naming that release, its packages and their
   SHA-256. Installers and updaters read only this file. FlXtR on every
   device reads the testing channel, so a stable core moves testing as well.

A pointer names one release for all devices. It is never moved to a release
that lacks a device the pointer serves now: that device would find no core.
Targets already published for the same commit count, so they can be built one
after the other. Left behind: exit 3, and the message says what to build.

The FlXtR app channels (package-*, Android, desktop) are never touched.
Packages contain no ROM, save, state or ROM-derived art (build-som-core.sh).
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import time

PROJECT = "vatomalo/FlXtR-Steamlink"
TARGETS = ("steamlink-armv7", "android-armv7", "android-arm64", "linux-x86_64", "windows-x86_64")
REPO = Path(os.environ.get("FLXTR_BUILD_SOURCE") or Path(__file__).resolve().parents[1])


def gh_cli():
    storage = Path(os.environ.get("FLXTR_STORAGE", "/opt/dockers/storage"))
    cli = storage / "tools/bin/gh"
    return str(cli) if cli.is_file() else "gh"


def gh(*args, check=True, capture=True):
    return subprocess.run([gh_cli(), *args], check=check, text=True,
                          capture_output=capture)


def sha256(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def collect(version, commit, targets):
    packages = []
    for target in targets:
        path = REPO / "dist/som-core" / f"som-ultimate-{version}-{commit}-{target}.tar.gz"
        if not path.is_file():
            raise SystemExit(f"Missing package for {target}: {path}")
        digest = sha256(path)
        recorded = Path(str(path) + ".sha256").read_text().split()[0]
        if recorded != digest:
            raise SystemExit(f"Checksum file disagrees with {path.name}")
        with tarfile.open(path) as package:
            info = next((m for m in package if Path(m.name).name == "BUILD.txt"), None)
            if info and b"private_server=yes" in package.extractfile(info).read():
                raise SystemExit(f"{path.name} has a private server built in (build/som-server.txt): never published.")
        packages.append(dict(target=target, file=path.name, sha256=digest, size=path.stat().st_size, path=path))
    return packages


def pointer_info(channel):
    """The channel file now, or None when the channel does not exist yet."""
    pointer = f"som-core-channel-{channel}"
    seen = gh("release", "view", pointer, "-R", PROJECT, "--json", "assets", check=False)
    if seen.returncode:
        if "not found" in seen.stderr.lower():
            return None
        raise SystemExit(f"Cannot read the {channel} channel: {seen.stderr.strip()}")
    if not any(a["name"] == "som-core-channel.json" for a in json.loads(seen.stdout)["assets"]):
        return None
    got = gh("release", "download", pointer, "-R", PROJECT, "--pattern", "som-core-channel.json", "--output", "-")
    return json.loads(got.stdout)


def with_published(packages, commit, before):
    """packages, and those a pointer already names for the same commit."""
    out = {p["target"]: p for info in before if info and info["commit"] == commit for p in info["packages"]}
    out.update({p["target"]: p for p in packages})
    return [out[t] for t in TARGETS if t in out]


def dropped(before, packages):
    """Devices the pointer serves now and would lose."""
    have = {p["target"] for p in packages}
    return [p["target"] for p in (before or {}).get("packages", []) if p["target"] not in have]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--channel", choices=("testing", "stable"), default="testing")
    parser.add_argument("--targets", default="steamlink-armv7")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    targets = TARGETS if args.targets == "all" else tuple(args.targets.split(","))
    if any(t not in TARGETS for t in targets):
        raise SystemExit("Unknown target in --targets")
    os.chdir(REPO)
    if subprocess.run(["git", "status", "--porcelain", "--", "src", "patches", "packaging/som-core",
                       "scripts/build-som-core.sh"], capture_output=True, text=True).stdout.strip():
        raise SystemExit("Core sources changed during the build; refusing to publish.")
    full = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    commit = full[:12]
    version = (REPO / "packaging/som-core/VERSION").read_text().strip()
    packages = collect(version, commit, targets)
    tag = f"som-core-{version}-{commit}"
    manifest = dict(name="SOM Ultimate", version=version, commit=full, release=tag,
                    published_utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                    packages=[{k: v for k, v in p.items() if k != "path"} for p in packages],   # those built now
                    url=f"https://github.com/{PROJECT}/releases/tag/{tag}")
    names = ("stable", "testing") if args.channel == "stable" else ("testing",)
    before = {c: pointer_info(c) for c in names}
    reach = with_published(manifest["packages"], full, before.values())
    channels = {c: dict(channel=c, **dict(manifest, packages=reach)) for c in names}
    print(json.dumps(channels[args.channel], indent=2))
    lost = {c: dropped(before[c], reach) for c in names}
    for c in names:
        print(f"Channel {c}: " + (f"NOT moved, no core for {', '.join(lost[c])}" if lost[c] else "moves to this core"))
    if args.dry_run:
        return
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "som-core-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        assets = [str(p["path"]) for p in packages] + [str(p["path"]) + ".sha256" for p in packages]
        exists = gh("release", "view", tag, "-R", PROJECT, "--json", "assets", check=False)
        if exists.returncode == 0:
            have = {a["name"] for a in json.loads(exists.stdout)["assets"]}
            missing = [a for a in assets if Path(a).name not in have]
            if missing:   # same commit, a target built later: add, never replace
                gh("release", "upload", tag, "-R", PROJECT, *missing, capture=False)
            print(f"Release {tag} kept (packages are immutable once published).")
        else:
            notes = (f"SOM Ultimate standalone Libretro core {version}, commit {full}.\n\n"
                     "Core only: bring your own Secret of Mana Turbo ROM. No ROM, save or ROM-derived art "
                     "is included. Each package has README.md (install, update, rollback), BUILD.txt and SHA256SUMS.")
            # Never "latest": update.sh reads the FlXtR package from releases/latest.
            flags = ["--prerelease"] if args.channel == "testing" else ["--latest=false"]
            gh("release", "create", tag, "-R", PROJECT, "--target", full, "--title", f"SOM Ultimate core {version} ({commit})",
               "--notes", notes, *flags, *assets, str(tmp / "som-core-manifest.json"), capture=False)
        for c in names:
            if lost[c]:
                continue
            pointer, file = f"som-core-channel-{c}", tmp / "som-core-channel.json"
            file.write_text(json.dumps(channels[c], indent=2) + "\n")
            if gh("release", "view", pointer, "-R", PROJECT, check=False).returncode:
                gh("release", "create", pointer, "-R", PROJECT, "--target", full, "--prerelease",
                   "--title", f"SOM Ultimate core channel: {c}",
                   "--notes", "Pointer for installers: som-core-channel.json names the current core release.",
                   capture=False)
            gh("release", "upload", pointer, "-R", PROJECT, "--clobber", str(file), capture=False)
            print(f"Channel {c} now points at {tag}.")
    print(f"https://github.com/{PROJECT}/releases/tag/{tag}")
    if any(lost.values()):
        missing = sorted({t for l in lost.values() for t in l})
        print(f"The core is published, but devices are NOT offered it: still missing {', '.join(missing)}.\n"
              "Build SOM Ultimate core > All platforms for this commit.", file=sys.stderr)
        return 3


if __name__ == "__main__":
    sys.exit(main())
