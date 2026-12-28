# Yomiai: playing, tuning and design notes

A side-view 2D sword duel with Souls mind games, on one screen or online.

## Play

Build the project, open it and press Play. The controls are listed on screen.
Press C to fight the CPU, and again to watch two CPUs. Press T to give player 2 a practice behavior,
such as rolling away after every hit.

Without the editor: `Scripts/play.sh` builds the project and opens the duel in its own window.
Run it again after a code change. In Neovim, `:set makeprg=Scripts/play.sh` makes `:make` do the same.

## Play online

One computer runs the room server. It needs only Python 3:

    python3 Server/room_server.py

In the game, press O. One player creates a room and gives the other its 5-letter code.
Both players need the same version of the game. The host's tuning is used, and it is frozen during a match.

The server's address is OnlineServer in `Config/DefaultGame.ini`. Every player must be able to reach
port 47800 on it, so a server at home needs that port forwarded for players elsewhere, for both TCP and UDP.

During a match, inputs go straight to the other player over UDP. If a router or firewall blocks that, they
go through the server instead. The screen says "direct" or "through the server" next to the ping.
A direct link shows each player's internet address to the other. `--no-direct` on the server turns it off.

**Alone:** `Scripts/practice-online.sh` starts a server and a CPU opponent, and prints the code of its room.
When you join, the CPU makes you the host, so the match uses your tuning.
`Scripts/practice-online.sh 60` adds 60 ms of delay each way.
`Scripts/practice-online.sh 60 10 5` also varies it by up to 10 ms and loses 5% of the datagrams.

## Tweak

**Numbers:** `Config/DefaultGame.ini` has every setting and the keyboard keys. Edit it while the editor
is closed, then run `Scripts/play.sh` again. The file wins over `DuelParams.h`.
In the editor, the same settings are in Project Settings > Game > Duel Tuning. There, changes apply at
once, even while playing.

**Code:**

| To change | Edit |
| --- | --- |
| The rules of the fight | `Source/DuelSim/Private/DuelSim.cpp` |
| Starting values | `Source/DuelSim/Public/DuelParams.h` |
| What the practice dummy does | `Source/DuelSim/Private/DuelDummy.cpp` |
| How the CPU plays | `Source/DuelSim/Private/DuelCpu.cpp` |
| The fighters' poses and colors | `Source/Yomiai/DuelFigure.cpp` |
| Bars, labels and hitboxes on screen | `Source/Yomiai/DuelHUD.cpp` |
| Rooms, ready and rematches | `Source/DuelSim/Private/DuelRoom.cpp` |
| The direct link between players | `Source/DuelSim/Private/DuelDirect.cpp` |
| Keeping both games on the same frame | `Source/DuelSim/Private/DuelTimeSync.cpp` |
| The online screens | `ADuelHUD::DrawOnline` and `ADuelGameMode::HandleOnlineKeys` |
| Gamepad buttons | `Source/Yomiai/DuelInput.cpp` |

Close the editor before building when you change a header, a `UPROPERTY` or a `struct`.

**Frame rate:** the duel and the editor are capped at 60 fps to go easy on the graphics card.
Change it with Max Frames Per Second in Duel Tuning.

## Rules for DuelSim

Rollback only works if the same inputs always give the same fight:

- Whole numbers only. No `float`, no clock, no `rand()`.
- Anything the fight has to remember goes in `State`, with no pointers.
- Do not read anything from Unreal.

## Test without Unreal

    cmake -S Tests -B /tmp/dueltests && cmake --build /tmp/dueltests && /tmp/dueltests/duel_tests

The tests use the values in `DuelParams.h`. If you change a rule or a value on purpose,
the last checksum changes too. Copy the printed one into `Tests/DuelTests.cpp`.

    cmake --build /tmp/dueltests --target room_tests && /tmp/dueltests/room_tests
    python3 Tests/room_server_test.py

## Where the netcode goes

`DuelOnline.h` chooses the session that plays an online match. It is `Session` in `DuelRollback.h` now, which
guesses late inputs and corrects itself. `LockstepSession`, which waits for every input, can take its place
there without other changes.

Inputs go out in `Room::TakeDatagrams` and come in through `Room::OnDatagram`. `DuelDirect.h` explains the link.
Every datagram repeats the inputs the other player has not confirmed, so a lost one costs nothing once the
next arrives. An input that stays unconfirmed for longer than the ping plus 150 ms also goes through the server.
Everything else, such as ready and checksums, always goes through the server.

Time sync keeps both games on about the same frame, so both players guess equally often. `Room::Advance`
estimates how far this game is ahead, and `TimeSync` averages that over about a second. At 1 frame or more, the
game that is ahead holds one frame, at most every 13th, until the other has caught up. The one behind does nothing.
The numbers to tune are at the top of `DuelTimeSync.cpp`. `Room::Sync()` tells the lead and the frames held.

The estimate uses `PingMs()`, `PeerFrame()` and `PeerFrameAge()`. The opponent is now at about
`PeerFrame() + 60 * (PeerFrameAge() + PingMs() / 2000.0)`, to compare with `Match()->Current().frame`.
`PingMs()` is the worst of the last five measurements, one every half second. All three also work through the server.

`OnlineMatch` also keeps a second copy of the fight that plays only real inputs. Callouts, the end of the
match and the check that both games still agree use that one, so replayed frames cannot count twice.

`DuelSim.h` has the four things a rollback session needs: copy `State` to save, copy it back to load, `Step` and `Checksum`.
