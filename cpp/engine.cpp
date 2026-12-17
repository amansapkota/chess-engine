#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using U64 = uint64_t;
using Move = uint16_t;

enum { WHITE, BLACK };
enum { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };
constexpr int NO_PIECE = 12;
constexpr int MAXPLY = 128;
constexpr int INF = 32001;
constexpr int MATE = 32000;
constexpr int MATE_BOUND = MATE - 256;
constexpr int NO_EVAL = -INF - 1;
constexpr int HIST_SIZE = 4096;

inline int lsb(U64 b) { return std::countr_zero(b); }
inline int popcnt(U64 b) { return std::popcount(b); }
inline int poplsb(U64& b) { int s = lsb(b); b &= b - 1; return s; }
inline U64 bit(int sq) { return 1ULL << sq; }
inline int ptype(int pc) { return pc % 6; }
inline int pcolor(int pc) { return pc / 6; }

constexpr U64 FILE_A = 0x0101010101010101ULL;
constexpr U64 FILE_H = FILE_A << 7;
constexpr U64 RANK_1 = 0xFFULL;
constexpr U64 RANK_8 = RANK_1 << 56;

enum {
    QUIET = 0, DOUBLE_PUSH = 1, KING_CASTLE = 2, QUEEN_CASTLE = 3,
    CAPTURE = 4, EP_CAPTURE = 5,
    PROMO = 8, PROMO_CAPTURE = 12
};
inline Move mkMove(int from, int to, int flag) { return Move(from | (to << 6) | (flag << 12)); }
inline int mFrom(Move m) { return m & 63; }
inline int mTo(Move m) { return (m >> 6) & 63; }
inline int mFlag(Move m) { return m >> 12; }
inline bool isCap(Move m) { return mFlag(m) & 4; }
inline bool isPromo(Move m) { return mFlag(m) & 8; }
inline int promoType(Move m) { return (mFlag(m) & 3) + KNIGHT; }
constexpr Move NULL_MOVE = 0;

std::string sqName(int sq) { return std::string{char('a' + sq % 8), char('1' + sq / 8)}; }
std::string moveStr(Move m) {
    if (!m) return "0000";
    std::string s = sqName(mFrom(m)) + sqName(mTo(m));
    if (isPromo(m)) s += "nbrq"[promoType(m) - KNIGHT];
    return s;
}

U64 PawnAtt[2][64], KnightAtt[64], KingAtt[64];
U64 FileMask[8], AdjFiles[8], PassedMask[2][64];

struct Magic { U64 mask, magic; U64* att; int shift; };
Magic BMag[64], RMag[64];
U64 RookTable[102400], BishopTable[5248];

inline U64 bishopAtt(int sq, U64 occ) { const Magic& m = BMag[sq]; return m.att[((occ & m.mask) * m.magic) >> m.shift]; }
inline U64 rookAtt(int sq, U64 occ) { const Magic& m = RMag[sq]; return m.att[((occ & m.mask) * m.magic) >> m.shift]; }
inline U64 queenAtt(int sq, U64 occ) { return bishopAtt(sq, occ) | rookAtt(sq, occ); }

