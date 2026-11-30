#include "ArcadeDisplay.h"
#include "PromotionText.h"
#include <U8x8lib.h>
#include <algorithm>
#include <bitset>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace principal {
namespace arcade {
using namespace chessboard;

void Frame::dot(int x, int y) {
  if (x >= 0 && x < 128 && y >= 0 && y < 64) pages[y / 8][x] |= uint8_t(1u << (y % 8));
}

void Frame::text(const char* value, int x, int y, int scale, bool marquee) {
  static u8x8_t font{};
  u8x8_SetFont(&font, u8x8_font_chroma48medium8_r);
  for (; *value && x < 128; ++value, x += 8 * scale) {
    if (x + 8 * scale <= 0) continue;
    uint8_t glyph[8];
    u8x8_get_glyph_data(&font, *value, glyph, 0);
    for (int col = 0; col < 8; ++col)
      for (int row = 0; row < 8; ++row)
        if (glyph[col] & (1 << row))
          for (int dx = 0; dx < scale; ++dx)
            for (int dy = 0; dy < scale; ++dy)
              dot(x + scale * col + dx, y + (scale + (marquee ? 1 : 0)) * row + dy);
  }
}

void Frame::center(const char* value, int y, int scale) {
  text(value, (128 - int(std::strlen(value)) * 8 * scale) / 2, y, scale);
}

namespace {
// 12 x 12 silhouettes. The notches remain legible on the two-colour panel.
using Glyph = uint16_t[12];
constexpr Glyph pawn   = {0x060,0x0f0,0x0f0,0x060,0x1f8,0x0f0,0x060,0x0f0,0x1f8,0x3fc,0,0x7fe};
constexpr Glyph knight = {0x110,0x3b0,0x7f8,0xed8,0xffc,0xc7c,0x0f8,0x1f8,0x3f8,0x3fc,0,0x7fe};
constexpr Glyph bishop = {0x060,0x0f0,0x1e8,0x3dc,0x3bc,0x1f8,0x0f0,0x1f8,0x0f0,0x3fc,0,0x7fe};
constexpr Glyph tower  = {0x492,0x7fe,0x7fe,0x3fc,0x1f8,0x198,0x198,0x1f8,0x3fc,0x3fc,0,0x7fe};
constexpr Glyph queen  = {0x462,0xe67,0x666,0x7fe,0x3fc,0x1f8,0x1f8,0x0f0,0x1f8,0x3fc,0,0x7fe};
constexpr Glyph king   = {0x060,0x1f8,0x060,0x3fc,0x7fe,0x666,0x3fc,0x1f8,0x0f0,0x3fc,0,0x7fe};

const uint16_t* silhouette(Piece piece) {
  static const uint16_t* const shapes[] = {pawn, knight, bishop, tower, queen, king};
  return piece == Piece::Empty ? pawn : shapes[(unsigned(piece) - 1) % 6];
}

void sprite(Frame& panel, int x, int y, const uint16_t* shape, int scale = 2) {
  for (int row = 0; row < 12; ++row)
    for (int col = 0; col < 12; ++col)
      if (shape[row] & (1 << (11 - col)))
        for (int dy = 0; dy < scale; ++dy)
          for (int dx = 0; dx < scale; ++dx) panel.dot(x + col*scale + dx, y + row*scale + dy);
}

void header(Frame& f, const char* title) {
  f.center(title, 0);
  for (unsigned x = 0; x < 128; ++x) f.pages[0][x] ^= 0xff;
  for (int x = 4; x < 124; ++x) f.dot(x, 10);
}

// The open strip between the header and footer spans both physical displays.
struct Stage {
  Frame& left;
  Frame& right;
  void pixel(int x, int y) {
    if (y < 0 || y > 48) return;
    if (x < 128) left.dot(x, y); else right.dot(x - 128, y);
  }
  void piece(int x, int y, const uint16_t* shape) {
    sprite(left, x, y, shape);
    sprite(right, x - 128, y, shape);
  }
  void burst(int x, int y, unsigned t) {
    constexpr int rays[][2] = {{-3,0},{-2,-2},{0,-3},{2,-2},{3,0},{2,2},{0,3},{-2,2}};
    if (t >= 440) return;
    for (const auto& ray : rays) {
      const int r = 1 + int(t) / 35;
      pixel(x + ray[0]*r, y + ray[1]*r);
      pixel(x + ray[0]*(r+1), y + ray[1]*(r+1));
    }
  }
};

int slide(unsigned age, unsigned begin, unsigned duration, int from, int to) {
  if (age <= begin) return from;
  const int t = int(std::min(age - begin, duration));
  return from + (to-from)*t/int(duration);
}

std::string coordinate(Square sq) {
  return sq < 64 ? std::string{char('A' + sq % 8), board::squareRank(sq)} : std::string{};
}

std::string route(const Move& move) {
  return move.from < 64 ? coordinate(move.from) + ">" + coordinate(move.to) : std::string{};
}

// A pulse searches across the bezel for the checked king. In mate the two
// gates close around it, then the winner's crown rises on the opposite panel.
void threat(Frame& left, Frame& right, const BoardApp& app, unsigned age, bool mate) {
  const auto& game = app.game();
  const bool whiteKing = game.position().sideToMove() == Color::White;
  const auto royal = whiteKing ? Piece::WhiteKing : Piece::BlackKing;
  Square square = 0;
  while (square < 64 && game.position().pieceAt(square) != royal) ++square;
  Stage stage{left, right};
  header(left, mate ? "XEQUE-MATE" : "XEQUE");
  header(right, whiteKing ? "REI BRANCO" : "REI PRETO");
  stage.piece(180, 23, king);
  right.center(coordinate(square).c_str(), 49, 2);
  if (mate) {
    const int west = slide(age, 80, 850, 8, 169);
    const int east = slide(age, 80, 850, 246, 215);
    for (int y = 14; y < 48; ++y) {
      const int tooth = (y / 4) % 2 ? 3 : 0;
      for (int w = 0; w < 3; ++w) {
        stage.pixel(west + tooth - w, y);
        stage.pixel(east - tooth + w, y);
      }
    }
    for (int x = west; x <= east; x += 6) {
      stage.pixel(x, 14);
      stage.pixel(x, 47);
    }
    if (age >= crownMs) {
      stage.burst(166, 31, age - crownMs);
      stage.piece(49, slide(age, crownMs, 460, 37, 18), queen);
    }
    left.center(whiteKing ? "PRETAS VENCEM" : "BRANCAS VENCEM", 54);
  } else {
    // A narrow ripple travels the entire width without flashing the panel.
    const int head = slide(age % 1050, 0, 820, 18, 178);
    for (int x = 15; x < head; ++x) {
      const int wave = 5 - std::abs((x + int(age / 22)) % 20 - 10);
      if (x > head - 60 || x % 5 == 0) stage.pixel(x, 31 + wave);
    }
    for (int n = -7; n <= 7; ++n) stage.pixel(head - std::abs(n), 31+n);
    const int gap = slide(age, 0, 700, 12, 0);
    for (int i=0; i<7; ++i) {
      for (int side : {-1,1}) {
        const int x = 192 + side * (17 + gap);
        stage.pixel(x, 17+i); stage.pixel(x, 45-i);
        stage.pixel(x-side*i, 17); stage.pixel(x-side*i, 45);
      }
    }
    left.center("PROTEJA O REI", 54);
  }
}

void replay(Frame& left, Frame& right, const BoardApp& app, unsigned age) {
  const Move move = app.lastMove();
  const auto moved = app.game().position().pieceAt(move.to);
  const bool castle = isCastling(moved, move);
  const bool promo = move.promotion != Promotion::None;
  const bool ep = app.lastEnPassant();
  const bool capture = app.lastVictim() != Piece::Empty;
  const auto* shape = silhouette(moved);
  Stage stage{left,right};
  // The horizon stays fixed while sleepers and lights pass at two depths.
  for (int x = 0; x < 256; ++x) {
    if ((x + age/18) % 22 < 8) stage.pixel(x, 46);
    if ((x + age/46) % 37 < 2) stage.pixel(x, 8 + ((x + int(age/46))/37 % 3)*3);
  }
  const int portal = castle && move.to % 8 == 2 ? 48 : 200;
  const int opening = slide(age, 0, 650, 4, 17);
  for (int y = 3; y < 44; ++y) {
    const int curve = std::abs(23-y) / 3;
    if ((y + age/55) % 12 < 8) {
      stage.pixel(portal-opening+curve, y);
      stage.pixel(portal+opening-curve, y);
    }
  }
  if (castle) {
    // The king crosses the rook, which slides back to the king's inside.
    const bool longSide = move.to % 8 == 2;
    auto lane = [longSide](int x) { return longSide ? 232-x : x; };
    const int x = slide(age, 100, 740, 24, 184);
    const int jump = std::max(0, 16 - std::abs(x - 118) / 4);
    stage.piece(lane(x), 24 - jump/2, king);
    stage.piece(lane(slide(age, rookMs, 420, 216, 144)), 24, tower);
  } else if (promo) {
    const int x = slide(age, 60, 760, 20, 180);
    const int gate = 145;
    for (int y = 14; y < 46; ++y) {
      if ((y + age/35) % 9 < 5) { stage.pixel(gate, y); stage.pixel(gate+3, y); }
    }
    stage.piece(x, 23, x + 12 < gate ? pawn : shape);
    if (capture) {
      if (age < promotionHitMs) stage.piece(205, 23, silhouette(app.lastVictim()));
      else stage.burst(212, 30, age - promotionHitMs);
    }
    if (age >= portalMs) stage.burst(gate, 30, age - portalMs);
  } else {
    const int x = slide(age, 70, 820, 16, 186);
    const int jump = std::max(0, 18 - std::abs(112 - x) / 4);
    stage.piece(x, 23 - jump/2, shape);
    for (int i = 1; i < 5 && x > 24 && x < 184; ++i)
      stage.pixel(x - 4*i, 30 + (i*5)%9);
    if (capture) {
      const int victim = ep ? 111 : 174;
      if (x + 12 < victim) stage.piece(victim, 24, silhouette(app.lastVictim()));
      else stage.burst(victim + 12, 32, (x + 12 - victim)*6 + (age > 890 ? age - 890 : 0));
    }
  }
  const char* event = castle ? (move.to % 8 == 2 ? "ROQUE LONGO" : "ROQUE CURTO") :
                      ep ? "EN PASSANT" : promo ? "PROMOCAO" : capture ? "CAPTURA" : "";
  if (*event) left.text(event, 3, 0);
  left.center(coordinate(move.from).c_str(), 49, 2);
  right.center(coordinate(move.to).c_str(), 49, 2);
}

Square firstIndex(Occupancy mask) {
  for (Square i = 0; i < 64; ++i)
    if (mask & (Occupancy{1} << i)) return i;
  return kInvalidSquare;
}

std::string firstSquare(Occupancy mask) { return coordinate(firstIndex(mask)); }

void boardMap(Frame& f, Occupancy occupied, Occupancy focus, unsigned now) {
  for (unsigned i = 0; i < 64; ++i) {
    const int x = 4 + int(i % 8)*6, y = 13 + (7-int(i / 8))*6;
    const Occupancy bit = Occupancy{1} << i;
    f.dot(x+2, y+2);
    if (occupied & bit)
      for (int dx=1; dx<=3; ++dx) for (int dy=1; dy<=3; ++dy) f.dot(x+dx,y+dy);
    if ((focus & bit) && now % 600 < 430) {
      for (int n=0; n<5; ++n) { f.dot(x+n,y); f.dot(x+n,y+4); f.dot(x,y+n); f.dot(x+4,y+n); }
    }
  }
}

// The shadow stays on the square; the chevron follows the hand direction.
void gesture(Frame& f, Piece piece, bool lower, unsigned now) {
  const int t = int(now % 1400);
  const int travel = slide(t, 180, 620, 0, 17);
  const int height = lower ? 17 - travel : travel;
  sprite(f, 46, 22 - height, silhouette(piece), 2);
  for (int x = 35; x < 83; ++x) {
    const int edge = std::abs(x - 59) / 8;
    f.dot(x, 46 - edge);
    f.dot(x, 48 + edge);
    if (std::abs(x-59) < 12-height/2) f.dot(x, 46);
  }
  const int tip = lower ? 37 : 9;
  for (int i = 0; i < 16; ++i) f.dot(92, tip + (lower ? -i : i));
  for (int i = 0; i < 7; ++i) {
    f.dot(92-i, tip + (lower ? -i : i));
    f.dot(92+i, tip + (lower ? -i : i));
  }
}


void border(Frame& panel, unsigned phase) {
  for (int x = 0; x < 128; ++x)
    if ((x + phase) % 14 < 3) { panel.dot(x, 13); panel.dot(127-x, 46); }
}
} // namespace

void render(Frame& left, Frame& right, const BoardApp& app, std::uint32_t now) {
  left = {};
  right = {};
  const auto& game = app.game();
  const auto& record = app.record();
  const auto* lesson = app.tutorial();
  const auto ply = record.plyCount();
  const auto age = now - app.lastMoveAt();
  const bool finished = record.finished();
  if (app.fault() != RecordStatus::Ok || (!app.readingAvailable() && !finished)) {
    left.center(app.fault() != RecordStatus::Ok ? "REGISTRO" : "SENSORES", 24, 2);
    right.center("Consulte o PC", 24);
    return;
  }
  const auto expected = game.position().occupancy();
  const auto observed = app.sensorOccupancy();
  if (game.state() == GameState::AwaitingPosition) {
    const auto reason = app.issue();
    const bool restore = reason != ConfirmationStatus::NoMove;
    const auto extra = observed & ~expected;
    const auto missing = expected & ~observed;
    const Square focus = firstIndex(extra ? extra : missing);
    if (focus < 64) {
      gesture(left, game.position().pieceAt(focus), !extra, now);
      left.center(extra ? "RETIRE" : "COLOQUE", 55);
      right.text(coordinate(focus).c_str(), 69, 25, 2);
    } else {
      left.center("AGUARDE", 22, 2);
    }
    header(right, restore ? "REPONHA A MESA" : lesson ? lesson->title : "MONTAGEM");
    boardMap(right, observed, extra | missing, now);
    char count[16];
    std::snprintf(count, sizeof(count), "%u/%u", unsigned(std::bitset<64>(observed & expected).count()),
                  unsigned(std::bitset<64>(expected).count()));
    right.text(count, 61, 52);
    return;
  }
  if (game.state() == GameState::AwaitingCapture && !(observed & ~expected)) {
    const auto targets = game.captureTargets();
    const auto raised = targets & ~observed;
    const auto source = firstIndex(expected & ~observed & ~targets);
    const auto piece = source < 64 ? game.position().pieceAt(source) : Piece::Empty;
    if (app.issue() == ConfirmationStatus::Ready) {
      sprite(left, 50, 18, silhouette(piece));
      left.center("CONFIRMANDO", 54);
      boardMap(right, observed, 0, now);
      return;
    }
    gesture(left, piece, raised != 0, now);
    left.center(raised ? "RECOLOQUE" : "ERGA NO DESTINO", 54);
    const auto options = raised ? raised : targets;
    boardMap(right, observed, options, now);
    const auto others = options & (options - 1);
    auto hint = firstSquare(options);
    if (others) hint += (others & (others - 1)) ? " ..." : " " + firstSquare(others);
    right.text(hint.c_str(), 58, 23, others ? 1 : 2);
    const auto promotion = app.suggestedMove().promotion;
    right.text(promotion != Promotion::None && app.computerMode() ? promotionLabel(promotion).name : "DESTINO", 62, 50);
    return;
  }
  if (game.state() == GameState::AwaitingPromotion) {
    const auto t = now % 1500;
    const int x = slide(t, 100, 950, 4, 95);
    Stage stage{left,right};
    for (int y=6; y<48; ++y) {
      const int arc = std::abs(27-y)/4;
      stage.pixel(65+arc,y);
      if ((y + now/55) % 9 < 4) stage.pixel(70+arc,y);
    }
    const uint16_t* shapes[] = {queen, tower, bishop, knight};
    const auto choice = game.selectedPromotion();
    const auto guided = app.suggestedMove().promotion;
    const unsigned index = choice != Promotion::None ? unsigned(choice)-1 :
                           guided != Promotion::None ? unsigned(guided)-1 : (now/1500)%4;
    stage.piece(x, 19, x < 60 ? pawn : shapes[index]);
    if (t >= 680) stage.burst(68, 29, t-680);
    left.center("PROMOCAO", 54);
    if (app.computerMode() && guided != Promotion::None) {
      right.center("PECA DA MAQUINA", 2);
      sprite(right, 52, 18, shapes[index]);
      right.center(promotionLabel(guided).name, 50);
      return;
    }
    for (unsigned i=0; i<4; ++i) {
      sprite(right, 4+32*i, 19, shapes[i]);
      right.text(promotionText[i+1].key, 11+32*i, 49);
      if ((choice != Promotion::None || guided != Promotion::None) && i==index)
        for (int dx=3;dx<26;++dx) right.dot(32*i+dx,59);
    }
    char prompt[16];
    std::snprintf(prompt, sizeof(prompt), "PRESSIONE %s", promotionLabel(guided).key);
    right.center(choice != Promotion::None ? "AGUARDE O POUSO" : guided != Promotion::None ? prompt : "ESCOLHA A PECA", 2);
    return;
  }
  const auto issue = app.issue();
  if (issue == ConfirmationStatus::UnreliableInput) {
    header(left, "LEITURA");
    left.center("CONFIRA A MESA", 30);
    boardMap(right, observed, expected ^ observed, now);
    right.text("ENTER", 67, 29);
    return;
  }
  if (app.needsCorrection() ||
      issue == ConfirmationStatus::Incomplete || issue == ConfirmationStatus::Settling) {
    const Move& guided = app.suggestedMove();
    const bool hasGuide = guided.from < 64;
    const auto goal = hasGuide ? moveOccupancy(game.position(), expected, guided) : expected;
    const auto extra = observed & ~goal;
    const auto missing = goal & ~observed;
    const bool landCapture = app.machineTurn() && !extra && !missing && issue == ConfirmationStatus::Incomplete;
    const auto focus = landCapture ? guided.to : firstIndex(extra ? extra : missing);
    const auto source = firstIndex(expected & ~observed);
    const auto piece = extra && focus < 64 && game.position().pieceAt(focus) != Piece::Empty
        ? game.position().pieceAt(focus) : source < 64 ? game.position().pieceAt(source) : Piece::Empty;
    gesture(left, piece, !extra, now);
    left.center(issue == ConfirmationStatus::Settling ? "AGUARDE" :
                hasGuide && focus < 64 ? (extra ? "RETIRE" : "COLOQUE") :
                issue == ConfirmationStatus::Incomplete ? "COMPLETE O LANCE" : "AJUSTE A PECA", 55);
    header(right, hasGuide ? "PROXIMA ACAO" : "CASAS ALTERADAS");
    boardMap(right, observed, landCapture ? Occupancy{1} << focus : extra | missing, now);
    if (focus < 64) right.text(coordinate(focus).c_str(), 67, 24, 2);
    const char* hint = guided.promotion != Promotion::None ? promotionLabel(guided.promotion).name :
                       app.machineTurn() ? "NA MESA" : app.confirming() ? "AGUARDE" : "ENTER";
    right.text(hint, 63, 49);
    return;
  }
  if (app.replayActive()) {
    const bool check = game.positionStatus().inCheck;
    const bool mate = game.ending().reason == EndReason::Checkmate;
    const unsigned moveTime = replayMs(check);
    if (age < moveTime) {
      replay(left, right, app, age);
      return;
    }
    if (check && age - moveTime < threatMs(mate)) {
      threat(left, right, app, age - moveTime, mate);
      return;
    }
  }
  if (finished) {
    const bool complete = app.lessonComplete();
    const auto end = game.ending();
    const char* reason = complete ? "LICAO CONCLUIDA" : end.reason == EndReason::Checkmate ? "XEQUE-MATE" :
      end.reason == EndReason::Stalemate ? "AFOGAMENTO" : end.reason == EndReason::InsufficientMaterial ?
      "MATERIAL INSUF." : end.reason == EndReason::Resignation ? "ABANDONO" : "FIM DE PARTIDA";
    header(left, reason);
    sprite(left, 52, 23, queen);
    Stage stage{left,right};
    stage.burst(27, 30, now % 900);
    stage.burst(103, 35, (now + 400) % 900);
    if (!lesson) header(right, app.saved() ? "PGN SALVO" : "PGN PENDENTE");
    const char* result = end.result == GameResult::WhiteWin ? "1-0" : end.result == GameResult::BlackWin ?
                         "0-1" : end.result == GameResult::Draw ? "1/2-1/2" : "*";
    right.center(complete ? coordinate(app.lastMove().to).c_str() : result, 23, 2);
    right.center(lesson ? "2: outra licao" : "Nova mesa no PC", 53);
    return;
  }

  const auto side = game.position().sideToMove();
  const char* color = side == Color::White ? "BRANCAS" : "PRETAS";
  if (const auto* step = app.step()) {
    char progress[16];
    std::snprintf(progress, sizeof(progress), "AULA %u/%u", unsigned(ply + 1), lesson->count);
    header(left, progress);
    boardMap(left, expected, (Occupancy{1} << step->move.from) | (Occupancy{1} << step->move.to), now);
    left.text(color, 58, 20);
    sprite(left, 73, 34, silhouette(game.position().pieceAt(step->move.from)));
    header(right, lesson->title);
    right.center(route(app.suggestedMove()).c_str(), 16, 2);
    right.center(step->cue, 39);
    const auto promotion = step->move.promotion;
    if (promotion != Promotion::None) {
      right.center((std::string("Ao pousar use ") + promotionLabel(promotion).key).c_str(), 54);
    } else right.center(app.confirming() ? "Complete o gesto" : "Enter confirma", 54);
    return;
  }
  if (game.positionStatus().inCheck) header(left, "XEQUE");
  else {
    const int drift = (now / 100) % 16;
    for (int x = -16; x < 144; x += 16) {
      for (int i=0; i<5; ++i) { left.dot(x+drift+i, i+2); left.dot(x+drift+i, 10-i); }
    }
  }
  border(left, now / 85);
  const auto& name = record.playerName(side);
  const std::string player = app.computerMode() && side == Color::Black ? "MAQUINA" :
                             name == "?" ? color : name;
  const int width = int(player.size()) * 16;
  if (width <= 128) {
    const int center = (128 - width) / 2;
    left.text(player.c_str(), slide(age, 0, 280, 128, center), 18, 2, true);
  } else {
    // Keep both ends readable and keep text on screen throughout the scroll.
    const unsigned travel = unsigned(width - 128) * 35;
    const unsigned t = age % (travel + 1600);
    left.text(player.c_str(), slide(t, 800, travel, 0, 128 - width), 18, 2, true);
  }
  if (player != color) left.center(color, 53);
  std::string focus = route(app.suggestedMove());
  const bool guided = !focus.empty();
  if (!guided) {
    const auto removed = expected & ~observed, added = observed & ~expected;
    if (removed && !(removed & (removed - 1)) && !(added & (added - 1))) {
      focus = firstSquare(removed);
      if (added) focus += ">" + firstSquare(added);
    } else focus = observed != expected ? "EM CURSO" : ply ? coordinate(app.lastMove().to) : "JOGUE";
  }
  if (guided || observed != expected || ply)
    header(right, guided ? "LANCE PEDIDO" : observed != expected ? "NA MESA" : "ULTIMO DESTINO");
  else {
    for (int i=0; i<8; ++i) sprite(right, 2+16*i, 2+(i+now/270)%2, pawn, 1);
  }
  right.center(focus.c_str(), 22, focus.size() <= 8 ? 2 : 1);
  const auto promotion = app.suggestedMove().promotion;
  right.center(promotion != Promotion::None ? promotionLabel(promotion).name :
               guided ? "Jogue na mesa" : app.confirming() ? "Complete o gesto" : "Enter confirma", 53);
}

} // namespace arcade
} // namespace principal
