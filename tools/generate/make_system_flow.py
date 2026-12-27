"""Generate pinned original system dispatch and Title caller with explicit adaptations."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


def main():
    sha = source_pin()
    if sha != PIN:
        raise ValueError("Review system flow before upstream update")
    units = [
        ("main.c", ["njUserMain"]),
        ("system.c", ["bhSysCallFirstmovie", "bhSysCallTitle", "bhSysCallOpening"]),
        ("sync.c", ["bhCheckSoftReset"]),
    ]
    parts, evidence, diffs = ['#include "system_flow_host.h"'], [], []
    for path, names in units:
        text = source("src/ps2/veronica/prog/" + path)
        for name in names:
            original = extract(text, name)
            body = original
            changes = []
            if name == "bhSysCallFirstmovie":
                if (
                    body.count("Adv_BioCvTitle()") != 1
                    or body.count("*(int*)&sys->typ_md0 = 0;") != 2
                ):
                    raise ValueError("Title caller drift")
                body = body.replace("Adv_BioCvTitle()", "recvx_capture_title_result()")
                body = body.replace("*(int*)&sys->typ_md0 = 0;", "sys->typ_md0 = sys->typ_md1 = 0;")
                changes = [
                    "Observe actual original Title result through a forwarding call",
                    "Replace two aliased 32-bit stores over two uint16 fields with field assignments",
                ]
            if name == "njUserMain":
                # Preserve the pinned 23-slot order while allowing a source
                # Game task to yield at a durable WAITING boundary. The host
                # cursor resumes the same task slot next frame; no task mask
                # or source work owner is rewritten.
                loop_lines = [
                    "    for (i = 0; i < 23; i++)",
                    "    {",
                    "        if (((sys->tk_flg & (1 << i))) && (!(sys->ts_flg & (1 << i))))",
                    "        {",
                    "            bhSysTaskJumpTab[i]();",
                    "        }",
                    "    }",
                    "",
                    "    PS2_jikken();",
                ]
                loop_pattern = r"[ \t]*\r?\n".join(
                    re.escape(line) for line in loop_lines
                )
                adapted_loop = """    const unsigned resume_slot = recvx_system_task_resume_slot();
    if (resume_slot > 22u)
    {
        recvx_title_required(\"njUserMain task resume slot\");
    }
    for (i = (int)resume_slot; i < 23; i++)
    {
        if (((sys->tk_flg & (1 << i))) && (!(sys->ts_flg & (1 << i))))
        {
            bhSysTaskJumpTab[i]();
            /* bhReturnTitle has retired the native session. The host rebuilds
             * Title before any further Monitor/sound/frame services can run. */
            if (recvx_monitor_title_handoff_ready())
            {
                recvx_system_task_set_resume_slot(0u);
                return 0;
            }
            if (recvx_system_task_waiting_latched())
            {
                recvx_system_task_set_resume_slot((unsigned)i);
                PS2_jikken();
                return 0;
            }
        }
    }
    recvx_system_task_set_resume_slot(0u);

    PS2_jikken();"""
                match = re.search(loop_pattern, body)
                if not match:
                    raise ValueError("njUserMain task loop drift")
                body = body[:match.start()] + adapted_loop + body[match.end():]
                changes.append(
                    "Persist the current task slot across a Game WAITING yield and drain PS2_jikken once before return"
                )
            parts.append(body)
            evidence.append(
                {
                    "function": name,
                    "source_sha256": hashlib.sha256(original.encode()).hexdigest(),
                    "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                    "changes": changes,
                }
            )
            diffs.extend(
                difflib.unified_diff(
                    (original + "\n").splitlines(True),
                    (body + "\n").splitlines(True),
                    fromfile=f"upstream/{name}",
                    tofile=f"host/{name}",
                )
            )
    main_source = source("src/ps2/veronica/prog/main.c")
    table = re.search(r"bhSysTaskJumpTab\[23\]\s*=\s*\{(.*?)\};", main_source, re.S)[1]
    symbols = re.findall(r"\bbhSysCall\w+", table)
    if len(symbols) != 23:
        raise ValueError("Task table drift")
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "system_flow.c").write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    # All unavailable tasks retain their original table slot and fail explicitly.
    available = {"bhSysCallFirstmovie", "bhSysCallTitle", "bhSysCallOpening"}
    runtime = ['#include "system_flow_host.h"', '#include "monitor.h"', '#include "sound_monitor.h"', '#include "screen_saver.h"', "#include <stdio.h>"]
    runtime.append(
        "static void recvx_dispatch_opening(void) { bhSysCallOpening(); recvx_opening_next_task(); }"
    )
    for name in symbols:
        if name == "bhSysCallPad":
            runtime.append(
                'static void recvx_dispatch_pad(void) { recvx_game_pad_task(); recvx_system_frame_log("Original Pad task returned: sp=0x%08x on=0x%08x press=0x%08x\\n", sys->sp_flg, sys->pad_on, sys->pad_ps); }'
            )
            continue
        if name == "bhSysCallMonitor":
            runtime.append(
                'static void recvx_dispatch_monitor(void) { if (!recvx_monitor_task_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallEvent":
            runtime.append(
                'static void recvx_dispatch_event(void) { if (!recvx_monitor_control_event()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallItemselect":
            runtime.append(
                'static void recvx_dispatch_inventory(void) { if (!recvx_monitor_inventory_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallEnding":
            runtime.append(
                'static void recvx_dispatch_ending(void) { if (!recvx_monitor_ranking_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallGameover":
            runtime.append(
                'static void recvx_dispatch_gameover(void) { if (recvx_monitor_gameover_hold()) return; if (!recvx_monitor_gameover_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallGame":
            runtime.append(
                'static void recvx_dispatch_game(void) { int result=recvx_monitor_game_tick(); if (result==RECVX_MONITOR_WAITING) recvx_system_task_waiting(); else if (!result) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallMap":
            runtime.append(
                'static void recvx_dispatch_map(void) { if (!recvx_monitor_map_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallDoordemo":
            runtime.append(
                'static void recvx_dispatch_door(void) { if (!recvx_monitor_door_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallCompEvent":
            runtime.append(
                'static void recvx_dispatch_comp_event(void) { if (!recvx_monitor_comp_event_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallOption":
            runtime.append(
                'static void recvx_dispatch_options(void) { if (!recvx_monitor_options_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallMovie":
            runtime.append(
                'static void recvx_dispatch_movie(void) { if (!recvx_monitor_movie_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name == "bhSysCallSndMonitor":
            runtime.append(
                'static void recvx_dispatch_snd_monitor(void) { if (!recvx_sound_monitor_tick()) recvx_title_required("bhSysCallSndMonitor sound-bank request"); }'
            )
            continue
        if name == "bhSysCallScreenSaver":
            runtime.append(
                'static void recvx_dispatch_screen_saver(void) { if (!recvx_screen_saver_tick()) recvx_title_required("bhSysCallScreenSaver mode"); }'
            )
            continue
        if name == "bhSysCallTypewriter":
            runtime.append(
                'static void recvx_dispatch_typewriter(void) { if (!recvx_monitor_typewriter_tick()) recvx_title_required(recvx_monitor_failure()); }'
            )
            continue
        if name not in available:
            runtime.append(f'static void {name}(void) {{ recvx_title_required("{name}"); }}')
    # Observe the production table only. The source slot order and live mask
    # reads remain; the host cursor holds later slots across a Game WAITING.
    for slot, name in enumerate(symbols):
        target = {
            "bhSysCallPad": "recvx_dispatch_pad",
            "bhSysCallOpening": "recvx_dispatch_opening",
            "bhSysCallMonitor": "recvx_dispatch_monitor",
            "bhSysCallEvent": "recvx_dispatch_event",
            "bhSysCallMovie": "recvx_dispatch_movie",
            "bhSysCallEnding": "recvx_dispatch_ending",
            "bhSysCallGameover": "recvx_dispatch_gameover",
            "bhSysCallGame": "recvx_dispatch_game",
            "bhSysCallMap": "recvx_dispatch_map",
            "bhSysCallDoordemo": "recvx_dispatch_door",
            "bhSysCallCompEvent": "recvx_dispatch_comp_event",
            "bhSysCallOption": "recvx_dispatch_options",
            "bhSysCallItemselect": "recvx_dispatch_inventory",
            "bhSysCallSndMonitor": "recvx_dispatch_snd_monitor",
            "bhSysCallScreenSaver": "recvx_dispatch_screen_saver",
            "bhSysCallTypewriter": "recvx_dispatch_typewriter",
        }.get(name, name)
        returned = (f'recvx_system_trace_task({slot}, "{name}", "return"); '
                    if name in available or name in ("bhSysCallPad", "bhSysCallMovie", "bhSysCallSndMonitor", "bhSysCallScreenSaver") else "")
        runtime.append(
            f'static void recvx_task_{slot}(void) {{ '
            f'recvx_system_trace_task({slot}, "{name}", "enter"); '
            f'{target}(); '
            + returned + '}'
        )
    runtime.append(
        "void (*bhSysTaskJumpTab[23])(void) = {"
        + ", ".join(f"recvx_task_{slot}" for slot in range(23)) + "};"
    )
    (out / "system_tasks.c").write_text("\n".join(runtime) + "\n", encoding="utf-8", newline="\n")
    # Layout-only experiment for the next real allocation boundary. Do not
    # allocate opaque 1248-byte placeholders as native objects.
    types = source("include/ps2/veronica/prog/types.h")
    declarations = []
    for name in ["O_WORK", "ML_WORK", "NJS_MDATA2_MOD", "MN_WORK", "O_WRK"]:
        declarations.append(
            re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", types, re.S)[0]
        )
    layout = """#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
typedef struct NJS_CNK_OBJECT NJS_CNK_OBJECT;
typedef struct NJS_TEXLIST NJS_TEXLIST;
typedef struct { float x,y,z; } NJS_POINT3;
typedef struct { NJS_POINT3 c; float r; } NJS_SPHERE;
typedef struct { float x,y,z; uint32_t col; } NJS_POLYGON_VTX;
typedef struct { float x,y,z,u,v; uint32_t col; } NJS_TEXTURE_VTX;
"""
    layout += "\n".join(declarations)
    layout += """
int main(void)
{
    printf("{\\"pointer\\":%zu,\\"object_size\\":%zu,\\"object_alignment\\":%zu,"
           "\\"model_size\\":%zu,\\"object_mdl\\":%zu,\\"object_matrix\\":%zu,"
           "\\"object_callback\\":%zu,\\"native_pool_bytes\\":%zu,"
           "\\"ps2_pool_bytes\\":39936,\\"element_count\\":32}\\n",
           sizeof(void*), sizeof(O_WRK), _Alignof(O_WRK), sizeof(ML_WORK),
           offsetof(O_WRK, mdl), offsetof(O_WRK, mtx), offsetof(O_WRK, func),
           sizeof(O_WRK)*32);
    return 0;
}
"""
    (out / "opening_layout.c").write_text(layout, encoding="utf-8", newline="\n")
    report = WORKSPACE / "source/build/reports/data/system_flow_source.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        json.dumps(
            {
                "upstream": sha,
                "functions": evidence,
                "task_table": symbols,
                "layout_structs": {
                    name: hashlib.sha256(body.encode()).hexdigest()
                    for name, body in zip(
                        ["O_WORK", "ML_WORK", "NJS_MDATA2_MOD", "MN_WORK", "O_WRK"], declarations
                    )
                },
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
        newline="\n",
    )
    (WORKSPACE / "source/build/reports/system_flow_changes.diff").write_text(
        "".join(diffs), encoding="utf-8", newline="\n"
    )
    print(
        "Generated 5 system bodies, 3 unchanged; complete 23-slot table with explicit required tasks"
    )


if __name__ == "__main__":
    main()
