"""Terminal do tabuleiro sensorial para USB serial ou simulador nativo."""
import argparse
from contextlib import contextmanager
from datetime import datetime
from functools import lru_cache
import os
from pathlib import Path
import re
import shutil
import textwrap
import subprocess
import sys
import tempfile
import time
import unicodedata
import zlib


LESSONS = {
    "roque": ("Roque", "O rei anda duas casas e a torre passa para o outro lado dele. "
              "O caminho precisa estar livre. O rei deve sair, passar e chegar a casas sem ataque. "
              "O direito ao roque exige que rei e torre ainda não tenham se movido."),
    "promocao": ("Promoção", "Ao chegar à última fileira, o peão vira dama, torre, bispo ou cavalo. "
                 "Nesta lição escolha a torre. Em A8, ela dá xeque ao longo da oitava fileira."),
    "en-passant": ("En passant", "Avance o peão preto duas casas até ficar ao lado do branco. "
                   "Só na resposta imediata o branco pode capturá-lo como se ele tivesse avançado uma casa. "
                   "O destino da captura fica vazio e o peão capturado sai da casa vizinha."),
}

PROMOTION_NAMES = {"D": "dama", "T": "torre", "B": "bispo", "C": "cavalo"}


HELP = """Comandos de partida
  Enter             Confirma a jogada do jogador. Também aceita confirm.
  tutorial          Escolhe roque, promoção ou en passant.
  repetir           Reinicia a montagem da lição atual.
  nomes             Escolhe os nomes exibidos no letreiro do OLED.
  new               Abre uma partida após encerrar e salvar a anterior.
  D / T / B / C     Uma tecla escolhe a peça na promoção do jogador.
  finish            Encerra e salva o PGN.
  resign white|black  Registra abandono das brancas ou pretas e salva.
  status / pgn      Consulta os sensores e a posição / exibe o registro.
  4                 Alterna entre dois jogadores e máquina de pretas.
  som               Toca o próximo efeito na placa para avaliação.
  oled 100|400      Seleciona a frequência dos OLEDs em kHz.
  tecnico           Mostra o status bruto da placa, incluindo FEN e diagnóstico.
  save              Tenta novamente uma gravação pendente.
  pasta CAMINHO     Altera a pasta dos próximos PGNs.
  ajuda / sair      Mostra esta ajuda / fecha o terminal."""

HINTS = {
    "CONFIRM UnexpectedPromotion": "Pressione a letra da peça pedida.",
    "CONFIRM VerifyCapture": "Levante e recoloque a peça que capturou na casa final.",
    "CONFIRM Incomplete": "Complete o movimento na mesa.",
    "CONFIRM Settling": "Aguardando a estabilização do lance.",
    "CONFIRM Accepted": "Lance aceito.",
    "CONFIRM UnexpectedMove": "Ajuste as peças para o lance indicado.",
    "CONFIRM NoMove": "Nenhum movimento detectado.",
    "CONFIRM PromotionRequired": "Pressione D, T, B ou C.",
    "CONFIRM UnreliableInput": "Aguarde os sensores e reponha a última posição aceita.",
    "CONFIRM NoLegalMatch": "Lance inválido. Corrija diretamente na mesa.",
    "CONFIRM Ambiguous": "Movimento inconclusivo. Confira as casas indicadas.",
    "CONFIRM PositionMismatch": "Reponha as peças na última posição aceita.",
    "ERROR SavePending": "Use save antes de iniciar outra partida.",
    "ERROR Command": "Comando desconhecido. Digite ajuda para ver as opções.",
    "ERROR ActiveGame": "Use finish para salvar esta partida antes de abrir outra mesa.",
    "ERROR Tutorial": "Escolha tutorial roque, tutorial promocao ou tutorial en-passant.",
    "ERROR Audio": "Áudio indisponível. Consulte metrics e use som para tentar novamente.",
    "ERROR OledBus": "Falha ao iniciar Wire1. Consulte tecnico para verificar as telas.",
    "ERROR Promotion": "Leve o peão à última fileira e pressione D, T, B ou C.",
    "ERROR PlayerName": "Use até 24 letras, números, espaços, pontos, apóstrofos ou hífens.",
    "CONFIRM GameFinished": "A partida terminou. Use new para começar outra.",
    "CONFIRM ApplyFailed": "Falha ao aplicar o lance. Consulte o diagnóstico com tecnico.",
}