static U64 slide(int sq, U64 occ, bool rook) {
    static const int rd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int bd[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    const int (*d)[2] = rook ? rd : bd;
    U64 a = 0;
    for (int i = 0; i < 4; i++) {
        int r = sq / 8 + d[i][0], f = sq % 8 + d[i][1];
        while (r >= 0 && r < 8 && f >= 0 && f < 8) {
            a |= bit(r * 8 + f);
            if (occ & bit(r * 8 + f)) break;
            r += d[i][0]; f += d[i][1];
        }
    }
    return a;
}

static U64 rngState = 0x9E3779B97F4A7C15ULL;
static U64 rnd() {
    rngState ^= rngState >> 12; rngState ^= rngState << 25; rngState ^= rngState >> 27;
    return rngState * 2685821657736338717ULL;
}

static void initMagics(bool rook) {
    Magic* mags = rook ? RMag : BMag;
    U64* ptr = rook ? RookTable : BishopTable;
    std::vector<U64> occs(4096), refs(4096);
    std::vector<int> epoch(4096, 0);
    for (int sq = 0; sq < 64; sq++) {
        U64 edges = ((RANK_1 | RANK_8) & ~(RANK_1 << (8 * (sq / 8)))) |
                    ((FILE_A | FILE_H) & ~(FILE_A << (sq % 8)));
        Magic& m = mags[sq];
        m.mask = slide(sq, 0, rook) & ~edges;
        int bits = popcnt(m.mask);
        m.shift = 64 - bits;
        m.att = ptr;
        int n = 0;
        U64 sub = 0;
        do { occs[n] = sub; refs[n] = slide(sq, sub, rook); n++; sub = (sub - m.mask) & m.mask; } while (sub);
        for (int attempt = 1;; attempt++) {
            U64 magic;
            do { magic = rnd() & rnd() & rnd(); } while (popcnt((m.mask * magic) >> 56) < 6);
            bool ok = true;
            for (int i = 0; i < n && ok; i++) {
                int idx = int((occs[i] * magic) >> m.shift);
                if (epoch[idx] < attempt) { epoch[idx] = attempt; m.att[idx] = refs[i]; }
                else if (m.att[idx] != refs[i]) ok = false;
            }
            if (ok) { m.magic = magic; break; }
        }
        std::fill(epoch.begin(), epoch.end(), 0);
        ptr += n;
    }
}

static void initAttacks() {
    for (int sq = 0; sq < 64; sq++) {
        int r = sq / 8, f = sq % 8;
        auto add = [&](U64& t, int dr, int df) {
            int rr = r + dr, ff = f + df;
            if (rr >= 0 && rr < 8 && ff >= 0 && ff < 8) t |= bit(rr * 8 + ff);
        };
        PawnAtt[WHITE][sq] = PawnAtt[BLACK][sq] = KnightAtt[sq] = KingAtt[sq] = 0;
        add(PawnAtt[WHITE][sq], 1, -1); add(PawnAtt[WHITE][sq], 1, 1);
        add(PawnAtt[BLACK][sq], -1, -1); add(PawnAtt[BLACK][sq], -1, 1);
        const int kn[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
        for (auto& d : kn) add(KnightAtt[sq], d[0], d[1]);
        for (int dr = -1; dr <= 1; dr++)
            for (int df = -1; df <= 1; df++)
                if (dr || df) add(KingAtt[sq], dr, df);
    }
    for (int f = 0; f < 8; f++) FileMask[f] = FILE_A << f;
    for (int f = 0; f < 8; f++) AdjFiles[f] = (f > 0 ? FileMask[f - 1] : 0) | (f < 7 ? FileMask[f + 1] : 0);
    for (int sq = 0; sq < 64; sq++) {
        int r = sq / 8, f = sq % 8;
        U64 files = FileMask[f] | AdjFiles[f];
        U64 above = r < 7 ? ~0ULL << (8 * (r + 1)) : 0;
        U64 below = r > 0 ? ~0ULL >> (8 * (8 - r)) : 0;
        PassedMask[WHITE][sq] = files & above;
        PassedMask[BLACK][sq] = files & below;
    }
    initMagics(true);
    initMagics(false);
}

U64 ZPiece[12][64], ZSide, ZCastle[16], ZEp[8];
static void initZobrist() {
    for (auto& p : ZPiece) for (auto& s : p) s = rnd();
    ZSide = rnd();
    for (auto& c : ZCastle) c = rnd();
    for (auto& e : ZEp) e = rnd();
}

int CastleMask[64];
struct Undo { U64 key; int captured, castle, ep, half; };

struct MoveList {
    Move moves[256];
    int scores[256];
    int count = 0;
    void add(Move m) { moves[count++] = m; }
};

struct Position {
    U64 bb[12]{}, occ[3]{};
    int board[64];
    int side = WHITE, castle = 0, ep = -1, half = 0, gply = 0;
    U64 key = 0;
    Undo hist[HIST_SIZE];
    U64 keys[HIST_SIZE];

    template <bool HASH> void put(int pc, int sq) {
        bb[pc] |= bit(sq); occ[pcolor(pc)] |= bit(sq); occ[2] |= bit(sq); board[sq] = pc;
        if (HASH) key ^= ZPiece[pc][sq];
    }
    template <bool HASH> void remove(int sq) {
        int pc = board[sq];
        bb[pc] ^= bit(sq); occ[pcolor(pc)] ^= bit(sq); occ[2] ^= bit(sq); board[sq] = NO_PIECE;
        if (HASH) key ^= ZPiece[pc][sq];
    }
    template <bool HASH> void move(int from, int to) {
        int pc = board[from];
        U64 ft = bit(from) | bit(to);
        bb[pc] ^= ft; occ[pcolor(pc)] ^= ft; occ[2] ^= ft;
        board[to] = pc; board[from] = NO_PIECE;
        if (HASH) key ^= ZPiece[pc][from] ^ ZPiece[pc][to];
    }

    int kingSq(int c) const { return lsb(bb[c * 6 + KING]); }

    bool attacked(int sq, int by) const {
        const int o = by * 6;
        if (PawnAtt[by ^ 1][sq] & bb[o + PAWN]) return true;
        if (KnightAtt[sq] & bb[o + KNIGHT]) return true;
        if (KingAtt[sq] & bb[o + KING]) return true;
        if (bishopAtt(sq, occ[2]) & (bb[o + BISHOP] | bb[o + QUEEN])) return true;
        if (rookAtt(sq, occ[2]) & (bb[o + ROOK] | bb[o + QUEEN])) return true;
        return false;
    }
    bool inCheck() const { return attacked(kingSq(side), side ^ 1); }

    U64 attackersTo(int sq, U64 o) const {
        return (PawnAtt[BLACK][sq] & bb[PAWN]) | (PawnAtt[WHITE][sq] & bb[6 + PAWN]) |
               (KnightAtt[sq] & (bb[KNIGHT] | bb[6 + KNIGHT])) |
               (KingAtt[sq] & (bb[KING] | bb[6 + KING])) |
               (bishopAtt(sq, o) & (bb[BISHOP] | bb[6 + BISHOP] | bb[QUEEN] | bb[6 + QUEEN])) |
               (rookAtt(sq, o) & (bb[ROOK] | bb[6 + ROOK] | bb[QUEEN] | bb[6 + QUEEN]));
    }

    bool nonPawn(int c) const {
        return bb[c * 6 + KNIGHT] | bb[c * 6 + BISHOP] | bb[c * 6 + ROOK] | bb[c * 6 + QUEEN];
    }

    bool setFen(const std::string& fen) {
        std::istringstream ss(fen);
        std::string pieces, stm, cas, eps;
        int hm = 0, fm = 1;
        ss >> pieces >> stm >> cas >> eps;
        if (!(ss >> hm)) hm = 0;
        if (!(ss >> fm)) fm = 1;
        for (auto& b : bb) b = 0;
        occ[0] = occ[1] = occ[2] = 0;
        for (int i = 0; i < 64; i++) board[i] = NO_PIECE;
        key = 0;
        int r = 7, f = 0;
        for (char ch : pieces) {
            if (ch == '/') { r--; f = 0; continue; }
            if (isdigit((unsigned char)ch)) { f += ch - '0'; continue; }
            const char* names = "PNBRQKpnbrqk";
            const char* p = strchr(names, ch);
            if (!p || r < 0 || f > 7) return false;
            put<true>(int(p - names), r * 8 + f);
            f++;
        }
        if (popcnt(bb[KING]) != 1 || popcnt(bb[6 + KING]) != 1) return false;
        side = stm == "b" ? BLACK : WHITE;
        castle = 0;
        for (char ch : cas) {
            if (ch == 'K') castle |= 1;
            if (ch == 'Q') castle |= 2;
            if (ch == 'k') castle |= 4;
            if (ch == 'q') castle |= 8;
        }
        ep = (eps.size() == 2 && eps[0] >= 'a' && eps[0] <= 'h') ? (eps[0] - 'a') + 8 * (eps[1] - '1') : -1;
        half = hm;
        gply = 0;
        if (side == BLACK) key ^= ZSide;
        key ^= ZCastle[castle];
        if (ep != -1) key ^= ZEp[ep & 7];
        keys[0] = key;
        return true;
    }

    bool make(Move m) {
        const int from = mFrom(m), to = mTo(m), fl = mFlag(m);
        const int pc = board[from], us = side, them = us ^ 1;
        Undo& u = hist[gply];
        u.key = key; u.castle = castle; u.ep = ep; u.half = half; u.captured = NO_PIECE;
        if (ep != -1) { key ^= ZEp[ep & 7]; ep = -1; }
        half++;
        if (fl == EP_CAPTURE) {
            int cs = to + (us == WHITE ? -8 : 8);
            u.captured = board[cs];
            remove<true>(cs);
        } else if (fl & 4) {
            u.captured = board[to];
            remove<true>(to);
        }
        if (u.captured != NO_PIECE || ptype(pc) == PAWN) half = 0;
        move<true>(from, to);
        if (fl == DOUBLE_PUSH) {
            ep = from + (us == WHITE ? 8 : -8);
            key ^= ZEp[ep & 7];
        } else if (fl & 8) {
            remove<true>(to);
            put<true>(us * 6 + promoType(m), to);
        } else if (fl == KING_CASTLE) {
            move<true>(to + 1, to - 1);
        } else if (fl == QUEEN_CASTLE) {
            move<true>(to - 2, to + 1);
        }
        key ^= ZCastle[castle];
        castle &= CastleMask[from] & CastleMask[to];
        key ^= ZCastle[castle];
        side = them;
        key ^= ZSide;
        keys[++gply] = key;
        if (attacked(kingSq(us), them)) { unmake(m); return false; }
        return true;
    }

    void unmake(Move m) {
        const Undo& u = hist[--gply];
        side ^= 1;
        const int us = side, from = mFrom(m), to = mTo(m), fl = mFlag(m);
        if (fl & 8) { remove<false>(to); put<false>(us * 6 + PAWN, to); }
        else if (fl == KING_CASTLE) move<false>(to - 1, to + 1);
        else if (fl == QUEEN_CASTLE) move<false>(to + 1, to - 2);
        move<false>(to, from);
        if (u.captured != NO_PIECE)
            put<false>(u.captured, fl == EP_CAPTURE ? to + (us == WHITE ? -8 : 8) : to);
        castle = u.castle; ep = u.ep; half = u.half; key = u.key;
    }

    void makeNull() {
        Undo& u = hist[gply];
        u.key = key; u.castle = castle; u.ep = ep; u.half = half; u.captured = NO_PIECE;
        if (ep != -1) { key ^= ZEp[ep & 7]; ep = -1; }
        side ^= 1; key ^= ZSide; half = 0;
        keys[++gply] = key;
    }
    void unmakeNull() {
        const Undo& u = hist[--gply];
        side ^= 1; key = u.key; ep = u.ep; half = u.half; castle = u.castle;
    }

    bool isDraw() const {
        if (half >= 100) return true;
        for (int i = gply - 2; i >= 0 && i >= gply - half; i -= 2)
            if (keys[i] == key) return true;
        if (!(bb[PAWN] | bb[6 + PAWN] | bb[ROOK] | bb[6 + ROOK] | bb[QUEEN] | bb[6 + QUEEN]) &&
            popcnt(bb[KNIGHT] | bb[6 + KNIGHT] | bb[BISHOP] | bb[6 + BISHOP]) <= 1)
            return true;
        return false;
    }
    void generate(MoveList& ml, bool capturesOnly) const {
        const int us = side, them = us ^ 1;
        const U64 own = occ[us], enemy = occ[them], empty = ~occ[2];
        const int fwd = us == WHITE ? 8 : -8;
        const int startRank = us == WHITE ? 1 : 6, promoRank = us == WHITE ? 7 : 0;

        U64 pawns = bb[us * 6 + PAWN];
        while (pawns) {
            int from = poplsb(pawns), to = from + fwd;
            if (empty & bit(to)) {
                if (to / 8 == promoRank) {
                    ml.add(mkMove(from, to, PROMO | 3));
                    if (!capturesOnly)
                        for (int p = 0; p < 3; p++) ml.add(mkMove(from, to, PROMO | p));
                } else if (!capturesOnly) {
                    ml.add(mkMove(from, to, QUIET));
                    if (from / 8 == startRank && (empty & bit(to + fwd)))
                        ml.add(mkMove(from, to + fwd, DOUBLE_PUSH));
                }
            }
            U64 caps = PawnAtt[us][from] & enemy;
            while (caps) {
                int t = poplsb(caps);
                if (t / 8 == promoRank)
                    for (int p = 3; p >= 0; p--) ml.add(mkMove(from, t, PROMO_CAPTURE | p));
                else
                    ml.add(mkMove(from, t, CAPTURE));
            }
            if (ep != -1 && (PawnAtt[us][from] & bit(ep))) ml.add(mkMove(from, ep, EP_CAPTURE));
        }

        const U64 targetMask = capturesOnly ? enemy : ~own;
        for (int pt = KNIGHT; pt <= KING; pt++) {
            U64 pcs = bb[us * 6 + pt];
            while (pcs) {
                int from = poplsb(pcs);
                U64 a;
                switch (pt) {
                    case KNIGHT: a = KnightAtt[from]; break;
                    case BISHOP: a = bishopAtt(from, occ[2]); break;
                    case ROOK: a = rookAtt(from, occ[2]); break;
                    case QUEEN: a = queenAtt(from, occ[2]); break;
                    default: a = KingAtt[from]; break;
                }
                a &= targetMask;
                while (a) {
                    int t = poplsb(a);
                    ml.add(mkMove(from, t, (enemy & bit(t)) ? CAPTURE : QUIET));
                }
            }
        }

        if (!capturesOnly) {
            const int k = us == WHITE ? 4 : 60;
            const int kBit = us == WHITE ? 1 : 4, qBit = us == WHITE ? 2 : 8;
            if ((castle & kBit) && !(occ[2] & (bit(k + 1) | bit(k + 2))) &&
                !attacked(k, them) && !attacked(k + 1, them) && !attacked(k + 2, them))
                ml.add(mkMove(k, k + 2, KING_CASTLE));
            if ((castle & qBit) && !(occ[2] & (bit(k - 1) | bit(k - 2) | bit(k - 3))) &&
                !attacked(k, them) && !attacked(k - 1, them) && !attacked(k - 2, them))
                ml.add(mkMove(k, k - 2, QUEEN_CASTLE));
        }
    }
};

const int SeeVal[6] = {100, 320, 330, 500, 950, 20000};

bool see(const Position& p, Move m, int threshold) {
    const int fl = mFlag(m);
    if (fl == KING_CASTLE || fl == QUEEN_CASTLE || fl == EP_CAPTURE || (fl & 8)) return true;
    const int from = mFrom(m), to = mTo(m);
    int balance = (p.board[to] != NO_PIECE ? SeeVal[ptype(p.board[to])] : 0) - threshold;
    if (balance < 0) return false;
    balance -= SeeVal[ptype(p.board[from])];
    if (balance >= 0) return true;

    const U64 bishops = p.bb[BISHOP] | p.bb[6 + BISHOP] | p.bb[QUEEN] | p.bb[6 + QUEEN];
    const U64 rooks = p.bb[ROOK] | p.bb[6 + ROOK] | p.bb[QUEEN] | p.bb[6 + QUEEN];
    U64 occ = p.occ[2] ^ bit(from) ^ bit(to);
    U64 attackers = p.attackersTo(to, occ) & occ;
    int colour = p.side ^ 1;
    while (true) {
        U64 mine = attackers & p.occ[colour];
        if (!mine) break;
        int victim;
        for (victim = PAWN; victim < KING; victim++)
            if (mine & p.bb[colour * 6 + victim]) break;
        occ ^= bit(lsb(mine & p.bb[colour * 6 + victim]));
        if (victim == PAWN || victim == BISHOP || victim == QUEEN) attackers |= bishopAtt(to, occ) & bishops;
        if (victim == ROOK || victim == QUEEN) attackers |= rookAtt(to, occ) & rooks;
        attackers &= occ;
        colour ^= 1;
        balance = -balance - 1 - SeeVal[victim];
        if (balance >= 0) {
            if (victim == KING && (attackers & p.occ[colour])) colour ^= 1;
            break;
        }
    }
    return p.side != colour;
}

const int MgVal[6] = {82, 337, 365, 477, 1025, 0};
const int EgVal[6] = {94, 281, 297, 512, 936, 0};
const int PhaseInc[6] = {0, 1, 1, 2, 4, 0};
const int MgPst[6][64] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 98, 134, 61, 95, 68, 126, 34, -11, -6, 7, 26, 31, 65, 56, 25, -20,
     -14, 13, 6, 21, 23, 12, 17, -23, -27, -2, -5, 12, 17, 6, 10, -25, -26, -4, -4, -10, 3, 3, 33, -12,
     -35, -1, -20, -23, -15, 24, 38, -22, 0, 0, 0, 0, 0, 0, 0, 0},
    {-167, -89, -34, -49, 61, -97, -15, -107, -73, -41, 72, 36, 23, 62, 7, -17, -47, 60, 37, 65, 84, 129, 73, 44,
     -9, 17, 19, 53, 37, 69, 18, 22, -13, 4, 16, 13, 28, 19, 21, -8, -23, -9, 12, 10, 19, 17, 25, -16,
     -29, -53, -12, -3, -1, 18, -14, -19, -105, -21, -58, -33, -17, -28, -19, -23},
    {-29, 4, -82, -37, -25, -42, 7, -8, -26, 16, -18, -13, 30, 59, 18, -47, -16, 37, 43, 40, 35, 50, 37, -2,
     -4, 5, 19, 50, 37, 37, 7, -2, -6, 13, 13, 26, 34, 12, 10, 4, 0, 15, 15, 15, 14, 27, 18, 10,
     4, 15, 16, 0, 7, 21, 33, 1, -33, -3, -14, -21, -13, -12, -39, -21},
    {32, 42, 32, 51, 63, 9, 31, 43, 27, 32, 58, 62, 80, 67, 26, 44, -5, 19, 26, 36, 17, 45, 61, 16,
     -24, -11, 7, 26, 24, 35, -8, -20, -36, -26, -12, -1, 9, -7, 6, -23, -45, -25, -16, -17, 3, 0, -5, -33,
     -44, -16, -20, -9, -1, 11, -6, -71, -19, -13, 1, 17, 16, 7, -37, -26},
    {-28, 0, 29, 12, 59, 44, 43, 45, -24, -39, -5, 1, -16, 57, 28, 54, -13, -17, 7, 8, 29, 56, 47, 57,
     -27, -27, -16, -16, -1, 17, -2, 1, -9, -26, -9, -10, -2, -4, 3, -3, -14, 2, -11, -2, -5, 2, 14, 5,
     -35, -8, 11, 2, 8, 15, -3, 1, -1, -18, -9, 10, -15, -25, -31, -50},
    {-65, 23, 16, -15, -56, -34, 2, 13, 29, -1, -20, -7, -8, -4, -38, -29, -9, 24, 2, -16, -20, 6, 22, -22,
     -17, -20, -12, -27, -30, -25, -14, -36, -49, -1, -27, -39, -46, -44, -33, -51, -14, -14, -22, -46, -44, -30, -15, -27,
     1, 7, -8, -64, -43, -16, 9, 8, -15, 36, 12, -54, 8, -28, 24, 14}};
