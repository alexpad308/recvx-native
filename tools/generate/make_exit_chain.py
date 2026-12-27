"""Generate the bounded PS2 ExitGame/title-return reset seam.

The pinned source bodies are kept as the evidence anchor.  Host adaptation is
limited to the resource owner and pointer-free SYS fields that exist in the
native x64 view; PS2 arena pointers and hardware vertex-buffer state stay out
of the generated body.
"""
from project_paths import WORKSPACE
from source_inputs import source_bytes, source_pin
import difflib
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
PIN = "23bc6cb06c1b0e1093eeba0abca566dadec69a64"


def source(path):
    return source_bytes(path).replace(b"\r\n", b"\n").decode("utf-8")


def extract(text, name):
    match = re.search(r"^[\w* \t]+\b" + name + r"\([^)]*\)[ \t]*(?://[^\n]*)?\s*\{", text, re.M)
    if not match:
        raise ValueError(name)
    depth = 0
    for token in re.finditer(r"/\*.*?\*/|//[^\n]*|\"(?:\\.|[^\"\\])*\"|[{}]", text[match.end() - 1 :], re.S):
        if token[0] == "{":
            depth += 1
        elif token[0] == "}":
            depth -= 1
            if depth == 0:
                return text[match.start() : match.end() - 1 + token.end()]
    raise ValueError("Unbalanced " + name)


