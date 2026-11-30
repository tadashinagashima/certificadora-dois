#include "SerialGame.h"
#include "PromotionText.h"
#include <cctype>

#include <cstdio>

namespace principal {
using namespace chessboard;
namespace {

const char* name(GameState value) {
  switch (value) {
    case GameState::AwaitingCapture: return "AwaitingCapture";
    case GameState::AwaitingPosition: return "AwaitingPosition";
    case GameState::Tracking: return "Tracking";
    case GameState::AwaitingPromotion: return "AwaitingPromotion";
    case GameState::Finished: return "Finished";
  }
  return "Unknown";
}
const char* name(RecordStatus value) {
  switch (value) {
    case RecordStatus::Ok: return "Ok";
    case RecordStatus::Ignored: return "Ignored";
    case RecordStatus::NotStarted: return "NotStarted";
    case RecordStatus::AlreadyFinished: return "AlreadyFinished";
    case RecordStatus::InvalidMetadata: return "InvalidMetadata";
    case RecordStatus::InvalidContext: return "InvalidContext";
    case RecordStatus::InvalidMove: return "InvalidMove";
    case RecordStatus::CapacityExceeded: return "CapacityExceeded";
    case RecordStatus::InvalidResult: return "InvalidResult";
  }
  return "Unknown";
}
const char* name(ConfirmationStatus value) {
  switch (value) {
    case ConfirmationStatus::VerifyCapture: return "VerifyCapture";
    case ConfirmationStatus::Incomplete: return "Incomplete";
    case ConfirmationStatus::Settling: return "Settling";
    case ConfirmationStatus::Ready: return "Ready";
    case ConfirmationStatus::Accepted: return "Accepted";
    case ConfirmationStatus::UnexpectedPromotion: return "UnexpectedPromotion";
    case ConfirmationStatus::NoMove: return "NoMove";
    case ConfirmationStatus::NoLegalMatch: return "NoLegalMatch";
    case ConfirmationStatus::Ambiguous: return "Ambiguous";
    case ConfirmationStatus::PromotionRequired: return "PromotionRequired";
    case ConfirmationStatus::UnreliableInput: return "UnreliableInput";
    case ConfirmationStatus::PositionMismatch: return "PositionMismatch";
    case ConfirmationStatus::ApplyFailed: return "ApplyFailed";
    case ConfirmationStatus::GameFinished: return "GameFinished";
    case ConfirmationStatus::UnexpectedMove: return "UnexpectedMove";
  }
  return "Unknown";
}
const char* name(EndReason value) {
  switch (value) {
    case EndReason::None: return "None";
    case EndReason::Checkmate: return "Checkmate";
    case EndReason::Stalemate: return "Stalemate";
    case EndReason::InsufficientMaterial: return "InsufficientMaterial";
    case EndReason::Resignation: return "Resignation";
    case EndReason::Manual: return "Manual";
  }
  return "Unknown";
}
const char* name(GameResult value) {
  switch (value) {
    case GameResult::Ongoing: return "Ongoing";
    case GameResult::WhiteWin: return "1-0";
    case GameResult::BlackWin: return "0-1";
    case GameResult::Draw: return "1/2-1/2";
    case GameResult::Unfinished: return "*";
  }
  return "Unknown";
}

constexpr Square square(const char (&coord)[3]) {
  return board::squareIndex(coord[0] - 'a', coord[1] - '1');
}

constexpr Tutorial tutorials[] = {
  {"roque", "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "ROQUE", 2, {
    {{square("e1"), square("g1")}, "Torre H1 > F1"},
    {{square("e8"), square("c8")}, "Torre A8 > D8"}}},
  {"promocao", "7k/P7/8/8/8/8/8/4K3 w - - 0 1", "PROMOCAO", 1, {
    {{square("a7"), square("a8"), chessboard::Promotion::Rook}, "Troque por torre"}, {}}},
  {"en-passant", "k7/3p4/8/4P3/8/8/8/4K3 b - - 0 1", "EN PASSANT", 2, {
    {{square("d7"), square("d5")}, "Avance 2 casas"},
    {{square("e5"), square("d6")}, "Retire o de D5"}}}
};

struct Scenario { const char* id; const char* fen; };
// Trusted fixtures, not a public arbitrary-FEN parser (THC accepts a dialect).
const Scenario scenarios[] = {
  {"start", nullptr},
  {"castle_w", "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"},
  {"castle_b", "r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1"},
  {"ep_w", "k7/8/8/3pP3/8/8/8/4K3 w - d6 0 1"},
  {"ep_b", "4k3/8/8/8/3Pp3/8/8/K7 b - d3 0 1"},
  {"promotion_w", "7k/P7/8/8/8/8/8/4K3 w - - 0 1"},
  {"promotion_b", "4k3/8/8/8/8/8/p7/7K b - - 0 1"},
  {"promotion_capture_w", "1r5k/P7/8/8/8/8/8/4K3 w - - 0 1"},
  {"promotion_capture_b", "4k3/8/8/8/8/8/p7/1R5K b - - 0 1"},
  {"ambiguous", "r6k/8/8/8/8/8/8/Rn2K3 w - - 0 1"},
  {"mate", "7k/6Q1/5K2/8/8/8/8/8 b - - 0 1"},
  {"stalemate", "7k/5K2/6Q1/8/8/8/8/8 b - - 0 1"},
  {"insufficient", "7k/8/8/8/8/8/8/K7 w - - 0 1"},
  {"busy", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"}
};

std::string hex(Occupancy value) {
  char text[17];
  std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
  return text;
}
std::uint32_t crc32(const std::string& text) {
  std::uint32_t crc = 0xffffffff;
  for (unsigned char byte : text) {
    crc ^= byte;
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0);
  }
  return ~crc;
}
bool occupancy(const std::string& text, Occupancy& value) {
  if (text.size() != 16) return false;
  value = 0;
  for (char ch : text) {
    unsigned digit;
    if (ch >= '0' && ch <= '9') digit = static_cast<unsigned>(ch - '0');
    else if (ch >= 'a' && ch <= 'f') digit = static_cast<unsigned>(ch - 'a' + 10);
    else if (ch >= 'A' && ch <= 'F') digit = static_cast<unsigned>(ch - 'A' + 10);
    else return false;
    value = (value << 4) | digit;
  }
  return true;
}
}  // namespace