CYAN, GREEN, YELLOW, RED = 96, 92, 93, 91


@lru_cache(maxsize=4)
def console_colors(stream):
    if not stream.isatty() or os.environ.get("NO_COLOR") or os.environ.get("TERM") == "dumb":
        return False
    if os.name != "nt":
        return True
    import ctypes
    import msvcrt
    from ctypes import wintypes
    handle = wintypes.HANDLE(msvcrt.get_osfhandle(stream.fileno()))
    mode = wintypes.DWORD()
    kernel = ctypes.windll.kernel32
    if not kernel.GetConsoleMode(handle, ctypes.byref(mode)):
        return False
    return bool(kernel.SetConsoleMode(handle, mode.value | 0x0004))  # ENABLE_VIRTUAL_TERMINAL_PROCESSING


def colored(text, color, stream=None):
    if color and console_colors(stream if stream is not None else sys.stdout):
        return f"\033[{color}m{text}\033[0m"
    return text


def response_color(line):
    if line.startswith("ERROR ") or line.startswith(("CONFIRM NoLegalMatch", "CONFIRM Ambiguous", "CONFIRM UnexpectedMove", "CONFIRM ApplyFailed")):
        return RED
    if line.startswith("STATE ") and "fault=Ok" not in line:
        return RED
    if line.startswith(("OK ", "CONFIRM Accepted")):
        return GREEN
    if (line.startswith(("CONFIRM ", "STATE Awaiting")) or line.endswith(("offline", "available=0"))
            or " check=1 " in line or " reliable=0 " in line):
        return YELLOW
    if line.startswith(("STATE ", "OCC ")):
        return CYAN
    if line.startswith("ENDING ") and not line.startswith("ENDING None "):
        return GREEN
    if line.startswith(("OLED ", "OLED_TABULEIRO ")):
        return GREEN
    return None


def show_help():
    title, *commands = HELP.splitlines()
    print(colored(title, CYAN))
    for line in commands:
        command, gap, description = line.strip().partition("  ")
        print("  " + colored(command, CYAN) + gap + description)


def show_squares(occupancy, setup=False):
    fields = dict(item.split("=", 1) for item in occupancy.split())
    if fields["available"] != "1":
        print(colored("Sensores indisponíveis. Confira o tabuleiro e consulte a posição novamente.", YELLOW))
        return
    expected, observed = (int(fields[key], 16) for key in ("official", "observed"))
    if setup:
        print(f"Montagem      {bin(expected & observed).count('1')} de {bin(expected).count('1')} casas na posição")
    removed = "Falta ocupar" if setup else "Casas liberadas"
    for label, mask in ((removed, expected & ~observed), ("Casas ocupadas a mais", observed & ~expected)):
        if mask:
            squares = " ".join(f"{'ABCDEFGH'[i % 8]}{1 + i // 8}" for i in range(64) if mask & (1 << i))
            print(colored(f"{label}: {squares}", CYAN))