def main():
    if source_pin() != PIN:
        raise ValueError("Review ExitGame source before updating upstream")
    system = source("src/ps2/veronica/prog/system.c")
    originals = {name: extract(system, name) for name in ("bhReturnTitle", "bhExitGame", "bhInitSystem")}
    for name, body in originals.items():
        if name == "bhReturnTitle" and body.count("bhExitGame();") != 1:
            raise ValueError("ReturnTitle caller drift")
        if name == "bhExitGame" and not all(body.count(x) == 1 for x in ("njReleaseTextureAll();", "njGarbageTexture(tbuf, 256);", "bhInitSystem();")):
            raise ValueError("ExitGame release order drift")
        if name == "bhInitSystem" and not all(body.count(x) == 1 for x in ("bhClearVSync();", "TypewriterKeepMemory();", "bhInitVSync();")):
            raise ValueError("InitSystem reset order drift")

    # Keep ReturnTitle's source-authored flag order.  ExitGame and InitSystem
    # use the same caller/owner order but route pointer-bearing PS2 services to
    # checked host owners.  The generated report records every replacement.
    return_body = originals["bhReturnTitle"]
    return_body = return_body.replace(
        "    bhExitGame();",
        "    bhExitGame();\n    if (!recvx_exit_chain_ok()) return;",
        1,
    )
    exit_body = originals["bhExitGame"]
    exit_body = exit_body.replace(
        "void bhExitGame()\n{",
        "void bhExitGame()\n{\n    if (recvx_exit_chain_failed) return;",
        1,
    )
    exit_body = exit_body.replace(
        "        njWaitVSync();\n        njWaitVSync();\n        njWaitVSync();",
        "        if (!recvx_exit_chain_wait(3u)) return;",
    ).replace("        njWaitVSync();", "        if (!recvx_exit_chain_wait(1u)) return;", 1)
    exit_body = exit_body.replace("bhChangeHWSetting();", "if (!recvx_exit_chain_change_hw()) return;")
    exit_body = exit_body.replace("    njReleaseTextureAll();", "    if (!recvx_exit_chain_retire()) return;")
    exit_body = exit_body.replace("    njGarbageTexture(tbuf, 256);", "    /* recvx_exit_chain_retire performs the source list release and garbage-ring collection. */")
    init_body = """void bhInitSystem()
{
    /* Source bhClearVSync/npSetMemory clears the scheduler prefix. Pointer-
     * bearing PS2 work and hardware vertex buffers have separate native owners. */
    sys->ss_flg &= ~0x40440u;
    sys->tk_flg = 0;
    sys->ts_flg = 0;
    sys->memp = sys->mempb;
    sys->loop_ct = 1;
    sys->p1per = NULL;
    sys->pt_flg = ~0u;
    sys->sp_flg = ~0u;
    sys->ss_flg &= ~0x300u;
    sys->ef_pbnk = 32;
    sys->ef_slow = 0; /* Original bhInitSystem memory clear includes guest0x22248. */
    njClipZ(-2.0f, -20000.0f);
    sys->fog_cngct = (sys->ss_flg & 0x2u) ? 3 : 2;
    sys->pause_button = 0;
    sys->now_load_display = 0;
    recvx_system_trace_required("bhInitSystem host reset prefix accepted");
}"""
    parts = [
        '#include "versions/ps2/runtime/exit_chain.h"',
        '#include "versions/ps2/runtime/title_state.h"',
        '#include "versions/ps2/runtime/monitor.h"',
        '#include "versions/ps2/runtime/opening_host.h"',
        '#include "versions/ps2/runtime/system_flow.h"',
        '#include <stddef.h>',
        '#include <stdio.h>',
        """
static int recvx_exit_chain_wait(unsigned count)
{
    for (unsigned i = 0; i < count; ++i) njWaitVSync();
    return 1;
}
static int recvx_exit_chain_failed;
static int recvx_exit_chain_ok(void)
{
    return !recvx_exit_chain_failed;
}
static int recvx_exit_chain_change_hw(void)
{
    /* No native vertex-buffer device owner is evidenced for this path yet. */
    recvx_title_required("bhChangeHWSetting device vertex-buffer owner");
}
static int recvx_exit_chain_retire(void)
{
    /* Monitor is the sole owner of actor/effect/room/system texture borrowers;
     * its failure prefix remains live and blocks replay. */
    if (!recvx_monitor_detach()) {
        recvx_exit_chain_failed = 1;
        fprintf(stderr, "ExitGame retirement rejected: boundary=session.resource-retirement reason=%s partial_writes=retained\\n",
                recvx_monitor_failure() ? recvx_monitor_failure() : "unknown");
        return 0;
    }
    return 1;
}
""",
        return_body,
        exit_body,
        init_body,
    ]
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "exit_chain.c").write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    rows = []
    for name, body in originals.items():
        generated = {"bhReturnTitle": return_body, "bhExitGame": exit_body, "bhInitSystem": init_body}[name]
        rows.append({
            "function": name,
            "source_file": "system.c",
            "source_sha256": hashlib.sha256(body.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(generated.encode()).hexdigest(),
            "complete": name == "bhReturnTitle",
            "partial": name != "bhReturnTitle",
            "caller_owner": {
                "bhReturnTitle": "game_pad/event/gameover/ranking callers -> bhExitGame -> title task flags",
                "bhExitGame": "bhReturnTitle and room/system return callers -> Monitor retirement owner",
                "bhInitSystem": "bhExitGame and system task init -> pointer-free RecvxTitleSystem prefix",
            }[name],
            "adaptation": "source flag/order retained" if name == "bhReturnTitle" else "PS2 wait/release/arena/hardware services routed to checked host seams",
            "remaining": "device completion/back-color hardware proof and full PS2 SYS pointer span remain open",
        })
    (WORKSPACE / "source/build/reports/data/exit_chain_source.json").write_text(
        json.dumps({"upstream": PIN, "functions": rows}, indent=2) + "\n", encoding="utf-8", newline="\n"
    )
    diff = []
    for name, body in originals.items():
        generated = {"bhReturnTitle": return_body, "bhExitGame": exit_body, "bhInitSystem": init_body}[name]
        diff.extend(difflib.unified_diff((body + "\n").splitlines(True), (generated + "\n").splitlines(True), fromfile=f"upstream/{name}", tofile=f"host/{name}"))
    (WORKSPACE / "source/build/reports/exit_chain_changes.diff").write_text("".join(diff), encoding="utf-8", newline="\n")
    print("Generated ExitGame/title-return chain: 1 complete body, 2 partial bodies")


if __name__ == "__main__":
    main()