const int EgPst[6][64] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 178, 173, 158, 134, 147, 132, 165, 187, 94, 100, 85, 67, 56, 53, 82, 84,
     32, 24, 13, 5, -2, 4, 17, 17, 13, 9, -3, -7, -7, -8, 3, -1, 4, 7, -6, 1, 0, -5, -1, -8,
     13, 8, 8, 10, 13, 0, 2, -7, 0, 0, 0, 0, 0, 0, 0, 0},
    {-58, -38, -13, -28, -31, -27, -63, -99, -25, -8, -25, -2, -9, -25, -24, -52, -24, -20, 10, 9, -1, -9, -19, -41,
     -17, 3, 22, 22, 22, 11, 8, -18, -18, -6, 16, 25, 16, 17, 4, -18, -23, -3, -1, 15, 10, -3, -20, -22,
     -42, -20, -10, -5, -2, -20, -23, -44, -29, -51, -23, -15, -22, -18, -50, -64},
    {-14, -21, -11, -8, -7, -9, -17, -24, -8, -4, 7, -12, -3, -13, -4, -14, 2, -8, 0, -1, -2, 6, 0, 4,
     -3, 9, 12, 9, 14, 10, 3, 2, -6, 3, 13, 19, 7, 10, -3, -9, -12, -3, 8, 10, 13, 3, -7, -15,
     -14, -18, -7, -1, 4, -9, -15, -27, -23, -9, -23, -5, -9, -16, -5, -17},
    {13, 10, 18, 15, 12, 12, 8, 5, 11, 13, 13, 11, -3, 3, 8, 3, 7, 7, 7, 5, 4, -3, -5, -3,
     4, 3, 13, 1, 2, 1, -1, 2, 3, 5, 8, 4, -5, -6, -8, -11, -4, 0, -5, -1, -7, -12, -8, -16,
     -6, -6, 0, 2, -9, -9, -11, -3, -9, 2, 3, -1, -5, -13, 4, -20},
    {-9, 22, 22, 27, 27, 19, 10, 20, -17, 20, 32, 41, 58, 25, 30, 0, -20, 6, 9, 49, 47, 35, 19, 9,
     3, 22, 24, 45, 57, 40, 57, 36, -18, 28, 19, 47, 31, 34, 39, 23, -16, -27, 15, 6, 9, 17, 10, 5,
     -22, -23, -30, -16, -16, -23, -36, -32, -33, -28, -22, -43, -5, -32, -20, -41},
    {-74, -35, -18, -18, -11, 15, 4, -17, -12, 17, 14, 17, 17, 38, 23, 11, 10, 17, 23, 15, 20, 45, 44, 13,
     -8, 22, 24, 27, 26, 33, 26, 3, -18, -4, 21, 24, 27, 23, 9, -11, -19, -3, 11, 21, 23, 16, 7, -9,
     -27, -11, 4, 13, 14, 4, -5, -17, -53, -34, -21, -11, -28, -14, -24, -43}};

