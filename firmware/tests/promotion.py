from contextlib import contextmanager
from pathlib import Path
from types import SimpleNamespace
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import terminal

exe = Path(sys.argv[1])


@contextmanager
def game(scenario="start", mode=None):
    with terminal.connection(SimpleNamespace(port=None, sim=exe)) as (w, r):

        def send(c):
            return terminal.request(w, r, c)

        assert send("new " + scenario)[0].startswith("OK")
        if mode == "cpu":
            assert send("4") == ["OK mode cpu"]
        send("sync")
        yield send


def st(cmd, *fields):
    s = " ".join(cmd("status"))
    assert all(f in s for f in fields), (s, fields)
    return s


def move(cmd, f, t, capture=False):
    cmd("lift " + f)
    if capture:
        cmd("lift " + t)
    cmd("place " + t)


def enter(cmd):
    assert cmd("confirm") == ["CONFIRM Accepted"]


for scenario, side, source, target in (
    ("promotion_w", "white", "a7", "a8"),
    ("promotion_b", "black", "a2", "a1"),
    ("promotion_capture_w", "white", "a7", "b8"),
    ("promotion_capture_b", "black", "a2", "b1"),
):
    for piece in "DdTtBbCc":
        with game(scenario) as cmd:
            move(cmd, source, target, source[0] != target[0])
            st(cmd, "AwaitingPromotion", "settled=0", "plies=0")
            for old in "QqRrNn":
                assert cmd(old) == ["ERROR Command"]
            assert cmd(piece) == ["OK promote"]
            st(cmd, "settled=0", "plies=0", "promotion=" + piece.upper())
            cmd("wait 449")
            st(cmd, "plies=0")
            cmd("wait 50")
            san = dict(D="Q", T="R", B="B", C="N")[piece.upper()]
            st(cmd, "plies=1", "=" + san)
            assert "=" + san in " ".join(cmd("pgn"))
            fen = next(x.split()[1] for x in cmd("status") if x.startswith("FEN "))
            rank = fen.split("/")[8 - int(target[1])]
            cells = "".join("." * int(c) if c.isdigit() else c for c in rank)
            assert cells[ord(target[0]) - 97] == (
                san if side == "white" else san.lower()
            )
print("32 promoções antecipadas: ambas as cores, com e sem captura, 8 teclas")
with game("promotion_w") as cmd:
    move(cmd, "a7", "a8")
    cmd("wait 550")
    cmd("t")
    st(cmd, "plies=1", "last=a8=R+")
with game("promotion_w") as cmd:
    move(cmd, "a7", "a8")
    cmd("lift a8")
    cmd("t")
    cmd("wait 800")
    st(cmd, "promotion=T", "plies=0")
    cmd("place a8")
    cmd("wait 449")
    st(cmd, "plies=0")
    cmd("wait 50")
    st(cmd, "plies=1", "last=a8=R+")
with game("promotion_w") as cmd:
    move(cmd, "a7", "a8")
    cmd("d")
    cmd("lift a8")
    cmd("place a7")
    cmd("wait 550")
    st(cmd, "Tracking", "plies=0", "pending=0", "promotion=None")
    move(cmd, "a7", "a8")
    cmd("wait 550")
    st(cmd, "AwaitingPromotion", "plies=0", "promotion=None")
with game("promotion_w") as cmd:
    move(cmd, "a7", "a8")
    cmd("d")
    cmd("lift e1")
    cmd("wait 550")
    st(cmd, "promotion=None", "plies=0", "pending=0")
with game("promotion_w") as cmd:
    move(cmd, "a7", "a8")
    cmd("d")
    cmd("interrupt")
    st(cmd, "AwaitingPosition", "promotion=None", "pending=0")
    cmd("sync")
with game("promotion_w", "cpu") as cmd:
    move(cmd, "a7", "a8")
    cmd("wait 550")
    st(cmd, "AwaitingPromotion", "plies=0")
    cmd("B")
    st(cmd, "plies=1", "last=a8=B")
with game() as cmd:
    cmd("lift e2")
    assert cmd("confirm") == ["CONFIRM Incomplete"]
    cmd("raw ffff00000000f7ff")
    cmd("wait 75")
    st(cmd, "pending=0")
    cmd("place d4")
    cmd("wait 550")
    st(cmd, "green=1", "plies=0")
    enter(cmd)
    st(cmd, "last=d4")
