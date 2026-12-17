"""UCI protocol: talks to a chess GUI such as Cute Chess."""
import sys

from constants import START
from notation import from_fen, move_str
from movegen import legal_moves, make_move
from search import best_move, think_time


def uci():
    pos = from_fen(START)
    for line in sys.stdin:
        w = line.split()
        if not w:
            continue
        if w[0] == 'uci':
            print('id name EasyEngine')
            print('id author Your Team Name')
            print('uciok')
        elif w[0] == 'isready':
            print('readyok')
        elif w[0] == 'ucinewgame':
            pos = from_fen(START)
        elif w[0] == 'position':
            if w[1] == 'startpos':
                pos, rest = from_fen(START), w[2:]
            else:
                pos, rest = from_fen(' '.join(w[2:8])), w[8:]
            if rest and rest[0] == 'moves':
                for s in rest[1:]:
                    pos = make_move(pos, next(m for m in legal_moves(pos) if move_str(m) == s))
        elif w[0] == 'go':
            depth = int(w[w.index('depth') + 1]) if 'depth' in w else 50
            m = best_move(pos, 60 if 'depth' in w else think_time(pos, w), depth)
            print('bestmove', move_str(m) if m else '0000')
        # 'setoption' and 'stop' fall through and are safely ignored
        elif w[0] == 'quit':
            break
        sys.stdout.flush()