def show_position(lines, notice=""):
    sections = dict(line.split(" ", 1) for line in lines if " " in line)
    state, _, details = sections["STATE"].partition(" ")
    flags = dict(item.split("=", 1) for item in details.split())
    io = dict(item.split("=", 1) for item in sections["IO"].split())
    sensors = dict(item.split("=", 1) for item in sections["OCC"].split())
    position, turn, *_, number = sections["FEN"].split()
    cpu = sections.get("MODE") == "cpu"
    lesson_info = sections.get("LESSON", "").split()
    lesson = LESSONS.get(lesson_info[0]) if lesson_info else None
    guidance = sections.get("TARGET", sections.get("CPU", "")).upper()
    route, _, promotion = guidance.partition("=")
    move = route if state == "Tracking" else ""
    machine_piece = PROMOTION_NAMES.get(promotion) if "CPU" in sections else None
    placement = f"Peça para {route[-2:]} · {machine_piece}" if machine_piece else ""
    side = "Brancas" if turn == "w" else "Pretas"
    player = sections.get("WHITE_NAME" if turn == "w" else "BLACK_NAME", "")
    if turn == "b" and cpu:
        player = "Máquina"
    restoring = "RESTORE" in sections
    mode = f"Tutorial  /  {lesson[0]}" if lesson else "Contra a máquina" if cpu else "Dois jogadores"
    if console_colors(sys.stdout):
        print("\033[2J\033[H", end="")
    print(colored("XADREZ", CYAN) + "   /   " + mode)
    print()
    rail = [colored(f"{number}  ·  {side}" + (f"  ·  {player}" if player else ""), CYAN),
            f"Último lance   {io['last']}", ""]
    targets = []
    if flags["fault"] != "Ok":
        rail += [colored("REGISTRO", RED), "Use finish para encerrar." if flags["fault"] == "CapacityExceeded" else "Consulte tecnico."]
    elif state != "Finished" and sensors["available"] == "0":
        rail += [colored("AGUARDANDO LEITURA", YELLOW), "Confira a conexão da matriz."]
    elif state == "AwaitingCapture":
        targets = sections.get("CAPTURE", "").upper().split()
        if placement:
            rail.append(placement)
        if "CAPTURE_READY" in sections:
            rail.append("Confirmando a captura.")
        else:
            observed = int(sensors["observed"], 16)
            raised = [sq for sq in targets if not observed & (1 << ((int(sq[1])-1)*8 + ord(sq[0])-ord("A")))]
            action = "Recoloque a peça no destino." if raised else "Erga a peça no destino."
            rail += [colored("CONFIRA A CAPTURA", YELLOW), action, " ".join(raised or targets)]
    elif state == "Finished":
        reason, result = sections["ENDING"].split()
        endings = {"Manual": "Encerramento manual", "Checkmate": "Xeque-mate", "Stalemate": "Afogamento",
                   "InsufficientMaterial": "Material insuficiente", "Resignation": "Abandono"}
        complete = lesson and flags["plies"] == lesson_info[1]
        rail += [colored("Lição concluída" if complete else endings.get(reason, reason), GREEN),
                 result.removeprefix("result=")]
        if not lesson:
            rail.append("PGN salvo" if io["saved"] == "1" else "PGN pendente")
        if lesson:
            rail.append("Use repetir ou escolha outra lição.")
    elif state == "AwaitingPosition":
        if restoring:
            reason = {"Ambiguous": "Leitura ambígua", "NoLegalMatch": "Lance ilegal",
                      "UnexpectedMove": "Lance diferente do indicado", "UnreliableInput": "Leitura interrompida"}
            rail.append(reason.get(sections["RESTORE"], "Posição diferente da esperada"))
        rail += [colored("REPONHA A POSIÇÃO" if restoring else "MONTAGEM", RED),
                 "Use o desenho como referência.", "Confira as peças e as cores."]
    elif state == "AwaitingPromotion":
        rail += [colored("PROMOÇÃO", YELLOW)]
        if machine_piece:
            rail.append(placement)
        elif flags["promotion"] == "None":
            rail.append(f"Pressione {promotion}." if promotion else "Pressione D, T, B ou C.")
        else:
            rail.append(f"Seleção: {flags['promotion']}   ·   Aguardando o pouso.")
    elif "REVIEW" in sections:
        review = sections["REVIEW"]
        if review == "Incomplete":
            rail.append("Complete o gesto na mesa.")
            hint = placement or sections.get("CUE") or route.replace(">", " → ")
            if hint:
                rail.append(hint)
        else:
            rail += ["Leituras inconclusivas.", "Confira a mesa e pressione Enter."]
    elif "CORRECT" in sections:
        rail += [colored("CORRIJA NA MESA", RED), route.replace(">", " → ") if route else "Ajuste a peça na mesa."]
        if placement:
            rail.append(placement)
    elif io.get("pending") == "1":
        rail.append(placement or "Complete o gesto na mesa.")
    elif move:
        heading = f"PASSO {int(flags['plies']) + 1} DE {lesson_info[1]}" if lesson else "RESPOSTA DA MÁQUINA"
        rail += [colored(heading, CYAN), colored(move.replace(">", " → "), YELLOW)]
        if "CUE" in sections:
            rail.append(sections["CUE"])
        if machine_piece:
            rail.append(placement)
        elif promotion:
            rail.append(f"Pressione {promotion} ao chegar.")
        else:
            rail.append("Execute o lance na mesa." if "CPU" in sections else "Complete o gesto e pressione Enter.")
    else:
        rail += ["SUA JOGADA", "Mova as peças. Enter confirma."]
    if io["check"] == "1" and state != "Finished":
        rail.append(colored("XEQUE", YELLOW))
    wide = shutil.get_terminal_size().columns >= 76
    pieces = str.maketrans("KQRBNPkqrbnp", "RDTBCPrdtbcp")
    for y, row in enumerate(position.split("/")):
        squares = "".join("." * int(c) if c.isdigit() else c.translate(pieces) for c in row)
        cells = []
        for x, piece in enumerate(squares):
            coord = f"{'ABCDEFGH'[x]}{8-y}"
            if state == "AwaitingCapture" and coord in targets:
                cells.append(colored(f"({piece})", "30;48;5;221"))
            elif coord == move[:2]:
                cells.append(colored(f"[{piece}]", "97;48;5;25"))
            elif coord == move[3:5]:
                cells.append(colored(f"({piece if piece != '.' else '+'})", "30;48;5;221"))
            else:
                bg = 238 if (x + y) % 2 else 242
                fg = 37 if piece == "." else (97 if piece.isupper() else 93)
                cells.append(colored(f" {piece} ", f"{fg};48;5;{bg}"))
        print(f"{8-y}  " + "".join(cells) + ("    " + rail[y] if wide and y < len(rail) else ""))
    print("    A  B  C  D  E  F  G  H")
    for line in rail[8:] if wide else rail:
        print(line)
    if state == "AwaitingCapture":
        print("   Diagrama da última posição aceita · ( ) casas de captura")
    else:
        print("   Maiúsculas · brancas     Minúsculas · pretas")
    if state == "AwaitingPosition":
        print("   R rei · D dama · T torre · B bispo · C cavalo · P peão")
    if lesson:
        print()
        print(textwrap.fill(lesson[1], min(76, max(32, shutil.get_terminal_size().columns))))
    if notice:
        print(colored(notice, RED if restoring or notice.startswith("PGN pendente") else GREEN if notice.startswith(("Lance aceito", "PGN gravado")) else YELLOW))
    if flags["fault"] != "Ok":
        print(colored(f"Falha de registro: {flags['fault']}", RED))
    if state != "Finished" and not restoring and flags["interrupted"] == "1":
        print(colored("Leitura interrompida. Reponha a última posição aceita.", YELLOW))
    show_squares(sections["OCC"], setup=state == "AwaitingPosition")
    offline = [label for key, label in (("OLED", "direita · 0x3C"), ("OLED_TABULEIRO", "esquerda · 0x3D"))
               if sections.get(key, "").endswith("offline")]
    if offline:
        print(colored("Tela indisponível: " + ", ".join(offline), YELLOW))


