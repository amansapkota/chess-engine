"""Alpha-beta search with iterative deepening and time control."""
import sys
import time

from movegen import legal_moves, make_move, in_check
from evaluation import evaluate, order


class TimeUp(Exception):
    pass


def search(pos, depth, alpha, beta, deadline):
    if time.time() > deadline:
        raise TimeUp()                                    
    if depth == 0:
        return evaluate(pos)
    moves = legal_moves(pos)
    if not moves:
        return -100000 - depth if in_check(pos) else 0     
    for m in order(pos, moves):
        score = -search(make_move(pos, m), depth - 1, -beta, -alpha, deadline)
        if score >= beta:
            return beta                                    
        alpha = max(alpha, score)
    return alpha


def best_move(pos, seconds, max_depth=50):
    start = time.time()
    deadline = start + seconds
    moves = order(pos, legal_moves(pos))
    if not moves:
        return None
    best = moves[0]
    for depth in range(1, max_depth + 1):
        try:
            depth_best, alpha = None, -10 ** 9
            for m in moves:
                score = -search(make_move(pos, m), depth - 1, -10 ** 9, -alpha, deadline)
                if depth_best is None or score > alpha:
                    depth_best, alpha = m, score
        except TimeUp:
            break
        best = depth_best
        moves.remove(best)
        moves.insert(0, best)                   
        print('info depth', depth, 'score cp', alpha, file=sys.stderr)
        if time.time() - start > seconds / 2:   
            break
    return best


def think_time(pos, w):
    def arg(name):
        return int(w[w.index(name) + 1]) if name in w else None
    if arg('movetime'):
        return arg('movetime') / 1000 * 0.8
    mine = arg('wtime' if pos[1] else 'btime')
    inc = arg('winc' if pos[1] else 'binc') or 0
    if mine:                                    
        return max(0.05, min(mine / 30 + inc / 2, mine / 3) / 1000)
    return 3.0                                  