std::string SerialGame::fault(RecordStatus error) {
  return std::string("ERROR RecordFailure ") + name(error) + "\n";
}

std::string SerialGame::start(const std::string& scenario, const Tutorial* lesson, const std::string& startDate) {
  auto* sim = simulation();
  if (!sim && scenario != "start") return "ERROR SimulationOnly\n";
  const char* fen = lesson ? lesson->fen : nullptr;
  if (sim && scenario != "start") {
    for (const auto& item : scenarios) if (scenario == item.id) fen = item.fen;
    if (!fen) return "ERROR Scenario\n";
  }
  if (app_.savePending()) return "ERROR SavePending\n";
  if (!app_.tutorial() && app_.record().plyCount() && !app_.record().finished()) return "ERROR ActiveGame\n";
  ChessAdapter initial;
  if (fen && !initial.loadFen(fen)) return "ERROR Fixture\n";
  if (!app_.start(initial, lesson, startDate)) return fault(app_.fault());
  if (sim) sim->available = false;
  sessionStartedAt_ = now_;
  ++session_;
  return lesson ? std::string("OK tutorial ") + lesson->id + "\n" : "OK new " + scenario + "\n";
}

std::string SerialGame::confirm() {
  auto* sim = simulation();
  if (sim && sim->available) {
    const auto start = now_;
    do { advance(*sim, board::SCAN_INTERVAL_MS); }
    while (!app_.settled(boardMillis()) && now_ - start < board::CONFIRM_WAIT_MS);
  }
  const auto result = app_.confirm(boardMillis());
  if (app_.fault() != RecordStatus::Ok) return fault(app_.fault());
  return std::string("CONFIRM ") + name(result) + "\n";
}

std::string SerialGame::end(bool resignation, Color player) {
  if (!app_.finish(resignation, player)) {
    if (app_.fault() != RecordStatus::Ok) return fault(app_.fault());
    return "ERROR GameFinished\n";
  }
  return "OK finish\n";
}