int MgTable[12][64], EgTable[12][64];
static void initEval() {
    for (int pt = 0; pt < 6; pt++)
        for (int sq = 0; sq < 64; sq++) {
            MgTable[pt][sq] = MgVal[pt] + MgPst[pt][sq ^ 56];
            EgTable[pt][sq] = EgVal[pt] + EgPst[pt][sq ^ 56];
            MgTable[6 + pt][sq] = MgVal[pt] + MgPst[pt][sq];
            EgTable[6 + pt][sq] = EgVal[pt] + EgPst[pt][sq];
        }
    for (int sq = 0; sq < 64; sq++) CastleMask[sq] = 15;
    CastleMask[4] = ~3 & 15; CastleMask[7] = ~1 & 15; CastleMask[0] = ~2 & 15;
    CastleMask[60] = ~12 & 15; CastleMask[63] = ~4 & 15; CastleMask[56] = ~8 & 15;
}

const int MobMg[4] = {4, 5, 3, 1}, MobEg[4] = {4, 5, 5, 3}, MobCenter[4] = {4, 7, 7, 14};
const int PassedMg[8] = {0, 0, 5, 10, 20, 35, 60, 0};
const int PassedEg[8] = {0, 10, 15, 25, 45, 70, 110, 0};
const int KingAttW[6] = {0, 2, 2, 3, 5, 0};

int evaluate(const Position& p) {
    int mg[2] = {0, 0}, eg[2] = {0, 0}, phase = 0;
    const U64 occ = p.occ[2];
    const U64 wp = p.bb[PAWN], bp = p.bb[6 + PAWN];
    const U64 pawnAtt[2] = {((wp << 9) & ~FILE_A) | ((wp << 7) & ~FILE_H),
                            ((bp >> 7) & ~FILE_A) | ((bp >> 9) & ~FILE_H)};
    const int ksq[2] = {p.kingSq(WHITE), p.kingSq(BLACK)};
    const U64 zone[2] = {KingAtt[ksq[0]] | bit(ksq[0]), KingAtt[ksq[1]] | bit(ksq[1])};
    int kUnits[2] = {0, 0}, kAttackers[2] = {0, 0};

    for (int c = 0; c < 2; c++) {
        const int them = c ^ 1;
        const U64 safe = ~p.occ[c] & ~pawnAtt[them];
        const U64 myPawns = p.bb[c * 6 + PAWN], theirPawns = p.bb[them * 6 + PAWN];
        for (int pt = 0; pt < 6; pt++) {
            U64 b = p.bb[c * 6 + pt];
            while (b) {
                int sq = poplsb(b);
                mg[c] += MgTable[c * 6 + pt][sq];
                eg[c] += EgTable[c * 6 + pt][sq];
                phase += PhaseInc[pt];
                if (pt >= KNIGHT && pt <= QUEEN) {
                    U64 a = pt == KNIGHT ? KnightAtt[sq] : pt == BISHOP ? bishopAtt(sq, occ)
                          : pt == ROOK ? rookAtt(sq, occ) : queenAtt(sq, occ);
                    int mob = popcnt(a & safe), i = pt - 1;
                    mg[c] += MobMg[i] * (mob - MobCenter[i]);
                    eg[c] += MobEg[i] * (mob - MobCenter[i]);
                    U64 za = a & zone[them];
                    if (za) { kUnits[them] += KingAttW[pt] * popcnt(za); kAttackers[them]++; }
                    if (pt == ROOK) {
                        U64 fm = FileMask[sq & 7];
                        if (!(fm & (wp | bp))) { mg[c] += 25; eg[c] += 10; }
                        else if (!(fm & myPawns)) { mg[c] += 12; eg[c] += 6; }
                    }
                }
            }
        }
        for (int f = 0; f < 8; f++) {
            int n = popcnt(myPawns & FileMask[f]);
            if (!n) continue;
            if (n > 1) { mg[c] -= 10 * (n - 1); eg[c] -= 20 * (n - 1); }
            if (!(myPawns & AdjFiles[f])) { mg[c] -= 10 * n; eg[c] -= 12 * n; }
        }
        U64 b = myPawns;
        while (b) {
            int sq = poplsb(b);
            if (!(PassedMask[c][sq] & theirPawns)) {
                int r = c == WHITE ? sq / 8 : 7 - sq / 8;
                mg[c] += PassedMg[r];
                eg[c] += PassedEg[r];
            }
        }
        if (popcnt(p.bb[c * 6 + BISHOP]) >= 2) { mg[c] += 30; eg[c] += 50; }
        int k = ksq[c], kr = c == WHITE ? k / 8 : 7 - k / 8;
        if (kr <= 1) {
            U64 files = FileMask[k & 7] | AdjFiles[k & 7];
            int r1 = c == WHITE ? k / 8 + 1 : k / 8 - 1, r2 = c == WHITE ? k / 8 + 2 : k / 8 - 2;
            mg[c] += 12 * popcnt(myPawns & files & (RANK_1 << (8 * r1)));
            mg[c] += 6 * popcnt(myPawns & files & (RANK_1 << (8 * r2)));
        }
    }
    for (int c = 0; c < 2; c++)
        if (kAttackers[c] >= 2) mg[c] -= std::min(kUnits[c] * kUnits[c] / 4, 600);

    if (phase > 24) phase = 24;
    int mgS = mg[0] - mg[1], egS = eg[0] - eg[1];
    int score = (mgS * phase + egS * (24 - phase)) / 24;
    int strong = score > 0 ? WHITE : BLACK;
    if (!p.bb[strong * 6 + PAWN]) {
        auto npm = [&](int c) {
            return 320 * popcnt(p.bb[c * 6 + KNIGHT]) + 330 * popcnt(p.bb[c * 6 + BISHOP]) +
                   500 * popcnt(p.bb[c * 6 + ROOK]) + 950 * popcnt(p.bb[c * 6 + QUEEN]);
        };
        if (npm(strong) - npm(strong ^ 1) <= 350) score /= 8;
    }
    score = p.side == WHITE ? score : -score;
    return score + 10; 
}
enum { BOUND_NONE, BOUND_UPPER, BOUND_LOWER, BOUND_EXACT };