with game() as cmd:
    move(cmd, "e2", "e5")
    assert cmd("confirm") == ["CONFIRM NoLegalMatch"]
    move(cmd, "e5", "d5")
    cmd("wait 550")
    st(cmd, "CORRECT NoLegalMatch", "red=1", "plies=0")
    move(cmd, "d5", "e4")
    cmd("wait 550")
    st(cmd, "green=1", "plies=0")
    enter(cmd)
with game("ambiguous") as cmd:
    # Victim lifted first. Replace it while lifting an unrelated friendly king.
    init = int(
        next(x for x in cmd("status") if x.startswith("OCC"))
        .split("official=")[1]
        .split()[0],
        16,
    )
    cmd("lift b1")
    assert cmd("confirm") == ["CONFIRM Incomplete"]
    fen = next(x for x in cmd("status") if x.startswith("FEN ")).split()[1]
    squares = "".join("." * int(c) if c.isdigit() else c for c in fen.replace("/", ""))
    k = squares.index("K")
    kingbit = (7 - k // 8) * 8 + k % 8
    cmd(f"raw {init ^ (1 << kingbit):016x}")
    cmd("wait 75")
    st(cmd, "pending=0", "plies=0")
with game("ambiguous") as cmd:
    init = int(
        next(x for x in cmd("status") if x.startswith("OCC"))
        .split("official=")[1]
        .split()[0],
        16,
    )
    cmd("lift b1")
    assert cmd("confirm") == ["CONFIRM Incomplete"]
    cmd(f"raw {init ^ 1:016x}")
    cmd("wait 75")
    st(cmd, "pending=1", "plies=0")
    cmd("wait 550")
    st(cmd, "last=Rxb1", "plies=1")
with game("ambiguous") as cmd:
    cmd("lift a1")
    assert cmd("confirm") == ["CONFIRM VerifyCapture"]
    cmd("lift b1")
    cmd("place b1")
    st(cmd, "CAPTURE_READY", "settled=0", "plies=0")
    cmd("wait 550")
    st(cmd, "last=Rxb1", "plies=1")
with game() as cmd:
    for f, t in [
        ("d2", "d4"),
        ("a7", "a5"),
        ("h2", "h4"),
        ("a5", "a4"),
        ("h4", "h5"),
        ("a4", "a3"),
        ("h5", "h6"),
    ]:
        move(cmd, f, t)
        enter(cmd)
    cmd("lift a3")
    assert cmd("confirm") == ["CONFIRM VerifyCapture"]
    cmd("lift b2")
    cmd("place b2")
    cmd("wait 550")
    st(cmd, "last=axb2", "plies=8")
    move(cmd, "e2", "e3")
    enter(cmd)
    assert cmd("4") == ["OK mode cpu"]
    suggestion = next(x[4:] for x in cmd("status") if x.startswith("CPU "))
    print("THC roteiro", suggestion)
    assert suggestion == "b2>a1=D"
    import io, contextlib

    panel = io.StringIO()
    with contextlib.redirect_stdout(panel):
        terminal.show_position(cmd("status"))
    assert (
        "Peça para A1 · dama" in panel.getvalue()
        and "Escolha a peça" not in panel.getvalue()
        and "pressione Enter" not in panel.getvalue()
    )

    def screen():
        lines = cmd("status")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            terminal.show_position(lines)
        txt = out.getvalue()
        assert "enter" not in txt.lower() and "escolha" not in txt.lower(), txt
        assert "Peça para A1 · dama" in txt, txt
        return lines

    cmd("lift b2")
    cmd("place b3")
    cmd("wait 550")
    assert any(x.startswith("CORRECT ") for x in screen())
    cmd("lift b3")
    cmd("lift a1")
    cmd("place a1")
    screen()
    st(cmd, "settled=0", "plies=9", "promotion=D")
    cmd("wait 550")
    st(cmd, "plies=10", "last=bxa1=Q")
    assert "bxa1=Q" in " ".join(cmd("pgn"))
print("correção B3 para A1, dama automática e PGN OK")
