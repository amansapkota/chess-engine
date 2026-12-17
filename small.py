import sys, time

# Board = list of 64 squares. Square number = row*8 + col  (0 = a1, 63 = h8)
# Big letters = White, small letters = Black, '.' = empty
VALUE = {'P': 100, 'N': 300, 'B': 300, 'R': 500, 'Q': 900, 'K': 0}
DIRS = {'N': [(1, 2), (2, 1), (2, -1), (1, -2), (-1, -2), (-2, -1), (-2, 1), (-1, 2)],
        'B': [(1, 1), (1, -1), (-1, 1), (-1, -1)],
        'R': [(1, 0), (-1, 0), (0, 1), (0, -1)]}
DIRS['Q'] = DIRS['K'] = DIRS['B'] + DIRS['R']
START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -'


def reach(b, sq, kind):                 # squares this piece can reach (stops at first piece)
    r, c = divmod(sq, 8)
    for dr, dc in DIRS[kind]:
        rr, cc = r + dr, c + dc
        while 0 <= rr < 8 and 0 <= cc < 8:
            yield rr * 8 + cc
            if b[rr * 8 + cc] != '.' or kind in 'NK':
                break
            rr, cc = rr + dr, cc + dc


def attacked(b, sq, white):             # is square sq attacked by side `white`?
    r, c = divmod(sq, 8)
    pr = r - 1 if white else r + 1      # row an attacking pawn would stand on
    for cc in (c - 1, c + 1):
        if 0 <= pr < 8 and 0 <= cc < 8 and b[pr * 8 + cc] == ('P' if white else 'p'):
            return True
    for kind in 'NBRK':
        for t in reach(b, sq, kind):
            p = b[t]
            if p != '.' and p.isupper() == white and (p.upper() == kind or (p.upper() == 'Q' and kind in 'BR')):
                return True
    return False


def moves(pos):                         # all legal moves: (from, to, promotion)
    b, white, castle, ep = pos
    out = []
    for sq, p in enumerate(b):
        if p == '.' or p.isupper() != white:
            continue
        if p in 'Pp':
            d, c, targets = (8 if white else -8), sq % 8, []
            if b[sq + d] == '.':
                targets.append(sq + d)
                if sq // 8 == (1 if white else 6) and b[sq + 2 * d] == '.':
                    targets.append(sq + 2 * d)
            for dc in (-1, 1):
                t = sq + d + dc
                if 0 <= c + dc < 8 and (t == ep or (b[t] != '.' and b[t].isupper() != white)):
                    targets.append(t)
            for t in targets:
                for q in ('qrbn' if t < 8 or t > 55 else ['']):
                    out.append((sq, t, q))
        else:
            for t in reach(b, sq, p.upper()):
                if b[t] == '.' or b[t].isupper() != white:
                    out.append((sq, t, ''))
    k = 4 if white else 60              # castling
    if ('K' if white else 'k') in castle and b[k + 1] == b[k + 2] == '.' \
            and not any(attacked(b, s, not white) for s in (k, k + 1, k + 2)):
        out.append((k, k + 2, ''))
    if ('Q' if white else 'q') in castle and b[k - 1] == b[k - 2] == b[k - 3] == '.' \
            and not any(attacked(b, s, not white) for s in (k, k - 1, k - 2)):
        out.append((k, k - 2, ''))
    legal = []                          # keep only moves that don't leave our king in check
    for m in out:
        nb = play(pos, m)[0]
        if not attacked(nb, nb.index('K' if white else 'k'), not white):
            legal.append(m)
    return legal