struct TTEntry { std::atomic<U64> key{0}, data{0}; };

struct TTData { Move move; int score, eval, depth, bound; };

struct TT {
    std::unique_ptr<TTEntry[]> table;
    U64 mask = 0;
    uint8_t age = 0;

    void resize(size_t mb) {
        size_t n = 1;
        while (n * 2 * sizeof(TTEntry) <= mb * 1024 * 1024) n *= 2;
        table.reset(new TTEntry[n]);
        mask = n - 1;
    }
    void clear() {
        for (U64 i = 0; i <= mask; i++) { table[i].key.store(0, std::memory_order_relaxed); table[i].data.store(0, std::memory_order_relaxed); }
        age = 0;
    }
    bool probe(U64 key, TTData& out) const {
        const TTEntry& e = table[key & mask];
        U64 k = e.key.load(std::memory_order_relaxed), d = e.data.load(std::memory_order_relaxed);
        if ((k ^ d) != key || !d) return false;
        out.move = Move(d & 0xFFFF);
        out.score = int16_t((d >> 16) & 0xFFFF);
        out.eval = int16_t((d >> 32) & 0xFFFF);
        out.depth = int((d >> 48) & 0xFF);
        out.bound = int((d >> 56) & 3);
        return true;
    }
    void store(U64 key, Move m, int score, int eval, int depth, int bound) {
        TTEntry& e = table[key & mask];
        U64 ok = e.key.load(std::memory_order_relaxed), od = e.data.load(std::memory_order_relaxed);
        bool same = (ok ^ od) == key;
        int oldDepth = int((od >> 48) & 0xFF), oldAge = int(od >> 58);
        if (same && !m) m = Move(od & 0xFFFF);
        if (!same || bound == BOUND_EXACT || depth + 3 >= oldDepth || oldAge != (age & 63)) {
            U64 d = U64(m) | (U64(uint16_t(int16_t(score))) << 16) | (U64(uint16_t(int16_t(eval))) << 32) |
                    (U64(std::clamp(depth, 0, 255)) << 48) | (U64(bound) << 56) | (U64(age & 63) << 58);
            e.key.store(key ^ d, std::memory_order_relaxed);
            e.data.store(d, std::memory_order_relaxed);
        }
    }
    int hashfull() const {
        int n = 0;
        for (int i = 0; i < 1000; i++) {
            U64 d = table[i].data.load(std::memory_order_relaxed);
            if (d && int(d >> 58) == (age & 63)) n++;
        }
        return n;
    }
};

TT tt;

inline int scoreToTT(int s, int ply) { return s >= MATE_BOUND ? s + ply : s <= -MATE_BOUND ? s - ply : s; }
inline int scoreFromTT(int s, int ply) { return s >= MATE_BOUND ? s - ply : s <= -MATE_BOUND ? s + ply : s; }
using Clock = std::chrono::steady_clock;

struct Limits {
    int depth = MAXPLY - 1;
    long long nodes = 0;
    long long softMs = 0, hardMs = 0;
    bool timed = false, infinite = false;
};

std::atomic<bool> stopFlag{false};
Limits limits;
Clock::time_point startTime;
int numThreads = 1;
int moveOverhead = 30;
int Lmr[64][64];

long long elapsedMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - startTime).count();
}

struct StackEntry { Move move; int piece; int eval; Move killers[2]; };

struct Thread {
    int id = 0;
    Position pos;
    std::atomic<U64> nodes{0};
    int seldepth = 0;
    int history[2][64][64];
    Move counter[12][64];
    StackEntry stackBuf[MAXPLY + 8];
    StackEntry* ss = stackBuf + 4;  
    Move pv[MAXPLY + 1][MAXPLY + 1];
    int pvLen[MAXPLY + 1];
    Move bestMove = 0;
    int bestScore = 0, completedDepth = 0;

    void clearHeuristics() {
        memset(history, 0, sizeof(history));
        memset(counter, 0, sizeof(counter));
        memset(stackBuf, 0, sizeof(stackBuf));
    }
    void addNode() { nodes.store(nodes.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed); }
};

std::vector<std::unique_ptr<Thread>> threads;

U64 totalNodes() {
    U64 n = 0;
    for (auto& t : threads) n += t->nodes.load(std::memory_order_relaxed);
    return n;
}

void checkLimits(Thread& t) {
    if (t.id != 0 || (t.nodes.load(std::memory_order_relaxed) & 1023)) return;
    if (limits.timed && elapsedMs() >= limits.hardMs) stopFlag = true;
    if (limits.nodes && (long long)totalNodes() >= limits.nodes) stopFlag = true;
}

inline void updateHistory(int& h, int bonus) { h += bonus - h * std::abs(bonus) / 16384; }

void scoreMoves(Thread& t, const Position& p, MoveList& ml, Move ttMove, int ply, Move counterMove, bool qs) {
    for (int i = 0; i < ml.count; i++) {
        Move m = ml.moves[i];
        int& s = ml.scores[i];
        if (m == ttMove) { s = 30000000; continue; }
        if (isCap(m)) {
            int victim = mFlag(m) == EP_CAPTURE ? PAWN : ptype(p.board[mTo(m)]);
            int attacker = ptype(p.board[mFrom(m)]);
            int mvv = SeeVal[victim] * 8 - attacker;
            if (isPromo(m)) mvv += SeeVal[promoType(m)];
            s = (qs || see(p, m, 0) ? 20000000 : -2000000) + mvv;
        } else if (isPromo(m)) {
            s = promoType(m) == QUEEN ? 19000000 : -3000000;
        } else if (m == t.ss[ply].killers[0]) {
            s = 9000000;
        } else if (m == t.ss[ply].killers[1]) {
            s = 8900000;
        } else if (m == counterMove) {
            s = 8800000;
        } else {
            s = t.history[p.side][mFrom(m)][mTo(m)];
        }
    }
}

inline Move pickNext(MoveList& ml, int i) {
    int best = i;
    for (int j = i + 1; j < ml.count; j++)
        if (ml.scores[j] > ml.scores[best]) best = j;
    std::swap(ml.moves[i], ml.moves[best]);
    std::swap(ml.scores[i], ml.scores[best]);
    return ml.moves[i];
}

