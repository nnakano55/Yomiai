#!/usr/bin/env python3
"""The room server: pairs two players by a short code and passes text between them.

    python3 Server/room_server.py                  # Port 47800, reachable from other computers.
    python3 Server/room_server.py --delay-ms 60    # Adds a one-way delay, to try the game with a ping.

It knows nothing about the fight. It keeps rooms in memory only, and needs nothing but Python 3.9.

One connection is one player in one room. Closing it leaves the room. Every message is a line of UTF-8.
From the player:                      To the player:
    CREATE 1 name                         ROOM code
    JOIN 1 code name                      JOINED code name-of-the-other
    TELL text   (for the other player)    PEER name      (someone joined your room)
    PING                                  LEFT           (the other player is gone)
                                          FROM text      (the other player's TELL)
                                          PONG
                                          SORRY reason   (then the connection closes)
                                          UDP token
                                          DIRECT key address address...

The last two help the players reach each other directly. Each player sends "DUEL HELLO token its-own-address"
to the same port over UDP. Once both have, each gets a key they share and the places where the other may be.
An address of * is this server's own computer, by whatever address the player knows it.
The server never answers over UDP, and the game also works without it.

The 1 is the version of this protocol. What the players tell each other is in DuelRoom.h.
"""

import argparse
import asyncio
import ipaddress
import random
import secrets
import socket
from collections import Counter, deque

VERSION = "1"
CODE_LETTERS = "ABCDEFGHJKMNPQRSTUVWXYZ23456789"  # Without O, 0, I, L and 1, which look alike.
CODE_LENGTH = 5
MAX_LINE = 8192
MAX_NAME = 16
MAX_WAITING_BYTES = 256 * 1024  # For a player who has stopped reading.
FIRST_LINE_SECONDS = 5
SILENCE_SECONDS = 10  # The game sends PING every 2 seconds.
MAX_LINES_PER_SECOND = 600


class Refused(Exception):
    """Ends the connection and tells the player why."""


class Player:
    def __init__(self, writer):
        self.writer = writer
        self.name = "Player"
        self.room = None
        self.token = None
        self.seen = None  # The (address, port) its UDP comes from.
        self.own = None  # The same socket, as its own computer knows it.

    def send(self, line):
        if self.writer.is_closing():
            return
        self.writer.write(line.encode() + b"\n")
        if self.writer.transport.get_write_buffer_size() > MAX_WAITING_BYTES:
            self.writer.transport.abort()


class Room:
    def __init__(self, code):
        self.code = code
        self.players = []

    def other(self, player):
        return next((p for p in self.players if p is not player), None)


class Server(asyncio.DatagramProtocol):
    def __init__(self, delay_ms=0, jitter_ms=0, max_players=200, max_per_address=20):
        self.rooms = {}
        self.tokens = {}
        self.udp = None  # Without it, everything goes through this server.
        self.addresses = Counter()
        self.delay = delay_ms / 1000
        self.jitter = jitter_ms / 1000
        self.max_players = max_players
        self.max_per_address = max_per_address

    async def handle(self, reader, writer):
        player = Player(writer)
        address = writer.get_extra_info("peername")[0]
        writer.get_extra_info("socket").setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.addresses[address] += 1
        try:
            if self.addresses.total() > self.max_players or self.addresses[address] > self.max_per_address:
                raise Refused("The room server is full.")
            self.enter(player, await self.read(reader, FIRST_LINE_SECONDS))
            await self.serve(player, reader)
        except Refused as reason:
            player.send(f"SORRY {reason}")
        except (asyncio.TimeoutError, OSError, ValueError, EOFError):
            pass  # Gone, silent, or not speaking this protocol.
        finally:
            self.leave(player)
            self.addresses[address] -= 1
            if not self.addresses[address]:
                del self.addresses[address]
            writer.close()

    async def read(self, reader, seconds):
        line = await asyncio.wait_for(reader.readline(), seconds)
        if not line.endswith(b"\n"):
            raise EOFError
        return line[:-1].decode()  # Text that is not UTF-8 is a ValueError, and so is a line that is too long.

    def enter(self, player, line):
        verb, _, rest = line.partition(" ")
        version, _, rest = rest.partition(" ")
        if verb not in ("CREATE", "JOIN"):
            raise ValueError
        if version != VERSION:
            raise Refused("Your game and the room server are different versions.")
        if verb == "CREATE":
            player.name = clean_name(rest)
            room = Room(self.new_code())
            self.rooms[room.code] = room
            room.players.append(player)
            player.room = room
            player.send(f"ROOM {room.code}")
            return

        code, _, name = rest.partition(" ")
        player.name = clean_name(name)
        room = self.rooms.get(code.upper())
        if room is None:
            raise Refused("There is no room with that code.")
        if len(room.players) >= 2:
            raise Refused("That room is full.")
        host = room.players[0]
        room.players.append(player)
        player.room = room
        player.send(f"JOINED {room.code} {host.name}")
        host.send(f"PEER {player.name}")
        if self.udp is not None:
            for each in room.players:
                each.token, each.seen = secrets.token_hex(8), None
                self.tokens[each.token] = each
                each.send(f"UDP {each.token}")

    def datagram_received(self, data, address):
        words = data[:100].decode("ascii", "replace").split(" ")
        if len(words) != 4 or words[:2] != ["DUEL", "HELLO"]:
            return
        player = self.tokens.pop(words[2], None)  # Only the first one counts.
        if player is None:
            return
        player.token = None
        player.seen, player.own = address[:2], parse_address(words[3])
        other = player.room.other(player)
        if other is not None and other.seen is not None:
            key = secrets.token_hex(8)
            for to, about in ((player, other), (other, player)):
                to.send(f"DIRECT {key} {' '.join(places(to, about))}")

    def error_received(self, error):
        pass  # An unreachable player's network said so. The connection itself will tell.

    async def serve(self, player, reader):
        loop = asyncio.get_running_loop()
        second, lines = loop.time(), 0
        last_delivery = 0.0
        on_the_way = deque()
        while True:
            line = await self.read(reader, SILENCE_SECONDS)
            now = loop.time()
            if now - second >= 1:
                second, lines = now, 0
            lines += 1
            if lines > MAX_LINES_PER_SECOND:
                raise Refused("Too many messages.")
            verb, _, text = line.partition(" ")
            if verb == "PING":
                player.send("PONG")
            elif verb == "TELL":
                other = player.room.other(player)
                if other is None:
                    continue
                if self.delay or self.jitter:
                    # Never earlier than the one before, because a connection keeps its order.
                    last_delivery = max(last_delivery, now + self.delay + random.uniform(0, self.jitter))
                    on_the_way.append((other, text))
                    loop.call_at(last_delivery, self.pass_on, player, on_the_way)
                else:
                    other.send(f"FROM {text}")

    @staticmethod
    def pass_on(player, on_the_way):
        other, text = on_the_way.popleft()  # Timers set for the same moment can fire in any order.
        if player.room is not None and player.room is other.room:
            other.send(f"FROM {text}")

    def leave(self, player):
        room = player.room
        if room is None:
            return
        player.room = None
        for each in room.players:
            self.tokens.pop(each.token, None)
            each.token = each.seen = None
        room.players.remove(player)
        if room.players:
            room.players[0].send("LEFT")
        else:
            del self.rooms[room.code]

    def new_code(self):
        while True:
            code = "".join(secrets.choice(CODE_LETTERS) for _ in range(CODE_LENGTH))
            if code not in self.rooms:
                return code