@contextmanager
def connection(args):
    if args.sim:
        with subprocess.Popen([str(args.sim.resolve())], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE) as process:
            try:
                yield process.stdin, process.stdout
            finally:
                process.stdin.close()  # EOF encerra o simulador
        return

    try:
        import serial
    except ImportError as exc:
        raise RuntimeError("Instale a dependência com python -m pip install pyserial==3.5") from exc
    with serial.Serial(port=None, baudrate=115200, timeout=0.25, write_timeout=2) as port:
        port.dtr = port.rts = False
        port.port = args.port
        port.open()
        # Alguns adaptadores reiniciam a placa ao abrir a porta.
        time.sleep(1.5)
        port.reset_input_buffer()
        yield port, port


def request(writer, reader, command):
    writer.write((command + "\n").encode("ascii"))
    writer.flush()
    deadline = time.monotonic() + 5
    frame = bytearray()
    while time.monotonic() < deadline:
        chunk = reader.readline(1024)
        if not chunk and writer is not reader:
            raise ConnectionError("O simulador encerrou antes de DONE.")
        frame.extend(chunk)
        if len(frame) > 16384:
            raise ValueError("Resposta excedeu o limite do protocolo.")
        if frame.endswith(b"DONE\n") or frame.endswith(b"DONE\r\n"):
            lines = frame.decode("utf-8").replace("\r\n", "\n").split("\n")
            if lines[-2] == "DONE":
                return lines[:-2]
    raise TimeoutError("Resposta incompleta. Reconecte o terminal e consulte status.")