int qsearch(Thread& t, int alpha, int beta, int ply) {
    Position& p = t.pos;
    t.pvLen[ply] = ply;
    t.addNode();
    checkLimits(t);
    if (stopFlag.load(std::memory_order_relaxed)) return 0;
    if (ply > t.seldepth) t.seldepth = ply;
    if (p.isDraw()) return 0;
    if (ply >= MAXPLY - 1) return evaluate(p);

    const bool pvNode = beta - alpha > 1;
    const bool inCheck = p.inCheck();
    TTData te{};
    bool hit = tt.probe(p.key, te);
    if (hit) te.score = scoreFromTT(te.score, ply);
    if (hit && !pvNode &&
        (te.bound == BOUND_EXACT || (te.bound == BOUND_LOWER && te.score >= beta) ||
         (te.bound == BOUND_UPPER && te.score <= alpha)))
        return te.score;

    int best = -INF, eval = NO_EVAL;
    const int origAlpha = alpha;
    if (!inCheck) {
        eval = hit ? te.eval : evaluate(p);
        best = eval;
        if (hit && (te.bound == BOUND_EXACT || (te.bound == BOUND_LOWER && te.score > eval) ||
                    (te.bound == BOUND_UPPER && te.score < eval)))
            best = te.score;
        if (best >= beta) return best;
        if (best > alpha) alpha = best;
    }

    MoveList ml;
    p.generate(ml, !inCheck);
    scoreMoves(t, p, ml, hit ? te.move : 0, ply, 0, true);
    int legal = 0;
    Move bestMove = 0;
    for (int i = 0; i < ml.count; i++) {
        Move m = pickNext(ml, i);
        if (!inCheck && best > -MATE_BOUND) {
            if (isCap(m) && !isPromo(m)) {
                int victim = mFlag(m) == EP_CAPTURE ? PAWN : ptype(p.board[mTo(m)]);
                if (eval + SeeVal[victim] + 200 <= alpha) continue;  // delta pruning
            }
            if (!see(p, m, 0)) continue;
        }
        if (!p.make(m)) continue;
        legal++;
        int s = -qsearch(t, -beta, -alpha, ply + 1);
        p.unmake(m);
        if (stopFlag.load(std::memory_order_relaxed)) return 0;
        if (s > best) {
            best = s;
            if (s > alpha) {
                alpha = s;
                bestMove = m;
                if (s >= beta) break;
            }
        }
    }
    if (inCheck && !legal) return -MATE + ply;
    int bound = best >= beta ? BOUND_LOWER : (best > origAlpha ? BOUND_EXACT : BOUND_UPPER);
    tt.store(p.key, bestMove, scoreToTT(best, ply), eval == NO_EVAL ? 0 : eval, 0, bound);
    return best;
}

int search(Thread& t, int alpha, int beta, int depth, int ply, bool cutNode, bool nullOk) {
    Position& p = t.pos;
    const bool pvNode = beta - alpha > 1, root = ply == 0;
    t.pvLen[ply] = ply;

    const bool inCheck = p.inCheck();
    if (inCheck && depth < MAXPLY / 2) depth++;  
    if (depth <= 0) return qsearch(t, alpha, beta, ply);

    t.addNode();
    checkLimits(t);
    if (stopFlag.load(std::memory_order_relaxed)) return 0;
    if (ply > t.seldepth) t.seldepth = ply;

    if (!root) {
        if (p.isDraw()) return 0;
        if (ply >= MAXPLY - 1) return inCheck ? 0 : evaluate(p);
        alpha = std::max(alpha, -MATE + ply);
        beta = std::min(beta, MATE - ply - 1);
        if (alpha >= beta) return alpha;
    }

    TTData te{};
    bool hit = tt.probe(p.key, te);
    Move ttMove = hit ? te.move : 0;
    if (hit) te.score = scoreFromTT(te.score, ply);
    if (hit && !pvNode && te.depth >= depth &&
        (te.bound == BOUND_EXACT || (te.bound == BOUND_LOWER && te.score >= beta) ||
         (te.bound == BOUND_UPPER && te.score <= alpha)))
        return te.score;

    StackEntry* ss = t.ss;
    int eval;
    if (inCheck) {
        eval = ss[ply].eval = NO_EVAL;
    } else {
        eval = ss[ply].eval = hit ? te.eval : evaluate(p);
        if (hit && (te.bound == BOUND_EXACT || (te.bound == BOUND_LOWER && te.score > eval) ||
                    (te.bound == BOUND_UPPER && te.score < eval)))
            eval = te.score;
    }
    bool improving = false;
    if (!inCheck) {
        int prev = ply >= 2 ? ss[ply - 2].eval : NO_EVAL;
        if (prev == NO_EVAL && ply >= 4) prev = ss[ply - 4].eval;
        improving = prev == NO_EVAL || ss[ply].eval > prev;
    }
    ss[ply + 1].killers[0] = ss[ply + 1].killers[1] = 0;

    if (!pvNode && !inCheck) {
        if (depth <= 8 && eval - 80 * (depth - improving) >= beta && eval < MATE_BOUND) return eval;
        if (depth <= 3 && eval + 250 + 200 * depth < alpha) {
            int q = qsearch(t, alpha, alpha + 1, ply);
            if (q <= alpha) return q;
        }
        if (nullOk && depth >= 3 && eval >= beta && ss[ply].eval >= beta && p.nonPawn(p.side) &&
            (ply == 0 || ss[ply - 1].move != NULL_MOVE)) {
            int R = 3 + depth / 3 + std::min((eval - beta) / 200, 3);
            ss[ply].move = NULL_MOVE;
            ss[ply].piece = 0;
            p.makeNull();
            int s = -search(t, -beta, -beta + 1, depth - R, ply + 1, !cutNode, false);
            p.unmakeNull();
            if (stopFlag.load(std::memory_order_relaxed)) return 0;
            if (s >= beta) return s >= MATE_BOUND ? beta : s;
        }
    }
    if (depth >= 4 && !ttMove && (pvNode || cutNode)) depth--;

    Move counterMove = 0;
    if (ply > 0 && ss[ply - 1].move) counterMove = t.counter[ss[ply - 1].piece][mTo(ss[ply - 1].move)];

    MoveList ml;
    p.generate(ml, false);
    scoreMoves(t, p, ml, ttMove, ply, counterMove, false);

    const int origAlpha = alpha;
    int best = -INF, legal = 0, quietCount = 0;
    Move bestMove = 0;
    Move quiets[256];
    bool skipQuiets = false;
    const int lmpLimit = (3 + depth * depth) / (2 - improving);

    for (int i = 0; i < ml.count; i++) {
        Move m = pickNext(ml, i);
        const bool quiet = !isCap(m) && !isPromo(m);
        if (quiet && skipQuiets) continue;

        if (!root && best > -MATE_BOUND && p.nonPawn(p.side)) {
            if (quiet) {
                if (depth <= 8 && quietCount >= lmpLimit) { skipQuiets = true; continue; }
                if (depth <= 8 && !inCheck && eval + 100 + 90 * depth <= alpha) { skipQuiets = true; continue; }
                if (depth <= 8 && !see(p, m, -25 * depth * depth)) continue;
            } else if (depth <= 8 && ml.scores[i] < 20000000 && !see(p, m, -100 * depth)) {
                continue;
            }
        }

        const int piece = p.board[mFrom(m)];
        if (!p.make(m)) continue;
        legal++;
        ss[ply].move = m;
        ss[ply].piece = piece;
        if (quiet) quiets[quietCount++] = m;

        const bool givesCheck = p.inCheck();
        const int newDepth = depth - 1;
        int s;
        bool doFull;
        if (depth >= 3 && legal > 1 + (pvNode ? 1 : 0) && (quiet || ml.scores[i] < 0)) {
            int R = Lmr[std::min(depth, 63)][std::min(legal, 63)];
            R += !pvNode;
            R += !improving;
            R += cutNode;
            R -= givesCheck;
            if (m == ss[ply].killers[0] || m == ss[ply].killers[1] || m == counterMove) R--;
            if (quiet) R -= t.history[p.side ^ 1][mFrom(m)][mTo(m)] / 8192;
            R = std::clamp(R, 0, newDepth - 1);
            s = -search(t, -alpha - 1, -alpha, newDepth - R, ply + 1, true, true);
            doFull = s > alpha && R > 0;
        } else {
            doFull = !pvNode || legal > 1;
        }
        if (doFull) s = -search(t, -alpha - 1, -alpha, newDepth, ply + 1, !cutNode, true);
        if (pvNode && (legal == 1 || s > alpha)) s = -search(t, -beta, -alpha, newDepth, ply + 1, false, true);
        p.unmake(m);
        if (stopFlag.load(std::memory_order_relaxed)) return 0;

        if (s > best) {
            best = s;
            if (s > alpha) {
                alpha = s;
                bestMove = m;
                if (pvNode) {
                    t.pv[ply][ply] = m;
                    for (int j = ply + 1; j < t.pvLen[ply + 1]; j++) t.pv[ply][j] = t.pv[ply + 1][j];
                    t.pvLen[ply] = std::max(t.pvLen[ply + 1], ply + 1);
                }
                if (s >= beta) {
                    if (quiet) {
                        int bonus = std::min(300 * depth - 250, 1500);
                        updateHistory(t.history[p.side][mFrom(m)][mTo(m)], bonus);
                        for (int j = 0; j < quietCount - 1; j++)
                            updateHistory(t.history[p.side][mFrom(quiets[j])][mTo(quiets[j])], -bonus);
                        if (ss[ply].killers[0] != m) { ss[ply].killers[1] = ss[ply].killers[0]; ss[ply].killers[0] = m; }
                        if (ply > 0 && ss[ply - 1].move) t.counter[ss[ply - 1].piece][mTo(ss[ply - 1].move)] = m;
                    }
                    break;
                }
            }
        }
    }

    if (!legal) return inCheck ? -MATE + ply : 0;

    int bound = best >= beta ? BOUND_LOWER : (best > origAlpha ? BOUND_EXACT : BOUND_UPPER);
    tt.store(p.key, bestMove, scoreToTT(best, ply), ss[ply].eval == NO_EVAL ? 0 : ss[ply].eval, depth, bound);
    return best;
}

