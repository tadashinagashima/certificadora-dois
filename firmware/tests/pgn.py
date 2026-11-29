"""Integração do terminal com o executável atual; inclui falhas de publicação."""

import builtins
import contextlib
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

    def bad_frame(cmd_writer, cmd_reader, cmd):
        if cmd == "hello":
            return ["PROTOCOL 4"]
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
