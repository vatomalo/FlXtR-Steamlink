#!/usr/bin/env python3
"""Verify and deploy shell/catalog/player and playback activity helpers.

Run in WSL/Linux with SSH access. User libraries and settings are never extracted.
"""
import argparse
import hashlib
import io
import re
import shlex
import subprocess
import tarfile
import tempfile
import uuid
from pathlib import Path

BINARIES = ("greenlink", "greenlink-catalog", "greenlink-player", "greenlink-handoff-game")
MOONLIGHT_FILES = ("moonlight-run.sh", "moonlight/moonlight", "moonlight/flxtr-audio-test", "moonlight/LICENSE", "moonlight/BUILD.txt", "moonlight/SHA256SUMS", "sources/moonlight-flxtr-source.tar.gz")
KARAOKE_FILES = ("karaoke-guide-fetch.sh", "karaoke-run.sh", "karaoke-mic", "assets/karaoke-required-v1")
PAYLOAD_FILES = BINARIES + ("greenlink.sh", "power-activity.sh", "assets/som-ai-proxy-required-v1", "tools/usb_setup.py", "tools/usb_mount_template.sh", "tools/handoff.py", "tools/rom_transfer.py", "tools/tailscale_link.py", "tailscale-arm.json", "cores/gambatte_handoff_libretro.so", "cores/gambatte-handoff.json", "cores/GAMBATTE-COPYING.txt", "sources/gambatte-handoff-source.tar.gz", "cores/fceumm_handoff_libretro.so", "cores/fceumm-handoff.json", "cores/FCEUMM-COPYING.txt", "sources/fceumm-handoff-source.tar.gz")
EXTERNAL_FILES = ("cores/experimental/som_ai_proxy_libretro.so",)
MANIFEST_FILES = PAYLOAD_FILES + EXTERNAL_FILES + MOONLIGHT_FILES + KARAOKE_FILES


def verified_payload(package, destination):
    with tarfile.open(package, "r:gz") as archive:
        members = {}
        for member in archive.getmembers():
            parts = member.name.split("/")
            if parts[0] != "greenlink" or ".." in parts or member.name.startswith("/"):
                raise ValueError(f"Unsafe package path: {member.name}")
            if member.name in members:
                raise ValueError(f"Duplicate package member: {member.name}")
            members[member.name] = member

        def read(name):
            member = members["greenlink/" + name]
            if not member.isfile() or member.size > 16 * 1024 * 1024:
                raise ValueError(f"Invalid payload file: {name}")
            return archive.extractfile(member).read()

        version = read("build-version.txt").decode().strip()
        if not re.fullmatch(r"[0-9a-f]{40}", version):
            raise ValueError("Package must contain a complete commit ID")
        if read("build-source-dirty.txt").strip() != b"0":
            raise ValueError("Commit the source before building a deployment package")
        manifest = read("build-sha256.txt")
        expected = {}
        for line in manifest.decode().splitlines():
            digest, name = line.split()
            if name not in MANIFEST_FILES or name in expected or not re.fullmatch(r"[0-9a-f]{64}", digest):
                raise ValueError("Invalid binary manifest")
            expected[name] = digest
        optional = set(expected) & set(MOONLIGHT_FILES[1:])
        if not set(PAYLOAD_FILES).issubset(expected) or (optional and (optional != set(MOONLIGHT_FILES[1:]) or "moonlight-run.sh" not in expected)):
            raise ValueError("Incomplete binary manifest")
        if set(KARAOKE_FILES) & expected.keys() and not set(KARAOKE_FILES).issubset(expected):
            raise ValueError("Incomplete Karaoke package")
        files = {name: read(name) for name in expected}
        for name, data in files.items():
            if hashlib.sha256(data).hexdigest() != expected[name]:
                raise ValueError(f"Package hash mismatch: {name}")
            if name in BINARIES + EXTERNAL_FILES + ("karaoke-mic", "moonlight/moonlight", "moonlight/flxtr-audio-test") and (data[:5] != b"\x7fELF\x01" or int.from_bytes(data[18:20], "little") != 40):
                raise ValueError(f"Not a 32-bit ARM ELF executable: {name}")
        files["build-version.txt"] = (version + "\n").encode()
        files["build-sha256.txt"] = manifest
        with tarfile.open(destination, "w:gz") as payload:
            for directory in sorted({str(Path(name).parent) for name in files} - {"."}):
                info = tarfile.TarInfo(directory)
                info.type = tarfile.DIRTYPE
                info.mode = 0o755
                payload.addfile(info)
            for name, data in files.items():
                info = tarfile.TarInfo(name)
                info.size = len(data)
                info.mode = 0o755 if name in MANIFEST_FILES and name != "assets/karaoke-required-v1" else 0o644
                payload.addfile(info, io.BytesIO(data))
        return version


