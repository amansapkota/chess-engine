"""Start here: python main.py (UCI), python main.py play, python main.py perft 3."""
import sys

from constants import START
from notation import from_fen
from perft import perft
from uci import uci
from play import play

if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'perft':          
        fen = ' '.join(sys.argv[3:]) or START
        print(perft(from_fen(fen), int(sys.argv[2])))
    elif len(sys.argv) > 1 and sys.argv[1] == 'play':          
        play()
    else:
        uci()                                              