def clean_name(name):
    return "".join(c for c in name if c.isprintable()).strip()[:MAX_NAME] or "Player"


def parse_address(text):
    host, _, port = text.partition(":")
    try:
        found = ipaddress.IPv4Address(host), int(port)
    except ValueError:
        return None
    # Only home networks and this computer: nobody can point the other player's game at a stranger.
    return (host, found[1]) if not found[0].is_global and 0 < found[1] < 65536 else None


def places(to, about):
    """Where the player `to` should look for the player `about`."""
    mine, its = ipaddress.ip_address(to.seen[0]), ipaddress.ip_address(about.seen[0])
    # Someone on this server's computer or network, whose address means nothing from outside. Outside, it is
    # reached at this server's address.
    near = (its.is_loopback and not mine.is_loopback) or (mine.is_global and not its.is_global)
    found = [f"{'*' if near else its}:{about.seen[1]}"]
    if mine == its and about.own is not None:
        found.append(f"{about.own[0]}:{about.own[1]}")  # In one home. Few routers send this back inside.
    return list(dict.fromkeys(found))


class Running:
    """The TCP and UDP sides together."""

    def __init__(self, tcp, udp):
        self.tcp = tcp
        self.udp = udp
        self.sockets = tcp.sockets

    def close(self):
        self.tcp.close()
        if self.udp is not None:
            self.udp.close()


async def start(host, port, direct=True, **options):
    server = Server(**options)
    tcp = await asyncio.start_server(server.handle, host, port, limit=MAX_LINE)
    if direct:
        port = tcp.sockets[0].getsockname()[1]
        try:
            server.udp, _ = await asyncio.get_running_loop().create_datagram_endpoint(
                lambda: server, local_addr=(host, port), family=socket.AF_INET)
        except OSError as problem:
            print(f"No direct connections, because UDP port {port} cannot be used: {problem}", flush=True)
    return Running(tcp, server.udp)


async def main():
    parser = argparse.ArgumentParser(description="Room server for the duel.")
    parser.add_argument("--host", default="0.0.0.0", help="127.0.0.1 allows only this computer")
    parser.add_argument("--port", type=int, default=47800)
    parser.add_argument("--delay-ms", type=float, default=0, help="one-way delay for what goes through this server")
    parser.add_argument("--jitter-ms", type=float, default=0, help="up to this much more, at random")
    parser.add_argument("--no-direct", action="store_true", help="send everything through this server")
    args = parser.parse_args()
    server = await start(args.host, args.port, delay_ms=args.delay_ms, jitter_ms=args.jitter_ms, direct=not args.no_direct)
    print(f"Room server on {args.host}, port {args.port} (TCP and UDP). Ctrl+C stops it.", flush=True)
    async with server.tcp:
        await server.tcp.serve_forever()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
