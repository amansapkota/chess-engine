"""Square names (e2), move text (e2e4) and reading FEN positions."""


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