def archive(directory, game_id, data):
    directory.mkdir(parents=True, exist_ok=True)
    final = directory / f"partida-{game_id}.pgn"
    # Sincronizar e fechar antes de publicar. Nenhum leitor vê um PGN parcial.
    stream = tempfile.NamedTemporaryFile(dir=directory, prefix=".partida-", suffix=".tmp", delete=False)
    temporary = Path(stream.name)
    try:
        with stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        try:
            if os.name == "nt":
                os.rename(temporary, final)  # no Windows falha se o destino existe
            else:
                os.link(temporary, final)    # criação exclusiva no mesmo volume
        except FileExistsError:
            if final.read_bytes() != data:
                raise FileExistsError(f"{final} já existe com outro conteúdo. Use pasta CAMINHO.")
    finally:
        temporary.unlink(missing_ok=True)
    return final


def save_pending(send, notification, directory):
    offer = re.fullmatch(r"SAVE_PENDING ([0-9a-f]{16}-[0-9]{1,10}) ([0-9]{1,5}) ([0-9]{1,10})", notification)
    if not offer:
        raise ValueError("Identificação de PGN pendente inválida.")
    game_id, length, checksum = offer.groups()
    block = send("pgn " + game_id)
    if len(block) < 3 or block[0] != "PGN_BEGIN" or block[-1] != "PGN_END":
        print(colored("Bloco PGN incompleto ou sessão alterada. Consulte status e tente save.", RED))
        return False
    data = ("\n".join(block[1:-1]) + "\n").encode("utf-8")
    if len(data) != int(length) or zlib.crc32(data) != int(checksum):
        print(colored("Tamanho ou CRC do PGN divergente. Use save para repetir a transferência.", RED))
        return False
    try:
        path = archive(directory, game_id, data)
    except OSError as exc:
        print(colored(f"Falha ao salvar: {exc}\nPGN pendente. Corrija a pasta e envie save.", RED))
        return False
    print(colored(f"PGN gravado em {path}", GREEN))
    if send("saved " + game_id) != ["OK saved"]:
        raise ValueError("O arquivo foi gravado, mas a placa não confirmou a sessão.")
    return True


@contextmanager
def console_keys():
    if os.name == "nt":
        import msvcrt
        def read():
            if not msvcrt.kbhit():
                time.sleep(0.03)
                return ""
            key = msvcrt.getwch()
            if key in ("\x00", "\xe0"):
                msvcrt.getwch()
                return ""
            return key
        yield read
    else:
        import select
        import termios
        import tty
        fd = sys.stdin.fileno()
        original = termios.tcgetattr(fd)
        try:
            import codecs
            decoder = codecs.getincrementaldecoder(sys.stdin.encoding or "utf-8")(errors="replace")
            tty.setcbreak(fd)
            def read():
                if not select.select([fd], [], [], 0.05)[0]:
                    return ""
                char = os.read(fd, 1)
                if not char:
                    raise EOFError
                return decoder.decode(char)
            yield read
        finally:
            termios.tcsetattr(fd, termios.TCSADRAIN, original)


def live_command(refresh, shortcut, prompt="xadrez> "):
    typed = ""
    prompt = colored(prompt, CYAN)
    print(prompt, end="", flush=True)
    next_refresh = time.monotonic() + 0.4
    with console_keys() as read:
        while True:
            key = read()
            if key and key not in ("\x03", "\x04", "\x1a"):
                action = shortcut(key, typed)
                if action is None:
                    key = ""
                elif action:
                    print(key)
                    return key
            if key in ("\r", "\n"):
                print()
                return typed
            if key in ("\x04", "\x1a") and not typed:
                raise EOFError
            if key == "\x03":
                raise KeyboardInterrupt
            if key in ("\b", "\x7f") and typed:
                typed = typed[:-1]
                print("\b \b", end="", flush=True)
            elif key and key.isprintable():
                typed += key
                print(key, end="", flush=True)
            if time.monotonic() >= next_refresh:
                if refresh():
                    print(prompt + typed, end="", flush=True)
                next_refresh = time.monotonic() + 0.4


def choose_lesson(interactive):
    print(colored("ESCOLHA A LIÇÃO", CYAN))
    for index, (key, (title, _)) in enumerate(LESSONS.items(), 1):
        print(f"  [{index}] {title:<12}  tutorial {key}")
    if interactive:
        choice = live_command(lambda: False, lambda k, typed: not typed and k in "123", "Número ou nome · Enter volta > ").strip().lower()
        aliases = dict(zip(("1", "2", "3"), LESSONS))
        if choice == "promoção":
            choice = "promocao"
        key = aliases.get(choice, choice.replace(" ", "-"))
        if key in LESSONS:
            return "tutorial " + key
        if choice:
            print(colored("Lição desconhecida.", YELLOW))
    return None


