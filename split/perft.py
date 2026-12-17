"""Move-generator test: counts positions to a depth."""
from movegen import legal_moves, make_move


def perft(pos, depth): 
    if depth == 0:
        return 1
    return sum(perft(make_move(pos, m), depth - 1) for m in legal_moves(pos))
