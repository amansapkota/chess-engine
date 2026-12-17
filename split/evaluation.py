"""Scores a position, and orders moves so captures are tried first."""
from constants import VALUE


def evaluate(pos):
    board, white = pos[0], pos[1]
    score = 0
    for sq, p in enumerate(board):
        if p == '.':
            continue
        r, c = divmod(sq, 8)
        v = VALUE[p.upper()]
        if p in 'NBnb':                                    
            v += int(10 * (3.5 - max(abs(r - 3.5), abs(c - 3.5))))
        if p == 'P':
            v += 5 * (r - 1)                             
        if p == 'p':
            v += 5 * (6 - r)
        score += v if p.isupper() else -v
    return score if white else -score


def order(pos, moves):
    return sorted(moves, key=lambda m: pos[0][m[1]] == '.')   
