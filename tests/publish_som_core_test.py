"""scripts/publish-som-core.py: which channels move, and that no device loses its core."""
import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("publish", Path(__file__).resolve().parents[1] / "scripts/publish-som-core.py")
publish = importlib.util.module_from_spec(spec)
spec.loader.exec_module(publish)


def info(commit, *targets):
    return dict(commit=commit, packages=[dict(target=t, file=t + commit) for t in targets])


class Channels(unittest.TestCase):
    def test_one_target_does_not_strand_the_others(self):
        self.assertEqual(publish.dropped(info("a", *publish.TARGETS), info("b", "steamlink-armv7")["packages"]), list(publish.TARGETS[1:]))
        self.assertEqual(publish.dropped(info("a", "steamlink-armv7"), info("b", *publish.TARGETS)["packages"]), [])
        self.assertEqual(publish.dropped(None, []), [])

    def test_targets_built_one_after_the_other_add_up(self):
        built = info("b", "android-arm64")["packages"]
        got = publish.with_published(built, "b", [info("b", "steamlink-armv7"), info("a", "windows-x86_64"), None])
        self.assertEqual([p["target"] for p in got], ["steamlink-armv7", "android-arm64"])


if __name__ == "__main__":
    unittest.main()
