#include <Wire.h>
#include "../BoardHardware.h"
#include "../ArcadeSound.h"

board::Hardware hardware;
board::ArcadeSound sound;
bool oledBusReady = false;
bool haveSnapshot = false;
bool indicatorTest = false;
bool measurementColumnHeld = false;
uint32_t indicatorStart = 0;
uint32_t lastScan = 0;
uint64_t occupancy = 0;

void reportFault() {
  measurementColumnHeld = false;
  haveSnapshot = false;
  hardware.indicate({false, false, true});
  Serial.printf("ERRO matriz: %s. MCP mantido em RESET; enviar r para tentar novamente.\n",
                hardware.error());
}

void reportInitialisation() {
  measurementColumnHeld = false;
  haveSnapshot = false;
  if (!hardware.ready()) {
    reportFault();
    return;
  }
  hardware.indicate({});
  Serial.println("MCP23017 0x20 pronto. Colunas: uma LOW, demais high-Z; linhas ativas LOW.");
}

void printBoard() {
  if (!haveSnapshot) {
    Serial.println("Sem amostra valida da matriz.");
    return;
  }
  Serial.println("Vista superior: lado das brancas embaixo; X=ocupada, .=vazia");
  for (int rank = 7; rank >= 0; --rank) {
    Serial.printf("%d ", rank + 1);
    for (uint8_t file = 0; file < 8; ++file) {
      Serial.print((occupancy & (uint64_t{1} << board::squareIndex(file, rank))) ? "X " : ". ");
    }
    Serial.println();
  }
  Serial.println("  a b c d e f g h");
}

void reportSnapshot(uint64_t next) {
  if (!haveSnapshot) {
    occupancy = next;
    haveSnapshot = true;
    printBoard();
    return;
  }
  const uint64_t changed = occupancy ^ next;
  for (uint8_t index = 0; index < 64; ++index) {
    if (changed & (uint64_t{1} << index)) {
      Serial.printf("%lu ms %c%c %s\n", static_cast<unsigned long>(millis()),
                    board::squareFile(index), board::squareRank(index),
                    (next & (uint64_t{1} << index)) ? "ocupada" : "vazia");
    }
  }
  occupancy = next;
}

void toggleMeasurementColumn() {
  if (measurementColumnHeld) {
    hardware.initialiseMatrix();
    reportInitialisation();
    Serial.println("Medicao fixa encerrada; varredura retomada se MCP pronto.");
    return;
  }
  if (!hardware.ready()) {
    Serial.println("Medicao: MCP indisponivel; enviar r para recuperar.");
    return;
  }
  if (!hardware.selectColumn(0)) {
    reportFault();
    return;
  }
  measurementColumnHeld = true;
  haveSnapshot = false;
  Serial.println("MEDICAO: COL_a fixa LOW; demais colunas high-Z; varredura suspensa.");
  Serial.println("Medir ROW_1..8 com contatos da coluna a abertos/fechados. v ou r libera.");
}

void audition() {
  using board::Cue;
  static constexpr struct { Cue cue; const char* name; } choices[] = {
    {Cue::Move, "lance"}, {Cue::Capture, "captura"}, {Cue::Castle, "roque"},
    {Cue::EnPassant, "en passant"}, {Cue::Promote, "promocao"}, {Cue::Check, "xeque"},
    {Cue::Mate, "xeque-mate"}, {Cue::Lesson, "licao concluida"}, {Cue::Finish, "fim de partida"},
    {Cue::Prompt, "conferencia"}, {Cue::Correct, "correcao"}
  };
  static unsigned next = 0;
  Serial.printf("Som: %s\n", choices[next].name);
  sound.play(choices[next].cue, millis());
  next = (next + 1) % (sizeof(choices) / sizeof(choices[0]));
}

void printHelp() {
  Serial.println("DIAGNOSTICO, NAO E FIRMWARE DE XADREZ. Serial 115200 baud.");
  Serial.println("m=matriz; r=reset MCP; v=COL_a fixa/liberar para medicao; ?=ajuda");
  Serial.println("o=consultar OLEDs; t=LEDs com sons; s=ouvir o proximo efeito");
  Serial.println("Transicoes da matriz sao brutas, sem debounce e sem historico persistente.");
}

void setup() {
  Serial.begin(115200);
  hardware.setup();
  sound.begin();
  oledBusReady = Wire1.begin(board::OLED_SDA_PIN, board::OLED_SCL_PIN, board::OLED_HZ);
  Wire1.setTimeOut(12);
  printHelp();
  reportInitialisation();
}

void loop() {
  sound.update(millis());
  static unsigned phase = 3;
  if (indicatorTest) {
    const unsigned next = (millis() - indicatorStart) / 600;
    if (next < 3 && next != phase) {
      hardware.indicate({next == 0, next == 1, next == 2});
      sound.play(next == 0 ? board::Cue::Move : next == 1 ? board::Cue::Prompt : board::Cue::Correct, millis());
      phase = next;
    }
  }
  if (indicatorTest && millis() - indicatorStart >= 1800) {
    indicatorTest = false;
    hardware.indicate({false, false, !hardware.ready()});
  }
  if (Serial.available() && !indicatorTest) {
    switch (Serial.read()) {
      case 'm': printBoard(); break;
      case 'r': hardware.initialiseMatrix(); reportInitialisation(); break;
      case 'v': toggleMeasurementColumn(); break;
      case 'o':
        if (!oledBusReady) { Serial.println("Wire1 indisponivel"); break; }
        for (uint8_t address : {board::OLED_LEFT_ADDRESS, board::OLED_RIGHT_ADDRESS}) {
          Wire1.beginTransmission(address);
          Serial.printf("OLED 0x%02X: %s\n", address,
                        Wire1.endTransmission() == 0 ? "ACK" : "sem resposta");
        }
        break;
      case 's': audition(); break;
      case 't':
        indicatorTest = true;
        indicatorStart = millis();
        phase = 3;
        break;
      case '?': printHelp(); break;
    }
  }
  if (hardware.ready() && !measurementColumnHeld && millis() - lastScan >= board::SCAN_INTERVAL_MS) {
    lastScan = millis();
    uint64_t next = 0;
    if (hardware.scan(next)) reportSnapshot(next);
    else reportFault();
  }
  delay(1);
}
