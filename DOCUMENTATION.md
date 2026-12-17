# EasyEngine

EasyEngine is a chess engine we wrote in C++. You give it a chess position and it works out a good move on its own. The whole program is one file of about 1,300 lines, and it doesn't use any outside libraries.

## What a chess engine is

A chess engine is the part of a chess program that does the thinking. It doesn't draw a board or handle clicks. It receives a position, thinks about it, and sends back a move.

```
position in  -->  EasyEngine  -->  move out
```

Apps like Cute Chess or Arena provide the board and the clocks, and our engine plugs into them as the player.

## Why it is hard

The number of possible games grows very quickly:

| Moves played by each side | Possible games |
|---|---:|
| 1 | 400 |
| 2 | 197,281 |
| 3 | 119,060,324 |
| 5 | 69,352,859,712,417 |

That last number is about 69 trillion, after only five moves each. No computer can look at all of them before making a move, so most of the work in an engine goes into deciding what it can safely ignore.

## How it decides on a move

The engine goes through the same three things a person does when choosing a move.

1. It lists every legal move in the position.
2. It looks ahead: for each move it tries the opponent's likely replies, then its own replies to those, and so on.
3. It scores the positions it reaches at the end and picks the move that leads to the best one.

### Storing the board

A chessboard has 64 squares, and a computer can hold a 64-bit number in one go, so we use one bit per square. A 1 means there is a piece on that square and a 0 means there isn't. This is the number for the white pawns at the start of a game:

```
8   0 0 0 0 0 0 0 0
7   0 0 0 0 0 0 0 0
6   0 0 0 0 0 0 0 0
5   0 0 0 0 0 0 0 0
4   0 0 0 0 0 0 0 0
3   0 0 0 0 0 0 0 0
2   1 1 1 1 1 1 1 1
1   0 0 0 0 0 0 0 0
    a b c d e f g h
```

There are six kinds of piece and two colours, so twelve of these numbers describe the whole board. Finding moves then turns into ordinary arithmetic on those numbers, which the processor does very quickly. This method is called a bitboard.

### Looking ahead

Looking ahead is where most of the time goes, so the engine uses a few standard ways to avoid wasted work:

| Technique | What it does |
|---|---|
| Alpha-beta pruning | Once a move is shown to be worse than one already found, the engine stops looking at it. |
| Transposition table | The engine remembers positions it has already analysed, so it doesn't redo them when they come up again by a different move order. |
| Move ordering | Moves that were good in similar positions are tried first. Finding a good move early lets the engine skip more of the bad ones. |
| Iterative deepening | It searches one move deep, then two, then three, and so on. When time runs out it still has the best move from the last finished search. |
| Quiescence search | It doesn't stop in the middle of a series of captures, because the position would look better or worse than it really is. |
| Multiple threads | It can use several processor cores at the same time. |

### Scoring a position

When the engine stops looking ahead, it gives the position a score. The unit is a hundredth of a pawn, so 100 means one pawn ahead and -250 means two and a half pawns behind.

These are the piece values the engine uses in the middle of the game:

| Piece | Value |
|---|---:|
| Pawn | 82 |
| Knight | 337 |
| Bishop | 365 |
| Rook | 477 |
| Queen | 1025 |

On top of counting material, it looks at:

- where the pieces stand (a knight in the centre is worth more than one on the edge, and the king is safer tucked away in a corner)
- how many squares each piece can move to
- pawn structure (passed pawns help, doubled and isolated pawns hurt)
- whether the enemy pieces are closing in on the king

## Testing

### Rules

To check that it follows every rule of chess, we used a test called perft. Perft counts every possible sequence of moves from a position to a given depth. The correct totals for standard test positions are published, so if any rule were wrong, including castling, en passant or promotion, the count would come out different.

| Position | Depth | Correct total | Our engine |
|---|---:|---:|---:|
| Starting position | 5 | 4,865,609 | 4,865,609 |
| "Kiwipete" (a test position full of special moves) | 4 | 4,085,603 | 4,085,603 |

Both totals match exactly.

### Speed

On our laptop the engine looks at about a million positions per second. In one second it searches around 20 half-moves deep (a half-move is one move by one side). The depth 5 perft count above took 0.36 seconds.

### Puzzles

We also gave it some positions with a known answer:

| Position | Correct answer | Result |
|---|---|---|
| Fool's mate | Qh4 mate | Found instantly |
| Scholar's mate | Qxf7 mate | Found instantly |
| Back-rank mate | Rd8 mate | Found instantly |
| King and rook against king | Forced mate | Found a mate in 17 in about 2.5 seconds |

## How strong it is

We haven't played a rated match yet, so we don't have an official rating. Based on its speed, how deep it searches and the techniques it uses, we expect it to be stronger than most human players. It is still well below top engines like Stockfish, which use neural networks to judge positions and are much more heavily tuned.

## Running it

There are two builds in the `dist` folder:

- `chess-engine.exe` is the faster one and needs a processor from roughly 2015 or later.
- `chess-engine-compat.exe` runs on any 64-bit Windows PC.

To play against it in a terminal:

```
chess-engine.exe play 3
```

You play White and type moves like `e2e4`. The number at the end is how many seconds the engine thinks for each move.

To use it in Cute Chess or Arena, add it as a UCI engine and select `chess-engine.exe`.
