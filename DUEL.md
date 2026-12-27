# Yomiai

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

The server's address is OnlineServer in `Config/DefaultGame.ini`. Every player must be able to reach TCP
port 47800 on it, so a server at home needs that port forwarded for players elsewhere.

**Alone:** `Scripts/practice-online.sh` starts a server and a CPU opponent, and prints the code of its room.
`Scripts/practice-online.sh 60` adds 60 ms of delay each way.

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

`DuelOnline.h` chooses the session that plays an online match. It is `LockstepSession` now, which waits
for every input. `Session` in `DuelRollback.h` can take its place there without other changes.
Inputs travel through the room server as text, in `Room::SetInput` and the `IN` part of `Room::OnPeerLine`.
A direct UDP link would replace those two.

`OnlineMatch` also keeps a second copy of the fight that plays only real inputs. Callouts, the end of the
match and the check that both games still agree use that one, so replayed frames cannot count twice.

`DuelSim.h` has the four things a rollback session needs: copy `State` to save, copy it back to load, `Step` and `Checksum`.
