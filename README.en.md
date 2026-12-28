# Yomiai

[日本語](README.md)

A one-on-one, side-view 2D sword duel built around the mind games of Souls-like combat.
"Yomiai" (読み合い) is Japanese for two players trying to read each other.
It is a work in progress in Unreal Engine 5.9 and C++, with rollback online play.

![Gameplay: a fight between two CPU players](docs/demo.gif)

_A fight between two CPU players._

## Highlights

- **Deterministic fight simulation:** the rules live in `DuelSim`, a module that does not depend on Unreal.
  It uses only whole numbers, and the whole state is one struct without pointers, so copying it saves or restores the fight.
- **Rollback:** the game guesses the opponent's input until the real one arrives. If the guess was wrong, it goes
  back to that frame and plays forward again. It guesses up to 8 frames ahead, with an input delay of 2 frames.
- **Direct UDP link:** a room server introduces the players, and inputs then go straight between them.
  Every packet repeats all unconfirmed inputs, so lost packets do little harm. If no direct link works,
  inputs go through the server.
- **Time sync:** the game that is ahead waits one frame now and then, so both players guess about equally often.
- **Tests without Unreal:** the fight, the rollback and the networking are tested without opening the editor.

## The game

Fight with light attacks, heavy attacks (charge them for hyper armor), blocking, rolling, dashing, jumping and crouching.
Manage your stamina while looking for a missed swing to punish, an open back to stab, or a broken guard to riposte.
There is two-player on one screen, a CPU opponent, practice dummies and online play.

## How online play works

```mermaid
flowchart LR
    A[Player 1] <-->|"Inputs (UDP)"| B[Player 2]
    A <-->|"Rooms, ready, checks (TCP)"| S[Room server]
    B <-->|"Rooms, ready, checks (TCP)"| S
```

| Part | Code |
| --- | --- |
| Rules of the fight | [`DuelSim.cpp`](Source/DuelSim/Private/DuelSim.cpp) |
| Rollback | [`DuelRollback.cpp`](Source/DuelSim/Private/DuelRollback.cpp) |
| One match, and a second state that plays only confirmed inputs | [`DuelOnline.cpp`](Source/DuelSim/Private/DuelOnline.cpp) |
| Direct UDP link | [`DuelDirect.cpp`](Source/DuelSim/Private/DuelDirect.cpp) |
| Time sync | [`DuelTimeSync.cpp`](Source/DuelSim/Private/DuelTimeSync.cpp) |
| Room server (Python standard library only) | [`room_server.py`](Server/room_server.py) |

During a match, the two games compare checksums once per second to catch any difference.

## Who made what

I designed the game. I use AI (Claude Code) for the implementation, and Claude wrote much of the code, including the UDP link
and the time sync. I took on the rollback as an exercise, to learn how it works. Claude prepared the interface, an outline of
the steps and the tests, and I filled in `DuelRollback.cpp`.

## Status

- Developed and tested on Linux. The Windows build has not been confirmed yet.
- Online play has been tested on one computer, with added delay and packet loss. A match between two computers has not
  been confirmed yet.
- The visuals are placeholders: the fighters are drawn in code.

## Run it

You need Unreal Engine 5.9. On Linux, this builds the game and opens it:

```bash
UE_ROOT=/path/to/UnrealEngine Scripts/play.sh
```

The controls are shown on screen. Press `C` to fight the CPU and `O` to play online.

To try online play alone, start a server and a CPU opponent. This example adds 60 ms of delay each way,
up to 10 ms of jitter and 5% packet loss:

```bash
Scripts/practice-online.sh 60 10 5
```

## Tests

With CMake, a C++20 compiler and Python 3.10 or later, the tests run without Unreal:

```bash
cmake -S Tests -B /tmp/dueltests && cmake --build /tmp/dueltests
/tmp/dueltests/duel_tests
/tmp/dueltests/rollback_tests
/tmp/dueltests/room_tests
python3 Tests/room_server_test.py
```

[DUEL.md](DUEL.md) covers the numbers you can tune and the design in more detail.
