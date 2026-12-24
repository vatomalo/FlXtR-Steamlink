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
   SHA-256. Installers and updaters read only this file.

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
        packages.append(dict(target=target, file=path.name, sha256=digest, size=path.stat().st_size, path=path))
    return packages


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
                    packages=[{k: v for k, v in p.items() if k != "path"} for p in packages],
                    url=f"https://github.com/{PROJECT}/releases/tag/{tag}")
    channel = dict(channel=args.channel, **manifest)
    print(json.dumps(channel, indent=2))
    if args.dry_run:
        return
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "som-core-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        (tmp / "som-core-channel.json").write_text(json.dumps(channel, indent=2) + "\n")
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
        pointer = f"som-core-channel-{args.channel}"
        if gh("release", "view", pointer, "-R", PROJECT, check=False).returncode:
            gh("release", "create", pointer, "-R", PROJECT, "--target", full, "--prerelease",
               "--title", f"SOM Ultimate core channel: {args.channel}",
               "--notes", "Pointer for installers: som-core-channel.json names the current core release.",
               capture=False)
        gh("release", "upload", pointer, "-R", PROJECT, "--clobber", str(tmp / "som-core-channel.json"), capture=False)
    print(f"https://github.com/{PROJECT}/releases/tag/{tag}")
    print(f"Channel {args.channel} now points at {tag}.")


if __name__ == "__main__":
    sys.exit(main())
