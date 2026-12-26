"""The relay (tools/som_relay.py): rooms, both directions, refusals."""
import asyncio
import importlib.util
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location("som_relay", Path(__file__).resolve().parent.parent / "tools/som_relay.py")
relay = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(relay)


class RelayTest(unittest.IsolatedAsyncioTestCase):
    async def start(self, **how):
        self.relay = relay.Relay(**how)
        server = await asyncio.start_server(self.relay.call, "127.0.0.1", 0)
        self.addAsyncCleanup(server.wait_closed)
        self.addCleanup(server.close)
        self.port = server.sockets[0].getsockname()[1]

    async def dial(self, text):
        r, w = await asyncio.open_connection("127.0.0.1", self.port)
        self.addCleanup(w.close)
        w.write(text)
        return r, w

    async def line(self, r):
        return (await asyncio.wait_for(r.readline(), 5)).decode().strip()

    async def room(self):
        r, w = await self.dial(b"FLXTR-RELAY1 HOST\n")
        room = (await self.line(r)).split()[1]
        self.assertEqual("WAIT", await self.line(r))
        return r, w, room

    async def test_two_meet_and_talk(self):
        await self.start()
        hr, hw, room = await self.room()
        gr, gw = await self.dial(f"FLXTR-RELAY1 JOIN {room.lower()}\n".encode())
        self.assertEqual(("GO", "GO"), (await self.line(hr), await self.line(gr)))
        big = bytes(range(256)) * 4000
        hw.write(big)
        gw.write(b"pad")
        self.assertEqual(big, await asyncio.wait_for(gr.readexactly(len(big)), 10))
        self.assertEqual(b"pad", await asyncio.wait_for(hr.readexactly(3), 5))
        gw.close()                                         # one goes: the other hears it
        self.assertEqual(b"", await asyncio.wait_for(hr.read(), 5))
        self.assertFalse(self.relay.rooms)

    async def test_wrong_code_and_guessing(self):
        await self.start(tries=2, each=9)
        for want in ("NO No such room", "NO No such room", "NO Too many tries, wait a minute"):
            r, _ = await self.dial(b"FLXTR-RELAY1 JOIN AAAAAA\n")
            self.assertEqual(want, await self.line(r))

    async def test_limits(self):
        await self.start(rooms=1, each=2)
        await self.room()
        r, _ = await self.dial(b"FLXTR-RELAY1 HOST\n")
        self.assertEqual("NO The server is full", await self.line(r))
        await asyncio.sleep(.1)
        r, _ = await self.dial(b"GET / HTTP/1.1\r\n\r\n")
        self.assertEqual("", await self.line(r))

    async def test_room_goes_with_its_host(self):
        await self.start()
        _, w, room = await self.room()
        w.close()
        await asyncio.sleep(.2)
        self.assertFalse(self.relay.rooms)
        r, _ = await self.dial(f"FLXTR-RELAY1 JOIN {room}\n".encode())
        self.assertEqual("NO No such room", await self.line(r))

    async def test_nobody_comes(self):
        await self.start(wait=.1)
        r, _, _ = await self.room()
        self.assertEqual("NO Nobody came", await self.line(r))


if __name__ == "__main__":
    unittest.main()
