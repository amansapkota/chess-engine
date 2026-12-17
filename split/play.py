"""Play against the engine in the terminal (you are White)."""
from constants import START
from notation import from_fen, move_str
from movegen import legal_moves, make_move, in_check
from search import best_move


def play():
    pos = from_fen(START)
    while True:
        b = pos[0]
        for r in range(7, -1, -1):
            print(r + 1, ' '.join(b[r * 8:r * 8 + 8]))
        print('  a b c d e f g h')
        moves = legal_moves(pos)
        if not moves:
            print('Checkmate!' if in_check(pos) else 'Stalemate!')
            return
        if pos[1]:   # you are White
            names = {move_str(m): m for m in moves}
            s = input('Your move (e.g. e2e4): ').strip()
            if s not in names:
                print('Illegal move, try again.')
                continue
            pos = make_move(pos, names[s])
        else:
            m = best_move(pos, 3)
            print('Engine plays', move_str(m))
            pos = make_move(pos, m)
