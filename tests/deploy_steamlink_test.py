"""Package rejection and payload isolation tests; no network or device access."""
import hashlib
import importlib.util
import io
from pathlib import Path
import subprocess
import tarfile
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("deploy", Path(__file__).resolve().parents[1] / "scripts/deploy-steamlink.py")
deploy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(deploy)


class DeploymentTest(unittest.TestCase):
    def package(self, root, *, dirty=b"0\n", corrupt=False, extra=None, duplicate=False, moonlight=False, partial=False, karaoke=()):
        elf = b"\x7fELF\x01" + bytes(13) + b"\x28\x00" + bytes(44)
        files = {name: elf if name in deploy.BINARIES else b"#!/bin/sh\nexit 0\n" for name in deploy.PAYLOAD_FILES}
        if moonlight:
            for name in deploy.MOONLIGHT_FILES:
                files[name] = elf if name in ("moonlight/moonlight", "moonlight/flxtr-audio-test") else b"license or source\n"
            if partial:
                del files["moonlight/LICENSE"]
        files["build-version.txt"] = b"a" * 40 + b"\n"
        files["build-source-dirty.txt"] = dirty
        for name in karaoke:
            files[name] = b"karaoke fixture\n"
        names = list(deploy.PAYLOAD_FILES) + [name for name in deploy.MOONLIGHT_FILES if name in files] + list(karaoke)
        files["build-sha256.txt"] = "".join(f"{hashlib.sha256(files[name]).hexdigest()}  {name}\n" for name in names).encode()
        files["settings.cfg"] = b"must not be installed\n"
        if corrupt:
            files["greenlink"] += b"corrupt"
        path = root / "package.tgz"
        with tarfile.open(path, "w:gz") as archive:
            for name, data in files.items():
                info = tarfile.TarInfo("greenlink/" + name)
                info.size = len(data)
                archive.addfile(info, io.BytesIO(data))
            if extra:
                archive.addfile(tarfile.TarInfo(extra))
            if duplicate:
                archive.addfile(tarfile.TarInfo("greenlink/greenlink"))
        return path

    def test_verified_payload_excludes_private_files(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "payload.tgz"
            self.assertEqual(deploy.verified_payload(self.package(root), output), "a" * 40)
            with tarfile.open(output) as archive:
                self.assertEqual(set(archive.getnames()), set(deploy.PAYLOAD_FILES) | {"assets", "tools", "cores", "sources", "build-version.txt", "build-sha256.txt"})

    def test_invalid_packages_rejected(self):
        for options in ({"dirty": b"1\n"}, {"corrupt": True}, {"extra": "greenlink/../../settings.cfg"}, {"extra": "other/greenlink"}, {"duplicate": True}):
            with self.subTest(options=options), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                with self.assertRaises(ValueError):
                    deploy.verified_payload(self.package(root, **options), root / "payload.tgz")

    def test_remote_shell_syntax(self):
        script = deploy.REMOTE.replace("TOKEN", "a" * 32).replace("VERSION", "b" * 40).replace("REQUIRED_KB", "12345")
        subprocess.run(["sh", "-n"], input=script, text=True, check=True)

    def test_bundled_client_is_in_verified_payload(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            deploy.verified_payload(self.package(root, moonlight=True), root / "payload.tgz")
            with tarfile.open(root / "payload.tgz") as archive:
                self.assertTrue(set(deploy.MOONLIGHT_FILES).issubset(archive.getnames()))

    def test_incomplete_bundle_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with self.assertRaises(ValueError):
                deploy.verified_payload(self.package(root, moonlight=True, partial=True), root / "payload.tgz")

    def test_karaoke_helpers_are_in_verified_payload(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "payload.tgz"
            deploy.verified_payload(self.package(root, karaoke=deploy.KARAOKE_FILES), output)
            with tarfile.open(output) as archive:
                for name in deploy.KARAOKE_FILES:
                    self.assertEqual(archive.extractfile(name).read(), b"karaoke fixture\n")

    def test_karaoke_package_missing_fetch_helper_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            karaoke = tuple(name for name in deploy.KARAOKE_FILES if name != "karaoke-guide-fetch.sh")
            with self.assertRaisesRegex(ValueError, "Incomplete Karaoke package"):
                deploy.verified_payload(self.package(root, karaoke=karaoke), root / "payload.tgz")


if __name__ == "__main__":
    unittest.main()
