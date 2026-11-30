"""Exercise the interactive key reader with the real simulator, without a TTY."""

from contextlib import contextmanager, redirect_stdout
from io import StringIO
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import terminal


class Screen(StringIO):
    def isatty(self):
        return True


@contextmanager
def keys():
    yield lambda: next(sequence)


args = SimpleNamespace(sim=Path(sys.argv[1]), port=None, destino=Path("."))
with terminal.connection(args) as (writer, reader):
    request = terminal.request

    def send(command):
        return request(writer, reader, command)

    for command in ("tutorial promocao", "sync", "lift a7", "place a8"):
        assert send(command)[0].startswith("OK")
    assert send("status")[0].startswith("STATE AwaitingPromotion")
    sent = []

    def trace(w, r, command):
        sent.append(command)
        return request(w, r, command)

    sequence = iter("/tecnico\r3/status\rpgn\r?\rtwait 600\rsair\r")
    screen = Screen()
    with (
        patch.object(terminal, "console_keys", keys),
        patch.object(terminal, "request", trace),
        patch.object(sys.stdin, "isatty", return_value=True),
        redirect_stdout(screen),
    ):
        assert terminal.interact(writer, reader, args) == 0
    assert "FEN " in screen.getvalue()
    assert sent.count("pgn") == 2
    assert [s for s in sent if s.upper() in terminal.PROMOTION_NAMES] == ["t"]
    assert "confirm" not in sent
    assert "last=a8=R+" in " ".join(send("status"))
    sequence = iter("44sair\r")
    with (
        patch.object(terminal, "console_keys", keys),
        patch.object(terminal, "request", trace),
        patch.object(sys.stdin, "isatty", return_value=True),
        redirect_stdout(screen),
    ):
        assert terminal.interact(writer, reader, args) == 0
    assert sum(cmd.startswith("date ") and cmd.endswith(" 4") for cmd in sent) == 2 and "MODE local" in send("status")
