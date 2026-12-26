#!/usr/bin/env python3
"""Relay for playing Secret of Mana together when no direct way exists.

Both players call this server. The host gets a room code, the guest enters it,
then the server passes bytes between the two and looks at none of them. It
stores nothing: no game, no save, no name, no address in its log.

    FLXTR-RELAY1 HOST          -> ROOM ABCDEF, then WAIT until the guest is there
    FLXTR-RELAY1 JOIN ABCDEF   -> GO (both), or NO <reason>
"""
import argparse
import asyncio
import secrets
import time

LETTERS = "ABCDEFGHJKLMNPRSTUVWXYZ"          # nothing that looks like another
CHUNK = 65536


class Relay:
    def __init__(self, rooms=50, each=4, wait=1800.0, idle=30.0, tries=20, clock=time.monotonic):
        self.rooms, self.most, self.each, self.wait, self.idle = {}, rooms, each, wait, idle
        self.tries, self.clock, self.misses, self.lines, self.playing = tries, clock, {}, {}, 0

    def code(self):
        while True:
            room = "".join(secrets.choice(LETTERS) for _ in range(6))
            if room not in self.rooms:
                return room

    def guessing(self, who):
        """Too many wrong codes from one address in a minute."""
        now = self.clock()
        self.misses = {w: [t for t in at if now - t < 60] for w, at in self.misses.items()}
        self.misses = {w: at for w, at in self.misses.items() if at}
        return len(self.misses.get(who, ())) >= self.tries

    async def pipe(self, reader, writer):
        while True:
            data = await asyncio.wait_for(reader.read(CHUNK), self.idle)
            if not data:
                return
            writer.write(data)
            await asyncio.wait_for(writer.drain(), self.idle)

    async def join(self, host, guest):
        self.playing += 1
        print(f"a game begins, {self.playing} now", flush=True)
        try:
            for _, writer in (host, guest):
                writer.write(b"GO\n")
            ways = [asyncio.ensure_future(self.pipe(host[0], guest[1])),
                    asyncio.ensure_future(self.pipe(guest[0], host[1]))]
            _, left = await asyncio.wait(ways, return_when=asyncio.FIRST_COMPLETED)
            for way in left:
                way.cancel()
            await asyncio.gather(*ways, return_exceptions=True)
        finally:
            self.playing -= 1
            print(f"a game ends, {self.playing} now", flush=True)

    async def host(self, reader, writer):
        if len(self.rooms) + self.playing >= self.most:
            writer.write(b"NO The server is full\n")
            return
        room, guest = self.code(), asyncio.get_running_loop().create_future()
        self.rooms[room] = guest
        gone = None
        try:
            writer.write(f"ROOM {room}\nWAIT\n".encode())
            gone = asyncio.ensure_future(reader.read(1))      # a host says nothing before GO
            await asyncio.wait({gone, guest}, timeout=self.wait, return_when=asyncio.FIRST_COMPLETED)
            if not guest.done():
                if not gone.done():
                    writer.write(b"NO Nobody came\n")
                return
        finally:
            self.rooms.pop(room, None)
            if gone and not gone.done():
                gone.cancel()
                await asyncio.gather(gone, return_exceptions=True)
        their_reader, their_writer, over = guest.result()
        try:
            if not gone.done() or gone.cancelled():
                await self.join((reader, writer), (their_reader, their_writer))
        finally:
            over.set()

    async def guest(self, reader, writer, room, who):
        if self.guessing(who):
            writer.write(b"NO Too many tries, wait a minute\n")
            return
        waiting = self.rooms.pop(room, None)
        if waiting is None or waiting.done():
            self.misses.setdefault(who, []).append(self.clock())
            writer.write(b"NO No such room\n")
            return
        over = asyncio.Event()
        waiting.set_result((reader, writer, over))
        await over.wait()

    async def call(self, reader, writer):
        who = (writer.get_extra_info("peername") or ("?",))[0]
        self.lines[who] = self.lines.get(who, 0) + 1
        try:
            if self.lines[who] > self.each:
                writer.write(b"NO Too many lines from there\n")
                return
            words = (await asyncio.wait_for(reader.readuntil(b"\n"), 10)).decode("ascii", "replace").split()
            if words == ["FLXTR-RELAY1", "HOST"]:
                await self.host(reader, writer)
            elif len(words) == 3 and words[:2] == ["FLXTR-RELAY1", "JOIN"]:
                await self.guest(reader, writer, words[2].upper(), who)
        except (OSError, asyncio.TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError):
            pass
        finally:
            self.lines[who] -= 1
            if not self.lines[who]:
                del self.lines[who]
            writer.close()
            try:
                await asyncio.wait_for(writer.wait_closed(), 5)
            except (OSError, asyncio.TimeoutError):
                pass


async def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--listen", default="0.0.0.0")
    p.add_argument("--port", type=int, default=43936)
    p.add_argument("--rooms", type=int, default=50)
    p.add_argument("--each", type=int, default=4, help="lines from one address")
    a = p.parse_args()
    server = await asyncio.start_server(Relay(a.rooms, a.each).call, a.listen, a.port, limit=CHUNK)
    print(f"relay on port {a.port}", flush=True)
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
