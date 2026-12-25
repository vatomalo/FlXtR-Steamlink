import argparse, struct, unittest, zlib
import som_look_import as m


def png(rows, colour=6):
    raw = b"".join(b"\0" + b"".join(bytes(p[:4 if colour == 6 else 3]) for p in r) for r in rows)
    def chunk(k, d): return struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, colour, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def args(**k):
    d = dict(id="t.crown", name="Crown", slot="head", socket="crown", sided=False, bodies=None, none=["back"], behind=None)
    d.update(k); return argparse.Namespace(**d)


N, O, G, L, R = (0, 0, 0, 0), (10, 8, 9, 255), (200, 160, 40, 255), (240, 210, 90, 255), (200, 30, 60, 255)


class Import(unittest.TestCase):
    def picture(self):
        rows = [[N] * 64 for _ in range(64)]
        for x, p in enumerate((O, G, R, L, O)): rows[20][30 + x] = p
        rows[21][31] = G
        return rows

    def test_round(self):
        w, h, rows = m.read_png(png(self.picture()))
        self.assertEqual((w, h, rows[20][31]), (64, 64, G))
        text = m.convert({"front": rows}, m.read_template("socket front crown 32 22\n"), args())
        self.assertIn("view front crown -2 -2\n|odMlo\n|.d...\n", text)
        self.assertIn("view back none", text)
        self.assertIn("accent c81e3c", text)

    def test_refused(self):
        good = png(self.picture())
        for bad in (b"", good[:20], good[:60], b"GIF89a" + good):
            with self.assertRaises((ValueError, struct.error, zlib.error)): m.read_png(bad)
        rows = m.read_png(good)[2]
        with self.assertRaises(ValueError): m.convert({"front": rows}, {}, args())
        with self.assertRaises(ValueError): m.convert({"front": [[N] * 4]}, {("front", "crown"): (0, 0)}, args())


if __name__ == "__main__": unittest.main()