REMOTE = r'''
set -eu
app=/home/apps/greenlink
stage=/home/apps/.flxtr-stage-TOKEN
backup=/home/apps/greenlink-backup-TOKEN
upload=/home/apps/.flxtr-upload-TOKEN.tgz
proxy_rel=cores/experimental/som_ai_proxy_libretro.so
proxy_dest=/home/apps/retroarch/cores/experimental/som_ai_proxy_libretro.so
test ! -d "$app/.update-lock"
available=$(df -Pk "$app" | awk 'NR==2 {print $4}')
test "$available" -ge REQUIRED_KB || { echo 'Insufficient space for staging, backup and atomic replacement' >&2; exit 1; }
mkdir "$stage" "$backup"
tar -xzf "$upload" -C "$stage"
cd "$stage"
sha256sum -c build-sha256.txt
for part in greenlink greenlink-catalog greenlink-player; do
    test "$(./$part --version)" = VERSION
done
./greenlink --mtv-genres
if test -f "$stage/$proxy_rel"; then
    if ps | grep '[r]etroarch.exec' | grep -q 'som_ai_proxy_libretro.so'; then
        echo 'Close RetroArch before replacing the SoM proxy.' >&2
        exit 1
    fi
    test -d "$(dirname "$proxy_dest")" || { echo 'RetroArch experimental core directory is missing.' >&2; exit 1; }
fi
cd "$app"
test -x ./greenlink.sh
# Back up exactly the files being replaced, plus private configuration for recovery.
for part in DEPLOY_FILES .no-auto-update; do
    mkdir -p "$backup/$(dirname "$part")"
    if test -e "$part"; then cp -p "$part" "$backup/$part"; fi
done
if test -f "$stage/$proxy_rel" && test -f "$proxy_dest"; then
    mkdir -p "$backup/retroarch/cores/experimental"
    cp -p "$proxy_dest" "$backup/retroarch/cores/experimental/som_ai_proxy_libretro.so"
fi
for part in settings.cfg mtv-weights.tsv mtv-query.txt mtv-fusion-style.txt mtv-vga-subject.txt catalog.local.tsv favorites.tsv tv-progress.tsv; do
    if test -f "$part"; then cp -p "$part" "$backup/$part"; sha256sum "$part"; fi
done > "$backup/private-state-sha256.txt"
changed=0
rollback() {
    result=$?
    if test "$result" -ne 0 && test "$changed" -eq 1; then
        for part in DEPLOY_FILES .no-auto-update; do
            if test -f "$backup/$part"; then
                cp -p "$backup/$part" "$app/$part.rollback"
                mv -f "$app/$part.rollback" "$app/$part"
            else rm -f "$app/$part"; fi
        done
        if test -f "$backup/retroarch/cores/experimental/som_ai_proxy_libretro.so"; then
            cp -p "$backup/retroarch/cores/experimental/som_ai_proxy_libretro.so" "$proxy_dest.rollback"
            mv -f "$proxy_dest.rollback" "$proxy_dest"
        else rm -f "$proxy_dest"; fi
        echo "Deployment failed; previous files restored from $backup" >&2
    fi
}
trap rollback EXIT
changed=1
printf 'Manual feature-branch test; preserve this build until testing is complete.\n' > .no-auto-update
for part in DEPLOY_FILES; do
    mkdir -p "$(dirname "$part")"
    cp -p "$stage/$part" "$part.deploy-new"
    mv -f "$part.deploy-new" "$part"
done
if test -f "$stage/$proxy_rel"; then
    cp -p "$stage/$proxy_rel" "$proxy_dest.deploy-new"
    chmod 755 "$proxy_dest.deploy-new"
    mv -f "$proxy_dest.deploy-new" "$proxy_dest"
    cmp -s "$stage/$proxy_rel" "$proxy_dest"
fi
sha256sum -c build-sha256.txt
for part in greenlink greenlink-catalog greenlink-player; do
    test "$(./$part --version)" = VERSION
done
sha256sum -c "$backup/private-state-sha256.txt"
printf 'Installed commit: %s\nBackup: %s\n' VERSION "$backup"
./greenlink --mtv-genres
echo 'Files verified. Relaunch the app to replace the running process.'
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("--host", default="root@192.168.10.2")
    parser.add_argument("--control-path", help="Existing OpenSSH multiplexing socket")
    parser.add_argument("--verify-only", action="store_true", help="Validate package locally without SSH")
    args = parser.parse_args()
    options = ["-o", "ConnectTimeout=10"]
    if args.control_path:
        options += ["-S", args.control_path]
    with tempfile.TemporaryDirectory(prefix="flxtr-deploy-") as temp:
        payload = Path(temp) / "payload.tgz"
        version = verified_payload(args.package, payload)
        print(f"Verified package: {version}", flush=True)
        if args.verify_only:
            return
        token = uuid.uuid4().hex
        remote = f"/home/apps/.flxtr-upload-{token}.tgz"
        # Allow space for upload, uncompressed staging, old binaries and replacements.
        with tarfile.open(payload) as archive:
            required_kb = (sum(item.size for item in archive) * 4 + payload.stat().st_size) // 1024 + 2048
        preflight = 'test ! -d /home/apps/greenlink/.update-lock && df -Pk /home/apps/greenlink'
        status = subprocess.run(["ssh", *options, args.host, preflight], capture_output=True, text=True, check=True)
        print(status.stdout, end="", flush=True)
        if int(status.stdout.splitlines()[-1].split()[3]) < required_kb:
            raise RuntimeError(f"Need at least {required_kb} KiB free before deployment")
        # Transfer via SSH, avoiding modern scp's SFTP requirement on old firmware.
        with payload.open("rb") as source:
            subprocess.run(["ssh", *options, args.host, "cat > " + shlex.quote(remote)], stdin=source, check=True)
        script = REMOTE.replace("TOKEN", token).replace("VERSION", shlex.quote(version)).replace("REQUIRED_KB", str(required_kb))
        with tarfile.open(payload) as archive:
            deployment_files = " ".join(shlex.quote(m.name) for m in archive
                                          if m.isfile() and m.name != "greenlink/" + EXTERNAL_FILES[0])
        script = script.replace("DEPLOY_FILES", deployment_files)
        subprocess.run(["ssh", *options, args.host, "sh -s"], input=script, text=True, check=True)


if __name__ == "__main__":
    main()
