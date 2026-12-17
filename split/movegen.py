"""Move generation: all moves, playing a move, legal-move filter."""
from constants import KNIGHT, ROOK, BISHOP, KING
from attack import attacked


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