std::string scoreStr(int s) {
    if (s >= MATE_BOUND) return "mate " + std::to_string((MATE - s + 1) / 2);
    if (s <= -MATE_BOUND) return "mate -" + std::to_string((MATE + s) / 2);
    return "cp " + std::to_string(s);
}

void iterativeDeepening(Thread& t) {
    int prevScore = 0, stability = 0;
    Move prevBest = 0;
    for (int depth = 1 + (t.id % 2); depth <= limits.depth; depth++) {
        t.seldepth = 0;
        int alpha = -INF, beta = INF, delta = 15, s;
        if (depth >= 5) { alpha = std::max(prevScore - delta, -INF); beta = std::min(prevScore + delta, INF); }
        while (true) {
            s = search(t, alpha, beta, depth, 0, false, false);
            if (stopFlag.load(std::memory_order_relaxed)) break;
            if (s <= alpha) { beta = (alpha + beta) / 2; alpha = std::max(s - delta, -INF); }
            else if (s >= beta) { beta = std::min(s + delta, INF); }
            else break;
            delta += delta;
        }
        if (stopFlag.load(std::memory_order_relaxed) && depth > 1) break;
        if (t.pvLen[0] > 0 && t.pv[0][0]) {
            t.bestMove = t.pv[0][0];
            t.bestScore = s;
        }
        t.completedDepth = depth;
        prevScore = s;

        if (t.id == 0) {
            long long ms = elapsedMs();
            U64 n = totalNodes();
            std::ostringstream out;
            out << "info depth " << depth << " seldepth " << t.seldepth << " score " << scoreStr(s)
                << " nodes " << n << " nps " << (ms > 0 ? n * 1000 / ms : n) << " hashfull " << tt.hashfull()
                << " time " << ms << " pv";
            for (int j = 0; j < t.pvLen[0]; j++) out << ' ' << moveStr(t.pv[0][j]);
            std::cout << out.str() << std::endl;

            stability = t.bestMove == prevBest ? std::min(stability + 1, 4) : 0;
            prevBest = t.bestMove;
            if (limits.timed) {
                static const double scale[5] = {2.2, 1.4, 1.0, 0.8, 0.7};
                if (ms >= limits.softMs * scale[stability]) break;
            }
            // a proven mate will not change: stop instead of re-searching it
            if (!limits.infinite && std::abs(s) >= MATE_BOUND && depth >= 2 * (MATE - std::abs(s)) + 6) break;
        }
        if (stopFlag.load(std::memory_order_relaxed)) break;
    }
}

Position rootPos;

std::vector<Move> legalMoves(Position& p) {
    MoveList ml;
    p.generate(ml, false);
    std::vector<Move> out;
    for (int i = 0; i < ml.count; i++)
        if (p.make(ml.moves[i])) { p.unmake(ml.moves[i]); out.push_back(ml.moves[i]); }
    return out;
}

void ensureThreads() {
    while ((int)threads.size() < numThreads) {
        threads.push_back(std::make_unique<Thread>());
        threads.back()->id = int(threads.size()) - 1;
        threads.back()->clearHeuristics();
    }
    while ((int)threads.size() > numThreads) threads.pop_back();
}

Move startSearch(bool printBest) {
    stopFlag = false;
    tt.age++;
    ensureThreads();
    for (auto& t : threads) {
        memcpy(&t->pos, &rootPos, sizeof(Position));
        t->nodes = 0;
        t->bestMove = 0;
        t->completedDepth = 0;
        memset(t->stackBuf, 0, sizeof(t->stackBuf));
    }
    std::vector<Move> legal = legalMoves(rootPos);
    Move best = legal.empty() ? 0 : legal[0];
    if (!legal.empty()) {
        std::vector<std::thread> helpers;
        for (size_t i = 1; i < threads.size(); i++) helpers.emplace_back(iterativeDeepening, std::ref(*threads[i]));
        iterativeDeepening(*threads[0]);
        while (limits.infinite && !stopFlag) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        stopFlag = true;
        for (auto& h : helpers) h.join();
        if (threads[0]->bestMove) best = threads[0]->bestMove;
    }
    if (printBest) std::cout << "bestmove " << moveStr(best) << std::endl;
    return best;
}

U64 perft(Position& p, int depth) {
    if (depth == 0) return 1;
    MoveList ml;
    p.generate(ml, false);
    U64 n = 0;
    for (int i = 0; i < ml.count; i++) {
        if (!p.make(ml.moves[i])) continue;
        n += perft(p, depth - 1);
        p.unmake(ml.moves[i]);
    }
    return n;
}

const char* START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

Move parseMove(Position& p, const std::string& s) {
    for (Move m : legalMoves(p))
        if (moveStr(m) == s) return m;
    return 0;
}

void printBoard(const Position& p) {
    const char* names = "PNBRQKpnbrqk";
    for (int r = 7; r >= 0; r--) {
        std::cout << r + 1 << ' ';
        for (int f = 0; f < 8; f++) {
            int pc = p.board[r * 8 + f];
            std::cout << (pc == NO_PIECE ? '.' : names[pc]) << ' ';
        }
        std::cout << '\n';
    }
    std::cout << "  a b c d e f g h\n";
}

