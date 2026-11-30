"""Integração do terminal com o executável atual; inclui falhas de publicação."""

import builtins
import contextlib
from datetime import datetime
import io
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch
import zlib

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / "firmware"))
import terminal

sim = Path(sys.argv[1])
with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    blocked = folder / "bloqueado"
    blocked.write_bytes(b"preservado")
    target = folder / "Partidas com espacos"
    moves = [
        "sync",
        "lift f2",
        "place f3",
        "",
        "lift e7",
        "place e5",
        "confirm",
        "lift g2",
        "place g4",
        "confirm",
        "lift d8",
        "place h4",
        "confirm",
    ]
    commands = (
        moves
        + ["new", "pgn", f"pasta {target}", "save", "save", "new"]
        + moves
        + ["status", "sair"]
    )
    run = subprocess.run(
        [
            sys.executable,
            "-X",
            "utf8",
            str(root / "firmware/terminal.py"),
            "--sim",
            str(sim),
            "--destino",
            str(blocked),
        ],
        input="\n".join(commands) + "\n",
        text=True,
        encoding="utf8",
        capture_output=True,
        check=True,
        timeout=15,
    )
    assert all(
        s in run.stdout
        for s in ("ERROR SavePending", "Falha ao salvar", "Checkmate", "saved=1")
    )
    files = list(target.glob("*.pgn"))
    assert len(files) == 2 and files[0].read_bytes() == files[1].read_bytes()
    data = files[0].read_text(encoding="utf8")
    assert '[Site "UTFPR-CP"]' in data and '[Round "?"]' in data
    assert '[White "Jogador 1"]' in data and '[Black "Jogador 2"]' in data
    assert '[Event "Partida local"]' in data and '[Result "0-1"]' in data
    assert files[0].read_bytes().endswith(b"1. f3 e5 2. g4 Qh4# 0-1\n\n")
    assert blocked.read_bytes() == b"preservado" and not list(target.glob("*.tmp"))
    print("Mate, falha de escrita, nova pasta, retry e duas partidas identicas: OK")

    # Um cliente perde a conexão entre publicação e ACK, sem reset do tabuleiro.
    args = SimpleNamespace(sim=sim, port=None, destino=target)
    with terminal.connection(args) as (writer, reader):

        def send(cmd):
            return terminal.request(writer, reader, cmd)

        msg = send("new stalemate")[-1].split()
        _, game_id, size, checksum = msg
        assert send("saved stale") == ["ERROR Session"]
        assert send("pgn stale") == ["ERROR Session"]
        payload = ("\n".join(send("pgn " + game_id)[1:-1]) + "\n").encode()
        assert len(payload) == int(size) and zlib.crc32(payload) == int(checksum)
        path = terminal.archive(target, game_id, payload)
        try:
            terminal.archive(target, game_id, payload + b"other")
            raise AssertionError("colisão foi aceita")
        except FileExistsError:
            pass
        assert path.read_bytes() == payload
        with (
            patch.object(builtins, "input", side_effect=["sair"]),
            contextlib.redirect_stdout(io.StringIO()),
        ):
            assert terminal.interact(writer, reader, args) == 0
        assert (
            "saved=1" in " ".join(send("status"))
            and len(list(target.glob("*.pgn"))) == 3
        )
        assert send("save") == ["OK saved"]
    print("ACK incorreto, reconexao, idempotencia e arquivo preexistente: OK")

    with terminal.connection(args) as (writer, reader):
        def command(line):
            return terminal.request(writer, reader, line)

        def header():
            return dict(line[1:-2].split(' "', 1) for line in command("pgn") if line.startswith("["))

        def terminal_session(commands, connected_at):
            with (
                patch.object(builtins, "input", side_effect=commands + ["sair"]),
                patch.object(terminal.time, "time", return_value=connected_at.timestamp()),
                contextlib.redirect_stdout(io.StringIO()),
            ):
                assert terminal.interact(writer, reader, args) == 0

        # First connection one minute after midnight to a two-minute-old game.
        command("wait 60000")
        command("wait 60000")
        terminal_session([], datetime(2028, 3, 1, 0, 1))
        assert header()["Date"] == "2028.02.29"
        terminal_session([], datetime(2028, 3, 8))
        assert header()["Date"] == "2028.02.29"
        for invalid in ("2026.02.29", "2028.04.31", "0000.01.01", "2028.00.31", "????.??.??"):
            assert command("date " + invalid + " new") == ["ERROR Date"]
        assert header()["Date"] == "2028.02.29"

        command("white_name Ana")
        command("black_name Bia")
        command("sync")
        for cmd in ("lift e2", "place e4", "confirm", "lift e7", "place e5", "confirm"):
            command(cmd)
        command("4")
        assert header()["Event"] == "Partida local" and header()["Black"] == "Bia"
        for cmd in ("lift g1", "place f3", "confirm"):
            command(cmd)
        source, target_sq = next(line[4:].split(">") for line in command("status") if line.startswith("CPU "))
        for cmd in ("lift " + source, "place " + target_sq, "wait 550"):
            command(cmd)
        tags = header()
        assert tags["Event"] == "Partida mista" and tags["White"] == "Ana"
        assert tags["Black"] == "Bia:Máquina (THC)" and tags["Date"] == "2028.02.29"
        offer = command("resign white")[-1]
        frozen = command("pgn")
        assert header()["Result"] == "0-1"
        command("4")
        assert command("black_name Outra") == ["ERROR GameFinished"]
        assert command("date 2028.03.08") == ["ERROR Date"] and command("pgn") == frozen
        assert terminal.save_pending(command, offer, target)
        assert (target / ("partida-" + offer.split()[1] + ".pgn")).read_bytes() == (
            "\n".join(frozen[1:-1]) + "\n"
        ).encode("utf8")

        command("date 2028.03.02 new")
        command("4")
        assert header()["Event"] == "Partida contra a máquina" and header()["Black"] == "Máquina (THC)"
        command("black_name Bia")
        for cmd in ("sync", "lift e2", "place e4", "confirm"):
            command(cmd)
        source, target_sq = next(line[4:].split(">") for line in command("status") if line.startswith("CPU "))
        for cmd in ("lift " + source, "place " + target_sq, "wait 550", "4"):
            command(cmd)
        assert header()["Black"] == "Máquina (THC)" and header()["Event"] == "Partida contra a máquina"
        assert terminal.save_pending(command, command("finish")[-1], target)

        terminal_session(["tutorial promocao"], datetime(2028, 3, 2))
        assert header()["Event"] == "Tutorial - PROMOCAO" and header()["Date"] == "2028.03.02"
        command("date 2028.03.03 tutorial restart")
        assert header()["Date"] == "2028.03.03"
        command("date 2028.03.04 4")  # Leaving a tutorial opens a new match.
        assert header()["Date"] == "2028.03.04" and header()["Black"] == "Máquina (THC)"
        command("date 2028.03.05 4")
        assert header()["Date"] == "2028.03.04" and header()["Black"] == "Jogador 2"
        assert command("date 2028.03.06 new stalemate")[-1].startswith("SAVE_PENDING ")
        assert header()["Date"] == "2028.03.06" and header()["Result"] == "1/2-1/2"
    print("Cabeçalhos, participantes reais, virada de dia, reconexão e CRC: OK")

    def bad_frame(cmd_writer, cmd_reader, cmd):
        if cmd == "hello":
            return ["PROTOCOL 6"]
        if cmd == "status":
            return [" ".join(msg)]
        if cmd.startswith("pgn "):
            return [
                "PGN_BEGIN",
                payload.replace(b"1/2", b"1.2").decode().rstrip("\n"),
                "",
                "PGN_END",
            ]
        raise AssertionError(cmd)

    with (
        patch.object(terminal, "request", bad_frame),
        patch.object(builtins, "input", return_value="sair"),
    ):
        output = io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            assert terminal.interact(None, None, args) == 1
        assert "CRC" in output.getvalue()
    with patch.object(terminal.os, "fsync", side_effect=OSError("disk full")):
        try:
            terminal.archive(target, "incompleto", payload)
            raise AssertionError("falha de fsync foi ignorada")
        except OSError:
            pass
    assert not list(target.glob("*.tmp")) and not list(target.glob("*incompleto*"))
    print("CRC e falha durante gravacao antes de publicar: OK")
