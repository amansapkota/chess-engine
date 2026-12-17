"""Is a square attacked? Used for check and castling."""
from constants import KNIGHT, ROOK, BISHOP, KING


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
