
import sys
import time

KNIGHT = [(1, 2), (2, 1), (2, -1), (1, -2), (-1, -2), (-2, -1), (-2, 1), (-1, 2)]
ROOK = [(1, 0), (-1, 0), (0, 1), (0, -1)]
BISHOP = [(1, 1), (1, -1), (-1, 1), (-1, -1)]
KING = ROOK + BISHOP
VALUE = {'P': 100, 'N': 320, 'B': 330, 'R': 500, 'Q': 900, 'K': 0}
START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1'


def attacked(board, sq, by_white):
    r, c = divmod(sq, 8)
    dr = -1 if by_white else 1
    for dc in (-1, 1):
        rr, cc = r + dr, c + dc
        if 0 <= rr < 8 and 0 <= cc < 8 and board[rr * 8 + cc] == ('P' if by_white else 'p'):
            return True
    for dirs, pieces, slides in ((KNIGHT, 'N', False), (KING, 'K', False),
                                 (ROOK, 'RQ', True), (BISHOP, 'BQ', True)):
        for dr, dc in dirs:
            rr, cc = r + dr, c + dc
            while 0 <= rr < 8 and 0 <= cc < 8:
                p = board[rr * 8 + cc]
                if p != '.':
                    if p.isupper() == by_white and p.upper() in pieces:
                        return True
                    break                      
                if not slides:
                    break
                rr, cc = rr + dr, cc + dc
    return False


def pseudo_moves(pos):
    board, white, castle, ep = pos
    moves = []
    for sq in range(64):
        p = board[sq]
        if p == '.' or p.isupper() != white:
            continue
        r, c = divmod(sq, 8)
        if p.upper() == 'P':
            d, start_row, last_row = (1, 1, 7) if white else (-1, 6, 0)
            targets = []
            if board[(r + d) * 8 + c] == '.':                      
                targets.append((r + d) * 8 + c)
                if r == start_row and board[(r + 2 * d) * 8 + c] == '.':
                    targets.append((r + 2 * d) * 8 + c)            
            for dc in (-1, 1):                                     
                if 0 <= c + dc < 8:
                    to = (r + d) * 8 + c + dc
                    if to == ep or (board[to] != '.' and board[to].isupper() != white):
                        targets.append(to)
            for to in targets:
                if to // 8 == last_row:                            
                    moves += [(sq, to, q) for q in 'qrbn']
                else:
                    moves.append((sq, to, None))
        else:
            dirs = {'N': KNIGHT, 'B': BISHOP, 'R': ROOK, 'Q': KING, 'K': KING}[p.upper()]
            slides = p.upper() in 'BRQ'
            for dr, dc in dirs:
                rr, cc = r + dr, c + dc
                while 0 <= rr < 8 and 0 <= cc < 8:
                    to = rr * 8 + cc
                    if board[to] != '.' and board[to].isupper() == white:
                        break                                     
                    moves.append((sq, to, None))
                    if board[to] != '.' or not slides:
                        break                                    
                    rr, cc = rr + dr, cc + dc
    k = 4 if white else 60
    if ('K' if white else 'k') in castle and board[k + 1] == board[k + 2] == '.' \
            and not any(attacked(board, s, not white) for s in (k, k + 1, k + 2)):
        moves.append((k, k + 2, None))
    if ('Q' if white else 'q') in castle and board[k - 1] == board[k - 2] == board[k - 3] == '.' \
            and not any(attacked(board, s, not white) for s in (k, k - 1, k - 2)):
        moves.append((k, k - 2, None))
    return moves


def make_move(pos, move):
    board, white, castle, ep = pos
    fr, to, promo = move
    b = board[:]
    p = b[fr]
    b[to], b[fr] = p, '.'
    if p in 'Pp' and to == ep:                   
        b[to - 8 if white else to + 8] = '.'
    if promo:
        b[to] = promo.upper() if white else promo
    if p in 'Kk' and abs(to - fr) == 2:          
        rook_from, rook_to = (fr + 3, fr + 1) if to > fr else (fr - 4, fr - 1)
        b[rook_to], b[rook_from] = b[rook_from], '.'
    new_ep = (fr + to) // 2 if p in 'Pp' and abs(to - fr) == 16 else None

    for sq, rights in ((4, 'KQ'), (60, 'kq'), (0, 'Q'), (7, 'K'), (56, 'q'), (63, 'k')):
        if sq in (fr, to):
            for x in rights:
                castle = castle.replace(x, '')
    return (b, not white, castle, new_ep)


def in_check(pos):
    board, white = pos[0], pos[1]
    return attacked(board, board.index('K' if white else 'k'), not white)


def legal_moves(pos):
    result = []
    for m in pseudo_moves(pos):
        new = make_move(pos, m)
        king = new[0].index('K' if pos[1] else 'k')
        if not attacked(new[0], king, not pos[1]):
            result.append(m)
    return result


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


def sq_index(s): return 'abcdefgh'.index(s[0]) + 8 * (int(s[1]) - 1)
def sq_name(sq): return 'abcdefgh'[sq % 8] + str(sq // 8 + 1)
def move_str(m): return sq_name(m[0]) + sq_name(m[1]) + (m[2] or '')


def from_fen(fen):
    parts = fen.split()
    board = []
    for row in reversed(parts[0].split('/')):   
        for ch in row:
            board += (['.'] * int(ch)) if ch.isdigit() else [ch]
    castle = '' if parts[2] == '-' else parts[2]
    ep = None if parts[3] == '-' else sq_index(parts[3])
    return (board, parts[1] == 'w', castle, ep)


def perft(pos, depth): 
    if depth == 0:
        return 1
    return sum(perft(make_move(pos, m), depth - 1) for m in legal_moves(pos))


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


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'perft':          
        fen = ' '.join(sys.argv[3:]) or START
        print(perft(from_fen(fen), int(sys.argv[2])))
    elif len(sys.argv) > 1 and sys.argv[1] == 'play':          
        play()
    else:
        uci()                                              
