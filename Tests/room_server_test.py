#!/usr/bin/env python3
"""Tests Server/room_server.py over real connections: python3 Tests/room_server_test.py"""

import asyncio
import socket
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Server"))
import room_server  # noqa: E402


class RoomServerTest(unittest.IsolatedAsyncioTestCase):
    async def serve(self, **options):
        server = await room_server.start("127.0.0.1", 0, **options)
        self.addCleanup(server.close)
        self.port = server.sockets[0].getsockname()[1]

    async def asyncSetUp(self):
        await self.serve()

    async def connect(self, line):
        reader, writer = await asyncio.open_connection("127.0.0.1", self.port, limit=1 << 20)
        self.addCleanup(writer.close)
        writer.write(line.encode() + b"\n")
        return reader, writer

    async def line(self, reader):
        return (await asyncio.wait_for(reader.readline(), 3)).decode().rstrip("\n")

    async def pair(self):
        a = await self.connect("CREATE 1 Ann")
        code = (await self.line(a[0])).removeprefix("ROOM ")
        b = await self.connect(f"JOIN 1 {code.lower()} ベン")
        self.assertEqual(await self.line(b[0]), f"JOINED {code} Ann")
        self.assertEqual(await self.line(a[0]), "PEER ベン")
        self.tokens = [(await self.line(each[0])).removeprefix("UDP ") for each in (a, b)]
        return code, a, b

    async def test_messages_go_to_the_other_player_only(self):
        _, a, b = await self.pair()
        a[1].write(b"TELL hello there\nPING\n")
        self.assertEqual(await self.line(b[0]), "FROM hello there")
        self.assertEqual(await self.line(a[0]), "PONG")

    async def test_leaving_keeps_the_room_for_the_other(self):
        code, a, b = await self.pair()
        a[1].close()
        self.assertEqual(await self.line(b[0]), "LEFT")
        c = await self.connect(f"JOIN 1 {code} Cid")
        self.assertEqual(await self.line(c[0]), f"JOINED {code} ベン")
        self.assertEqual(await self.line(b[0]), "PEER Cid")

    async def test_refusals(self):
        code, _, _ = await self.pair()
        for line, reason in (
            (f"JOIN 1 {code} X", "full"),
            ("JOIN 1 ZZZZZ X", "no room"),
            ("CREATE 9 X", "versions"),
        ):
            reader, _ = await self.connect(line)
            answer = await self.line(reader)
            self.assertTrue(answer.startswith("SORRY ") and reason in answer, answer)
            self.assertEqual(await reader.read(), b"")

    async def test_bad_input_closes_only_that_connection(self):
        _, a, b = await self.pair()
        for data in (b"GET / HTTP/1.1\r\n", b"\xff\xfe\n", b"A" * 100000 + b"\n"):
            reader, writer = await asyncio.open_connection("127.0.0.1", self.port)
            writer.write(data)
            try:
                self.assertEqual(await asyncio.wait_for(reader.read(), 3), b"")
            except ConnectionError:
                pass
            writer.close()
        a[1].write(b"TELL still here\n")
        self.assertEqual(await self.line(b[0]), "FROM still here")

    async def test_too_many_messages(self):
        _, a, b = await self.pair()
        a[1].write(b"TELL x\n" * 2000)
        lines = [await self.line(b[0]) for _ in range(room_server.MAX_LINES_PER_SECOND + 1)]
        self.assertEqual(lines[-1], "LEFT")

    async def test_silent_player_is_dropped(self):
        room_server.SILENCE_SECONDS, old = 0.3, room_server.SILENCE_SECONDS
        self.addCleanup(setattr, room_server, "SILENCE_SECONDS", old)
        _, a, b = await self.pair()
        for _ in range(5):
            b[1].write(b"PING\n")
            await asyncio.sleep(0.1)
        lines = [await self.line(b[0]) for _ in range(6)]
        self.assertIn("LEFT", lines)

    async def test_limits_per_address(self):
        await self.serve(max_per_address=1)
        first = await self.connect("CREATE 1 A")
        await self.line(first[0])
        second = await self.connect("CREATE 1 B")
        self.assertIn("full", await self.line(second[0]))

    async def test_delay_keeps_the_order(self):
        await self.serve(delay_ms=50, jitter_ms=30)
        _, a, b = await self.pair()
        begin = asyncio.get_running_loop().time()
        for i in range(50):
            a[1].write(f"TELL {i}\n".encode())
        got = [await self.line(b[0]) for _ in range(50)]
        self.assertEqual(got, [f"FROM {i}" for i in range(50)])
        self.assertGreaterEqual(asyncio.get_running_loop().time() - begin, 0.05)

    def hello(self, token, own="192.168.1.5:4000"):
        udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(udp.close)
        udp.bind(("127.0.0.1", 0))
        udp.sendto(f"DUEL HELLO {token} {own}".encode(), ("127.0.0.1", self.port))
        return udp.getsockname()[1]

    async def test_players_learn_each_others_address(self):
        _, a, b = await self.pair()
        for junk in ("wrong", "\xff", self.tokens[0] + " x"):
            self.hello(junk)
        port_a = self.hello(self.tokens[0], "192.168.1.5:4000")
        await asyncio.sleep(0.05)
        self.hello(self.tokens[0], "192.168.1.6:4000")  # A copy changes nothing.
        port_b = self.hello(self.tokens[1], "8.8.8.8:53")  # Not a home address, so nobody is sent there.
        verb, key, *found = (await self.line(a[0])).split(" ")
        self.assertEqual((verb, found), ("DIRECT", [f"127.0.0.1:{port_b}"]))
        self.assertEqual(await self.line(b[0]), f"DIRECT {key} 127.0.0.1:{port_a} 192.168.1.5:4000")

    async def test_tokens_end_with_the_pair(self):
        _, a, b = await self.pair()
        a[1].close()
        self.assertEqual(await self.line(b[0]), "LEFT")
        for token in self.tokens:
            self.hello(token)
        b[1].write(b"PING\n")
        self.assertEqual(await self.line(b[0]), "PONG")

    async def test_without_direct(self):
        await self.serve(direct=False)
        a = await self.connect("CREATE 1 A")
        code = (await self.line(a[0])).removeprefix("ROOM ")
        await self.connect(f"JOIN 1 {code} B")
        self.assertEqual(await self.line(a[0]), "PEER B")
        a[1].write(b"PING\n")
        self.assertEqual(await self.line(a[0]), "PONG")

    def test_places(self):
        def places(to, about, own=None):
            players = [room_server.Player(None), room_server.Player(None)]
            players[0].seen, players[1].seen, players[1].own = (to, 1), (about, 2), own
            return room_server.places(*players)

        self.assertEqual(places("8.8.8.8", "9.9.9.9", ("10.0.0.2", 3)), ["9.9.9.9:2"])
        self.assertEqual(places("8.8.8.8", "8.8.8.8", ("10.0.0.2", 3)), ["8.8.8.8:2", "10.0.0.2:3"])
        self.assertEqual(places("10.0.0.3", "10.0.0.2"), ["10.0.0.2:2"])
        # The room server runs at one player's home.
        self.assertEqual(places("8.8.8.8", "127.0.0.1"), ["*:2"])
        self.assertEqual(places("8.8.8.8", "10.0.0.2"), ["*:2"])
        self.assertEqual(places("10.0.0.2", "127.0.0.1"), ["*:2"])
        self.assertEqual(places("127.0.0.1", "8.8.8.8"), ["8.8.8.8:2"])


if __name__ == "__main__":
    unittest.main()