void SerialGame::advance(SimulatedInput& input, std::uint32_t duration) {
  while (duration) {
    const auto step = duration > 5 ? 5U : duration;
    now_ += step;
    duration -= step;
    if (input.available && now_ - input.sampledAt >= board::SCAN_INTERVAL_MS) {
      input.sampledAt = now_;
      app_.sample(input.raw, boardMillis());
    }
  }
}

std::string SerialGame::status() const {
  const auto attempt = app_.game().attempt();
  const auto& position = app_.game().positionStatus();
  std::string output = std::string("STATE ") + name(app_.game().state()) + " fault=" + name(app_.fault()) +
      " plies=" + std::to_string(app_.record().plyCount()) + " promotion=" + promotionLabel(app_.game().selectedPromotion()).key +
      " record_finished=" + std::to_string(app_.record().finished()) +
      " frames=" + std::to_string(attempt.frameCount) + " reliable=" + std::to_string(attempt.reliable()) +
      " overflow=" + std::to_string(attempt.historyOverflow) + " interrupted=" + std::to_string(attempt.inputInterrupted) + "\n";
  output += "FEN " + app_.game().position().fen() + "\n";
  output += "OCC official=" + hex(app_.game().position().occupancy()) + " observed=" + hex(app_.sensorOccupancy()) +
      " available=" + std::to_string(app_.readingAvailable()) + "\n";
  output += std::string("ENDING ") + name(app_.game().ending().reason) + " result=" + name(app_.game().ending().result) + "\n";
  output += "CLAIMS repetition=" + std::to_string(position.threefoldRepetitionClaim) +
      " fifty=" + std::to_string(position.fiftyMoveClaim) + "\n";
  const auto lights = app_.indicators(boardMillis());
  output += "IO settled=" + std::to_string(app_.settled(boardMillis())) + " green=" + std::to_string(lights.green) +
      " pending=" + std::to_string(app_.confirming()) + " red=" + std::to_string(lights.red) + " yellow=" + std::to_string(lights.yellow) +
      " saved=" + std::to_string(app_.saved()) + " check=" + std::to_string(position.inCheck) +
      " last=" + (app_.record().lastSan().empty() ? "-" : app_.record().lastSan()) + "\n";
  if (app_.game().state() == GameState::AwaitingCapture && app_.issue() == ConfirmationStatus::Ready)
    output += "CAPTURE_READY 1\n";
  else if (app_.game().state() == GameState::AwaitingCapture) {
    output += "CAPTURE";
    for (Square sq = 0; sq < 64; ++sq) {
      if (app_.game().captureTargets() & (Occupancy{1} << sq)) {
        output += ' ';
        output += board::squareFile(sq);
        output += board::squareRank(sq);
      }
    }
    output += '\n';
  }
  if (app_.game().state() == GameState::AwaitingPosition && app_.issue() != ConfirmationStatus::NoMove)
    output += std::string("RESTORE ") + name(app_.issue()) + "\n";
  else if (app_.needsCorrection())
    output += std::string("CORRECT ") + name(app_.issue()) + "\n";
  else if (app_.game().state() == GameState::Tracking &&
           (app_.issue() == ConfirmationStatus::Incomplete ||
            app_.issue() == ConfirmationStatus::UnreliableInput))
    output += std::string("REVIEW ") + name(app_.issue()) + "\n";
  if (const auto* lesson = app_.tutorial()) {
    output += std::string("MODE tutorial\nLESSON ") + lesson->id + " " + std::to_string(lesson->count) + "\n";
    if (const auto* step = app_.step())
      output += "TARGET " + app_.suggestedCoordinates() + "\nCUE " + step->cue + "\n";
  } else if (app_.computerMode()) {
    output += "MODE cpu\n";
    if (app_.machineTurn()) output += "CPU " + app_.suggestedCoordinates() + "\n";
  } else output += "MODE local\n";
  const auto& record = app_.record();
  if (record.playerName(Color::White) != "?") output += "WHITE_NAME " + record.playerName(Color::White) + "\n";
  if (record.playerName(Color::Black) != "?") output += "BLACK_NAME " + record.playerName(Color::Black) + "\n";
  return output;
}