def interact(writer, reader, args):
    def send(command):
        if command.partition(" ")[0] in ("new", "tutorial", "4"):
            command = f"date {datetime.fromtimestamp(time.time()):%Y.%m.%d} {command}"
        return request(writer, reader, command)

    hello = send("hello")
    if "PROTOCOL 6" not in hello:
        raise ValueError("O dispositivo não respondeu com o protocolo 6. Atualize o firmware e o terminal juntos.")
    for line in hello:
        if line.startswith("DATE_AGE_MS "):
            age_ms = int(line.split()[1])
            start = datetime.fromtimestamp(time.time() - age_ms / 1000)
            if send(f"date {start:%Y.%m.%d}") != ["OK date"]:
                raise ValueError("A placa não aceitou a data de início da partida.")
    directory = args.destino.resolve()
    interactive = sys.stdin.isatty() and sys.stdout.isatty()
    print(colored("TABULEIRO DE XADREZ", CYAN), " · ", args.port or "Simulador", sep="")
    if args.sim:
        print("Simulação: sync monta a posição inicial. Use lift e2, place e4 e Enter para confirmar.")
    print(f"Pasta dos PGNs: {directory}")
    pending = False
    last_panel = None
    receipt = ""

    def execute(command, raw=False, save_offered=True, notice="", changes_only=False):
        nonlocal pending, last_panel, receipt
        lines = send(command)
        panel = interactive and command == "status" and not raw and any(line.startswith("STATE ") for line in lines)
        offer = next((line for line in lines if line.startswith("SAVE_PENDING ")), None)
        if offer and save_offered:
            pending = not save_pending(send, offer, directory)
            if not pending:
                receipt = f"PGN gravado em {directory / ('partida-' + offer.split()[1] + '.pgn')}"
                if panel:
                    lines = send("status")
        if panel:
            # Ignore blinking indicators and intermediate lifts while a move is in flight.
            key = tuple(line.split(" frames=")[0] for line in lines
                        if line.startswith(("STATE ", "FEN ", "CPU ", "MODE ", "WHITE_NAME ", "BLACK_NAME ", "OLED", "LESSON ", "RESTORE ", "TARGET ", "CUE ", "CAPTURE", "CORRECT ", "REVIEW ")))
            key += (next((field for line in lines if line.startswith("IO ") for field in line.split() if field.startswith("pending=")), ""),)
            key += (next((line.rsplit(" ", 1)[-1] for line in lines if line.startswith("OCC ")), ""),)
            if any(line.startswith("STATE AwaitingPosition") for line in lines):
                key += tuple(line for line in lines if line.startswith("OCC "))
            if changes_only and key == last_panel and not (offer and save_offered):
                return []
            last_panel = key
            if not any(line.startswith("STATE Finished") for line in lines):
                receipt = ""
            if pending:
                notice = "PGN pendente. Use pasta CAMINHO e save."
            show_position(lines, receipt or notice)
            print()
            if any(line.startswith("STATE AwaitingPromotion ") for line in lines):
                print("[/] Digitar comando   [1] Posição   [3] PGN   [?] Ajuda")
                return lines
            playing = any(line.startswith("STATE Tracking ") for line in lines)
            automatic = any(line.startswith("CPU ") or (line.startswith("TARGET ") and "=" in line) for line in lines)
            action = "[Enter] Confirmar   " if playing and not automatic and "pending=1" not in key else ""
            print(colored(action, CYAN) + "[1] Posição   [2] Tutorial   [3] PGN   [4] Alternar modo   [6] Nomes   [?] Ajuda")
        for line in lines:
            if interactive and command == "pgn" and line in ("PGN_BEGIN", "PGN_END"):
                if line == "PGN_BEGIN":
                    print(colored("Registro da partida (PGN)", CYAN))
                continue
            if not panel and not line.startswith("SAVE_PENDING "):
                color = response_color(line)
                if not interactive or line not in HINTS:
                    print(colored(line, color))
                if line in HINTS and not (interactive and line.startswith("CONFIRM ")):
                    print(colored(HINTS[line], color))
                if not interactive and line.startswith("OCC ") and line.endswith("available=1"):
                    show_squares(line[4:])
        return lines

    def ask_names():
        print("Quem vai jogar? Pressione Enter para usar os nomes padrão no PGN.")
        for side, verb in (("Brancas", "white_name"), ("Pretas", "black_name")):
            while True:
                try:
                    name = input(f"{side}> ").strip()
                except EOFError:
                    return
                name = "".join(ch for ch in unicodedata.normalize("NFD", name) if not unicodedata.combining(ch))
                if re.fullmatch(r"[A-Za-z0-9 .'-]{0,24}", name):
                    reply = execute((verb + " " + name).rstrip())
                    if reply != ["OK name"]:
                        return
                    break
                print(colored(HINTS["ERROR PlayerName"], YELLOW))

    execute("status")  # Também recupera PGNs pendentes.
    def refresh():
        if args.sim:
            send("wait 400")
        return execute("status", changes_only=True, save_offered=not pending)

    def shortcut(key, typed):
        if typed:
            return False
        if key in "12346?":
            return True
        if key.upper() not in PROMOTION_NAMES and key not in ("\r", "\n"):
            return False
        state = send("status")
        choosing = any(line.startswith("STATE AwaitingPromotion ") for line in state)
        if choosing and key in ("\r", "\n"):
            return None
        return choosing and not any(line.startswith("CPU ") for line in state)

    while True:
        try:
            if interactive:
                command = live_command(refresh, shortcut)
            else:
                command = input(colored("xadrez> ", CYAN))
            command = command.strip()
            if command.startswith("/"):
                command = command[1:].strip()
                if not command:
                    continue
        except EOFError:
            break
        command = {"": "confirm", "1": "status", "2": "tutorial", "3": "pgn",
                   "repetir": "tutorial restart",
                   "6": "nomes", "?": "ajuda"}.get(command, command)
        if command == "tutorial":
            try:
                command = choose_lesson(interactive)
            except EOFError:
                break
            if not command:
                continue
        if command in ("sair", "exit", "quit"):
            break
        if command in ("ajuda", "help"):
            show_help()
            if args.sim or not interactive:
                execute("help")
        elif command == "nomes":
            ask_names()
            execute("status")
        elif command == "tecnico":
            execute("status", raw=True)
        elif command.startswith("pasta "):
            directory = Path(command[6:].strip()).expanduser().resolve()
            print(f"Pasta dos PGNs: {directory}. Use save para repetir.")
        elif command.split(" ", 1)[0] == "saved":
            print("A confirmação de gravação é enviada automaticamente.")
        elif command and len(command) <= 96 and command.isascii() and command.isprintable():
            reply = execute(command)
            verb = command.split()[0]
            if interactive and verb in ("confirm", "sync", "lift", "place", "observe", "interrupt", "wait",
                                        "new", "4", "tutorial", "finish", "resign", "save", "oled"):
                # A failed save leaves the path/error visible until the operator retries.
                if reply and not pending and not reply[0].startswith("ERROR"):
                    note = "" if reply[0] in ("CONFIRM VerifyCapture", "CONFIRM NoLegalMatch", "CONFIRM UnexpectedMove") else HINTS.get(reply[0], "")
                    execute("status", save_offered=False, notice=note)
        else:
            print(colored("Digite um comando ASCII com até 96 caracteres. Use ajuda.", YELLOW))

    if pending:
        message = ("PGN pendente de gravação. A sessão em RAM depende da alimentação do ESP32."
                   if args.port else "O simulador terminou com um PGN pendente.")
        print(colored(message, YELLOW, sys.stderr), file=sys.stderr)
    return int(pending)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--port", metavar="PORTA", help="porta USB, por exemplo COM9 ou /dev/ttyUSB0")
    source.add_argument("--sim", type=Path, metavar="EXECUTÁVEL", help="executável tabuleiro_sim")
    parser.add_argument("--destino", type=Path, default=Path("build/partidas"), help="pasta dos PGNs")
    args = parser.parse_args()
    try:
        with connection(args) as (writer, reader):
            return interact(writer, reader, args)
    except (OSError, RuntimeError, ValueError) as exc:
        print(colored(f"Terminal encerrado: {exc}", RED, sys.stderr), file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