def play(pos, m):                       # returns the new position after move m
    b, white, castle, ep = pos
    fr, to, promo = m
    b = b[:]
    p = b[fr]
    b[fr], b[to] = '.', p
    if p in 'Pp' and to == ep:          # en passant
        b[to - 8 if white else to + 8] = '.'
    if promo:                           # promotion
        b[to] = promo.upper() if white else promo
    if p in 'Kk' and abs(to - fr) == 2: # castling: move the rook too
        rf, rt = (fr + 3, fr + 1) if to > fr else (fr - 4, fr - 1)
        b[rf], b[rt] = '.', b[rf]
    for sq, rights in ((4, 'KQ'), (60, 'kq'), (0, 'Q'), (7, 'K'), (56, 'q'), (63, 'k')):
        if sq in (fr, to):
            castle = ''.join(x for x in castle if x not in rights)
    new_ep = (fr + to) // 2 if p in 'Pp' and abs(to - fr) == 16 else None
    return (b, not white, castle, new_ep)


def evaluate(pos):                      # points for side to move: pieces + center bonus
    s = 0
    for sq, p in enumerate(pos[0]):
        if p != '.':
            r, c = divmod(sq, 8)
            v = VALUE[p.upper()]
            if p not in 'KkQq':
                v += 10 - 2 * (abs(3.5 - r) + abs(3.5 - c))
            s += v if p.isupper() else -v
    return s if pos[1] else -s


def search(pos, depth, alpha, beta, deadline):   # minimax with alpha-beta
    if time.time() > deadline:
        raise TimeoutError
    if depth == 0:
        return evaluate(pos)
    ms = moves(pos)
    if not ms:                                   # no moves: checkmate or stalemate
        b, white = pos[0], pos[1]
        return -99999 - depth if attacked(b, b.index('K' if white else 'k'), not white) else 0
    ms.sort(key=lambda m: pos[0][m[1]] == '.')   # captures first
    for m in ms:
        alpha = max(alpha, -search(play(pos, m), depth - 1, -beta, -alpha, deadline))
        if alpha >= beta:
            break
    return alpha


def best_move(pos, seconds, max_depth=50):       # search depth 1, 2, 3... until time is up
    start = time.time()
    ms = moves(pos)
    best = ms[0] if ms else None
    for depth in range(1, max_depth + 1):
        try:
            scores = [(-search(play(pos, m), depth - 1, -10 ** 9, 10 ** 9, start + seconds), m) for m in ms]
        except TimeoutError:
            break
        best = max(scores, key=lambda x: x[0])[1]
        ms.remove(best)
        ms.insert(0, best)
        if time.time() - start > seconds / 2:
            break
    return best


def name(sq): return 'abcdefgh'[sq % 8] + str(sq // 8 + 1)
def text(m): return name(m[0]) + name(m[1]) + m[2]


def from_fen(fen):
    f = fen.split()
    b = []
    for row in reversed(f[0].split('/')):
        for ch in row:
            b += ['.'] * int(ch) if ch.isdigit() else [ch]
    ep = None if f[3] == '-' else 'abcdefgh'.index(f[3][0]) + 8 * (int(f[3][1]) - 1)
    return (b, f[1] == 'w', f[2].replace('-', ''), ep)


def perft(pos, d):                      # test: start position depth 3 must give 8902
    return 1 if d == 0 else sum(perft(play(pos, m), d - 1) for m in moves(pos))


pos = from_fen(START)
for line in sys.stdin:                  # UCI: talk to Cute Chess
    w = line.split()
    if not w:
        continue
    if w[0] == 'uci':
        print('id name SmallEngine\nid author Your Team\nuciok')
    elif w[0] == 'isready':
        print('readyok')
    elif w[0] == 'position':
        if w[1] == 'startpos':
            pos, rest = from_fen(START), w[2:]
        else:
            pos, rest = from_fen(' '.join(w[2:8])), w[8:]
        for mv in rest[1:]:             # skip the word 'moves'
            pos = play(pos, next(m for m in moves(pos) if text(m) == mv))
    elif w[0] == 'go':
        get = lambda k: int(w[w.index(k) + 1]) if k in w else 0
        clock = get('wtime' if pos[1] else 'btime')
        secs = get('movetime') / 1250 or clock / 30000 or 3
        m = best_move(pos, secs, get('depth') or 50)
        print('bestmove', text(m) if m else '0000')
    elif w[0] == 'perft':
        print(perft(pos, int(w[1])))
    elif w[0] == 'quit':
        break
    sys.stdout.flush()