std::string SerialGame::command(const std::string& line, std::uint64_t now) {
  if (!simulation()) now_ = now;
  const bool wasPending = app_.savePending();
  auto reply = dispatch(line);
  if (app_.savePending() &&
      (!wasPending || line == "status" || line == "save")) {
    const auto pgn = app_.record().pgn();
    reply += "SAVE_PENDING " + sessionId() + " " + std::to_string(pgn.size()) +
             " " + std::to_string(crc32(pgn)) + "\n";
  }
  return reply;
}

std::string SerialGame::sessionId() const {
  return hex(bootId_) + "-" + std::to_string(session_);
}

std::string SerialGame::dispatch(const std::string& line, const std::string& startDate) {
  auto* sim = simulation();
  // Exactly one optional argument; no partial parsing or silent suffixes.
  const auto separator = line.find(' ');
  const std::string verb = line.substr(0, separator);
  const std::string arg = separator == std::string::npos ? "" : line.substr(separator + 1);
  const bool bare = separator == std::string::npos;
  // A terminal can date an open session or create a dated session atomically,
  // including a fixture that finishes immediately and offers its PGN for saving.
  if (verb == "date") {
    if (line.size() > LineReceiver::capacity) return "ERROR Syntax\n";
    const auto split = arg.find(' ');
    const auto date = arg.substr(0, split);
    if (split == std::string::npos)
      return app_.setStartDate(date) ? "OK date\n" : "ERROR Date\n";
    const auto operation = arg.substr(split + 1);
    const auto action = operation.substr(0, operation.find(' '));
    if (action != "new" && action != "4" && action != "tutorial") return "ERROR Syntax\n";
    if (!validStartDate(date)) return "ERROR Date\n";
    return dispatch(operation, date);
  }
  if (verb == "white_name" || verb == "black_name") {
    if ((!arg.empty() && (arg.front() == ' ' || arg.back() == ' ')) || arg.size() > 24 ||
        arg.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .'-") != std::string::npos)
      return "ERROR PlayerName\n";
    if (!app_.setPlayerName(verb == "white_name" ? Color::White : Color::Black, arg)) return "ERROR GameFinished\n";
    return "OK name\n";
  }
  if (line.empty() || line.size() > LineReceiver::capacity || (!bare && (arg.empty() || arg.find(' ') != std::string::npos))) {
    return "ERROR Syntax\n";
  }
  if (verb == "help" && bare) {
    if (!sim)
      return "COMMANDS new, confirm, tutorial roque|promocao|en-passant|restart, 4, oled 100|400, D|T|B|C, finish, resign white|black, save, status, pgn, metrics, som, help\n";
    std::string text = "COMMANDS new [scenario], confirm, tutorial roque|promocao|en-passant|restart, sync, observe HEX16, lift SQ, place SQ, D|T|B|C, interrupt, finish, resign white|black, status, pgn, help\nSCENARIOS";
    for (const auto& item : scenarios) text += std::string(" ") + item.id;
    return text + "\nIO 4, save, raw HEX16, wait MS\n";
  }
  if (verb == "tutorial") {
    const Tutorial* selected = nullptr;
    if (arg == "restart") selected = app_.tutorial();
    for (const auto& lesson : tutorials) if (arg == lesson.id) selected = &lesson;
    if (!selected) return "ERROR Tutorial\n";
    return start("start", selected, startDate);
  }
  if (line == "4") {
    if (app_.tutorial()) {
      const auto reply = start("start", nullptr, startDate);
      if (reply.compare(0, 2, "OK") != 0) return reply;
    }
    app_.toggleComputerMode();
    return app_.computerMode() ? "OK mode cpu\n" : "OK mode local\n";
  }
  if (verb == "status" && bare) return status();
  if (verb == "hello" && bare) {
    auto reply = std::string("PROTOCOL ") + protocolVersion + "\n";
    if (app_.record().needsStartDate())
      reply += "DATE_AGE_MS " + std::to_string(now_ - sessionStartedAt_) + "\n";
    return reply;
  }
  if (verb == "pgn") {
    if (!bare && (app_.tutorial() || !app_.record().finished() || arg != sessionId())) return "ERROR Session\n";
    return "PGN_BEGIN\n" + app_.record().pgn() + "PGN_END\n";
  }
  if (verb == "new") return start(bare ? "start" : arg, nullptr, startDate);
  if (verb == "saved" && !bare) {
    if (app_.tutorial() || !app_.record().finished() || arg != sessionId()) return "ERROR Session\n";
    app_.acknowledgeSave();
    return "OK saved\n";
  }
  if (verb == "save" && bare) {
    if (app_.tutorial()) return "OK tutorial\n";
    if (!app_.record().finished()) return "ERROR NotFinished\n";
    return app_.saved() ? "OK saved\n" : "OK save\n";
  }
  if (verb == "raw" || verb == "wait") {
    if (!sim) return "ERROR SimulationOnly\n";
    if (verb == "raw") {
      Occupancy sample;
      if (!occupancy(arg, sample)) return "ERROR Observation\n";
      sim->raw = sample;
      sim->available = true;
    } else {
      unsigned value = 0;
      if (arg.empty() || arg.size() > 5) return "ERROR Number\n";
      for (char ch : arg) {
        if (ch < '0' || ch > '9') return "ERROR Number\n";
        value = value * 10 + static_cast<unsigned>(ch - '0');
      }
      if (value > 60000) return "ERROR Number\n";
      advance(*sim, value);
    }
    return "OK " + verb + "\n";
  }
  if (verb == "finish" && bare) return end(false, Color::White);
  if (verb == "resign" && (arg == "white" || arg == "black")) return end(true, arg == "white" ? Color::White : Color::Black);
  if (app_.fault() != RecordStatus::Ok) return std::string("ERROR FaultLatched ") + name(app_.fault()) + "\n";
  if (verb == "confirm" && bare) return confirm();
  if (verb == "interrupt" && bare) {
    if (!sim) return "ERROR SimulationOnly\n";
    app_.inputLost();
    sim->available = false;
    return "OK interrupt\n";
  }
  if (bare && verb.size() == 1) {
    const int key = std::toupper(static_cast<unsigned char>(verb.front()));
    for (auto piece : {Promotion::Queen, Promotion::Rook, Promotion::Bishop, Promotion::Knight}) {
      if (key == promotionLabel(piece).key[0])
        return app_.promote(piece, boardMillis()) ? "OK promote\n" : "ERROR Promotion\n";
    }
  }
  if (verb == "sync" || verb == "observe" || verb == "lift" || verb == "place") {
    if (!sim) return "ERROR SimulationOnly\n";
    Occupancy value = 0;
    if (verb == "sync" && bare) value = app_.game().position().occupancy();
    else if (verb == "observe" && occupancy(arg, value)) { /* complete frame */ }
    else if ((verb == "lift" || verb == "place") && arg.size() == 2 && arg[0] >= 'a' && arg[0] <= 'h' && arg[1] >= '1' && arg[1] <= '8') {
      const auto attempt = app_.game().attempt();
      if (!attempt.readingAvailable) return "ERROR NoObservation\n";
      const Occupancy bit = Occupancy{1} << ((arg[1] - '1') * 8 + arg[0] - 'a');
      value = verb == "lift" ? attempt.currentOccupancy & ~bit : attempt.currentOccupancy | bit;
    } else return "ERROR Observation\n";
    if (app_.game().state() == GameState::Finished) return "ERROR GameFinished\n";
    sim->raw = value;
    sim->available = true;
    advance(*sim, verb == "sync" ? board::POSITION_STABLE_MS + 2 * board::SCAN_INTERVAL_MS : 75);
    return "OK observe\n";
  }
  return "ERROR Command\n";
}

LineReceiver::Result LineReceiver::push(char ch) {
  if (ch == '\n') {
    data_[size_] = '\0';
    const auto result = invalid_ ? Result::Invalid : Result::Line;
    size_ = 0;
    invalid_ = false;
    cr_ = false;
    return result;
  }
  if (invalid_) return Result::Pending;
  if (ch == '\r' && !cr_) { cr_ = true; return Result::Pending; }
  if (cr_ || ch < 32 || ch > 126 || size_ == capacity) { invalid_ = true; return Result::Pending; }
  data_[size_++] = ch;
  return Result::Pending;
}

}  // namespace principal