void bench(int depth) {
    const char* fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
        "2r3k1/pp3ppp/2n1b3/3p4/3P4/2NB1N2/PP3PPP/2R3K1 w - - 0 1",
    };
    U64 total = 0;
    auto t0 = Clock::now();
    int saved = numThreads;
    numThreads = 1;
    for (const char* f : fens) {
        rootPos.setFen(f);
        tt.clear();
        for (auto& t : threads) t->clearHeuristics();
        limits = Limits{};
        limits.depth = depth;
        startTime = Clock::now();
        startSearch(true);
        total += totalNodes();
    }
    numThreads = saved;
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
    std::cout << "bench: " << total << " nodes " << (ms ? total * 1000 / ms : total) << " nps " << ms << " ms\n";
    rootPos.setFen(START_FEN);
}

std::thread searchThread;

void waitSearch() {
    if (searchThread.joinable()) searchThread.join();
}

void handleGo(std::istringstream& is) {
    waitSearch();
    limits = Limits{};
    long long wtime = -1, btime = -1, winc = 0, binc = 0, movetime = -1;
    int movestogo = 0;
    std::string tok;
    while (is >> tok) {
        if (tok == "wtime") is >> wtime;
        else if (tok == "btime") is >> btime;
        else if (tok == "winc") is >> winc;
        else if (tok == "binc") is >> binc;
        else if (tok == "movestogo") is >> movestogo;
        else if (tok == "movetime") is >> movetime;
        else if (tok == "depth") is >> limits.depth;
        else if (tok == "nodes") is >> limits.nodes;
        else if (tok == "infinite") limits.infinite = true;
    }
    limits.depth = std::clamp(limits.depth, 1, MAXPLY - 1);
    startTime = Clock::now();
    long long myTime = rootPos.side == WHITE ? wtime : btime;
    long long myInc = rootPos.side == WHITE ? winc : binc;
    if (movetime > 0) {
        limits.timed = true;
        limits.softMs = limits.hardMs = std::max(1LL, movetime - moveOverhead);
    } else if (myTime >= 0) {
        limits.timed = true;
        long long avail = std::max(1LL, myTime - moveOverhead);
        int mtg = movestogo > 0 ? std::min(movestogo, 40) : 30;
        long long soft = avail / mtg + myInc * 3 / 4;
        long long hard = std::min(avail * 2 / 5, soft * 4);
        limits.softMs = std::max(1LL, std::min(soft, hard));
        limits.hardMs = std::max(1LL, hard);
    }
    searchThread = std::thread([] { startSearch(true); });
}

void handlePosition(std::istringstream& is) {
    std::string tok, fen;
    is >> tok;
    if (tok == "startpos") {
        fen = START_FEN;
        is >> tok;
    } else if (tok == "fen") {
        while (is >> tok && tok != "moves") fen += tok + " ";
    } else {
        return;
    }
    if (!rootPos.setFen(fen)) { rootPos.setFen(START_FEN); return; }
    if (tok == "moves") {
        while (is >> tok) {
            Move m = parseMove(rootPos, tok);
            if (!m) break;
            rootPos.make(m);
            if (rootPos.gply >= HIST_SIZE - MAXPLY - 8) {  // very long game: keep the last positions only
                int keep = 200;
                memmove(rootPos.keys, rootPos.keys + rootPos.gply - keep, sizeof(U64) * (keep + 1));
                memmove(rootPos.hist, rootPos.hist + rootPos.gply - keep, sizeof(Undo) * keep);
                rootPos.gply = keep;
            }
        }
    }
}

void uciLoop() {
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream is(line);
        std::string cmd;
        is >> cmd;
        if (cmd == "uci") {
            std::cout << "id name EasyEngine 2.0\n"
                      << "id author Your Team Name\n"
                      << "option name Hash type spin default 64 min 1 max 4096\n"
                      << "option name Threads type spin default 1 min 1 max 256\n"
                      << "option name Move Overhead type spin default 30 min 0 max 5000\n"
                      << "uciok" << std::endl;
        } else if (cmd == "isready") {
            std::cout << "readyok" << std::endl;
        } else if (cmd == "setoption") {
            std::string tok, name, value;
            bool inValue = false;
            while (is >> tok) {
                if (tok == "name") continue;
                if (tok == "value") { inValue = true; continue; }
                (inValue ? value : name) += (inValue ? value.empty() : name.empty()) ? tok : " " + tok;
            }
            waitSearch();
            if (name == "Hash") { tt.resize(std::clamp(std::stoi(value), 1, 4096)); tt.clear(); }
            else if (name == "Threads") { numThreads = std::clamp(std::stoi(value), 1, 256); ensureThreads(); }
            else if (name == "Move Overhead") moveOverhead = std::clamp(std::stoi(value), 0, 5000);
        } else if (cmd == "ucinewgame") {
            waitSearch();
            tt.clear();
            for (auto& t : threads) t->clearHeuristics();
            rootPos.setFen(START_FEN);
        } else if (cmd == "position") {
            waitSearch();
            handlePosition(is);
        } else if (cmd == "go") {
            handleGo(is);
        } else if (cmd == "stop") {
            stopFlag = true;
            waitSearch();
        } else if (cmd == "ponderhit") {
            // pondering is not used
        } else if (cmd == "quit") {
            stopFlag = true;
            waitSearch();
            break;
        } else if (cmd == "d") {
            waitSearch();
            printBoard(rootPos);
            std::cout << "eval " << evaluate(rootPos) << " (side to move)\n";
        } else if (cmd == "perft") {
            waitSearch();
            int d = 1;
            is >> d;
            auto t0 = Clock::now();
            U64 n = perft(rootPos, d);
            long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
            std::cout << "perft " << d << ": " << n << " (" << ms << " ms)" << std::endl;
        } else if (cmd == "bench") {
            waitSearch();
            int d = 13;
            is >> d;
            bench(d);
        }
    }
    waitSearch();
}

void playLoop(double seconds) {
    rootPos.setFen(START_FEN);
    while (true) {
        printBoard(rootPos);
        auto moves = legalMoves(rootPos);
        if (moves.empty()) { std::cout << (rootPos.inCheck() ? "Checkmate!\n" : "Stalemate!\n"); return; }
        if (rootPos.isDraw()) { std::cout << "Draw.\n"; return; }
        if (rootPos.side == WHITE) {
            std::cout << "Your move (e.g. e2e4, q to quit): " << std::flush;
            std::string s;
            if (!(std::cin >> s) || s == "q") return;
            Move m = parseMove(rootPos, s);
            if (!m) { std::cout << "Illegal move, try again.\n"; continue; }
            rootPos.make(m);
        } else {
            limits = Limits{};
            limits.timed = true;
            limits.softMs = limits.hardMs = (long long)(seconds * 1000);
            startTime = Clock::now();
            Move m = startSearch(false);
            std::cout << "Engine plays " << moveStr(m) << "\n";
            rootPos.make(m);
        }
    }
}

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    initAttacks();
    initZobrist();
    initEval();
    for (int d = 1; d < 64; d++)
        for (int m = 1; m < 64; m++)
            Lmr[d][m] = int(0.75 + std::log(d) * std::log(m) / 2.25);
    tt.resize(64);
    tt.clear();
    ensureThreads();
    rootPos.setFen(START_FEN);

    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "perft") {
        int d = argc > 2 ? std::atoi(argv[2]) : 5;
        std::string fen;
        for (int i = 3; i < argc; i++) fen += std::string(argv[i]) + " ";
        if (!fen.empty()) rootPos.setFen(fen);
        auto t0 = Clock::now();
        U64 n = perft(rootPos, d);
        long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
        std::cout << n << "  (" << ms << " ms)\n";
    } else if (mode == "bench") {
        bench(argc > 2 ? std::atoi(argv[2]) : 13);
    } else if (mode == "play") {
        playLoop(argc > 2 ? std::atof(argv[2]) : 3.0);
    } else {
        uciLoop();
    }
    return 0;
}
