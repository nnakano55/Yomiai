# Yomiai（読み合い）

[English](README.en.md)

ソウルライクの読み合いを 1 対 1 の横視点 2D 剣戟に落とし込んだ対戦ゲームです。
Unreal Engine 5.9 と C++ で制作中で、ロールバック方式のオンライン対戦に対応しています。

![ゲーム画面：CPU 同士の対戦](docs/demo.gif)

_CPU 同士の対戦です。_

## 見どころ

- **決定論的な戦闘シミュレーション**：戦闘ルールは Unreal から独立したモジュール `DuelSim` にあります。
  整数だけで計算し、状態はポインタを持たない 1 つの構造体なので、コピーするだけで保存と復元ができます。
- **ロールバック**：相手の入力が届くまでは予測で進め、外れていたらそのフレームに戻って再計算します。
  予測は最大 8 フレーム、入力遅延は 2 フレームです。
- **UDP による直接通信**：ルームサーバーが 2 人を引き合わせ、その後の入力はプレイヤー間で直接送ります。
  各パケットに未確認の入力をすべて含めるため、パケットロスに強く、直接つながらない場合はサーバー経由に切り替わります。
- **時刻同期**：先に進みすぎた側がときどき 1 フレーム待ち、両者の予測の量をそろえます。
- **Unreal なしで動くテスト**：戦闘、ロールバック、通信のテストはエディタを起動せずに実行できます。

## ゲームの内容

弱攻撃、強攻撃（溜めるとハイパーアーマー）、ガード、ローリング、ダッシュ、ジャンプ、しゃがみで戦います。
スタミナを管理しながら、空振りへの反撃、背後からのバックスタブ、ガードブレイク後の致命の一撃を狙います。
1 画面での 2 人対戦、CPU 戦、練習用ダミー、オンライン対戦があります。

## オンライン対戦の仕組み

```mermaid
flowchart LR
    A[プレイヤー 1] <-->|"入力（UDP）"| B[プレイヤー 2]
    A <-->|"部屋・準備・照合（TCP）"| S[ルームサーバー]
    B <-->|"部屋・準備・照合（TCP）"| S
```

| 処理 | コード |
| --- | --- |
| 戦闘ルール | [`DuelSim.cpp`](Source/DuelSim/Private/DuelSim.cpp) |
| ロールバック | [`DuelRollback.cpp`](Source/DuelSim/Private/DuelRollback.cpp) |
| 1 試合の進行と、確定した入力だけで進むもう 1 つの状態 | [`DuelOnline.cpp`](Source/DuelSim/Private/DuelOnline.cpp) |
| UDP の直接通信 | [`DuelDirect.cpp`](Source/DuelSim/Private/DuelDirect.cpp) |
| 時刻同期 | [`DuelTimeSync.cpp`](Source/DuelSim/Private/DuelTimeSync.cpp) |
| ルームサーバー（Python 標準ライブラリのみ） | [`room_server.py`](Server/room_server.py) |

両者のゲームが食い違っていないことは、試合中に 1 秒ごとのチェックサムで照合します。

## 制作の分担

ゲームデザインは私が担当しています。実装には AI（Claude Code）を使っており、UDP 通信と時刻同期を含むコードの多くは
Claude が書いたものです。ロールバックは学習を兼ねた課題として取り組みました。Claude がインターフェース、手順の下書き、
テストを用意し、`DuelRollback.cpp` の中身は私が埋めました。

## 現在の状況

- 開発と動作確認は Linux で行っています。Windows でのビルドは未確認です。
- オンライン対戦は、遅延とパケットロスを加えた 1 台の PC 上で確認しています。2 台の PC 間での対戦は未確認です。
- 見た目は仮のもので、キャラクターはコードで描画しています。

## 動かし方

Unreal Engine 5.9 が必要です。Linux では次のコマンドでビルドして起動します。

```bash
UE_ROOT=/path/to/UnrealEngine Scripts/play.sh
```

操作方法は画面に表示されます。`C` で CPU 戦、`O` でオンライン対戦です。

1 人でオンライン対戦を試すには、サーバーと CPU の対戦相手を起動します。次の例では片道 60 ms の遅延、最大 10 ms の揺らぎ、
5% のパケットロスを加えます。

```bash
Scripts/practice-online.sh 60 10 5
```

## テスト

CMake、C++20 対応コンパイラ、Python 3.10 以降があれば、Unreal なしで実行できます。

```bash
cmake -S Tests -B /tmp/dueltests && cmake --build /tmp/dueltests
/tmp/dueltests/duel_tests
/tmp/dueltests/rollback_tests
/tmp/dueltests/room_tests
python3 Tests/room_server_test.py
```

調整できる数値や設計の詳細は [DUEL.md](DUEL.md)（英語）にあります。
