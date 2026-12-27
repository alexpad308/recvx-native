"""Compile the complete pinned Title dispatcher with a bounded host service seam."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source

ADV = [
    "Adv_BioCvTitle",
    "ResetAdvSystem",
    "AdvGetCurrentPort",
    "AdvCheckSoftReset",
    "AdvSetSoundMode",
    "RequestAdvInsideFileEx",
    "FreeAdvMemoryEx",
    "AllFreeAdvMemory",
    "CheckReadEndAdvInsideFile",
    "CheckReadEndAdvInsideFile2Ex",
    "CheckReadEndAdvInsideFile2",
    "CheckStartButton",
    "ResetFlushPlate",
    "FadeOutPlate",
    "FadeInPlate",
    "AdvTransShadowPalette",
    "CheckConnectVmDrive",
    "FindFirstVmDrive",
    "FlushPlate",
    "DisplayGameModePlate",
    "CheckButton",
    "CheckAdvScreenSaverStopKey",
    "AdvGetOkButton",
    "AdvGetCancelButton",
    "TitleCall",
]
SOUND = [
    "CallSystemSeBasic",
    "CallSystemSeEx",
    "CallSystemSe",
    "RequestReadInsideFile",
    "GetInsideFileSize",
    "GetReadFileStatus",
    "ExecFileManager",
    "SetEventVibrationMode",
    "bhReleaseFreeMemory",
]
CARD = [
    "CreateMemoryCard",
    "SetMemoryCardCurrentDirectoryAbsolute",
    "GetMcSelectPortType",
    "SetMemoryCardSelectPortState",
]


def extract(text, name):
    # Retain intervening signature comments and pointer return types verbatim.
    match = re.search(r"^[\w* \t]+\b" + name + r"\([^)]*\)[ \t]*(?://[^\n]*)?\s*\{", text, re.M)
    if not match:
        raise ValueError(name)
    depth = 0
    for token in re.finditer(
        r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|[{}]', text[match.end() - 1 :], re.S
    ):
        if token[0] == "{":
            depth += 1
        elif token[0] == "}":
            depth -= 1
            if depth == 0:
                return text[match.start() : match.end() - 1 + token.end()]
    raise ValueError("Unbalanced " + name)


def adapt_sound_bank(body):
    # A sound number is a bit field. The original signed /256 decompilation
    # rounds negative MIDI IDs toward zero in host C (bank2 becomes3).
    # Enhanced TARGET_PC uses >>8; unsigned storage makes those bank bits
    # explicit without relying on implementation-defined signed right shift.
    old = "(SeNo / 256) & 0xF"
    if body.count(old) != 1:
        raise ValueError("Sound bank extraction drift")
    return body.replace(old, "((unsigned int)SeNo >> 8) & 0xFu")


def replace_checked(body, old, new, count=1):
    """Keep portability edits bounded to reviewed pinned operands."""
    if body.count(old) != count:
        raise ValueError("Source operand drift: " + old)
    adapted = body.replace(old, new)
    if adapted.count(new) != count or adapted.replace(new, old) != body:
        raise ValueError("Source inverse drift: " + old)
    return adapted


def main():
    from project_paths import extensions_enabled
    import sys
    full = extensions_enabled()
    edition = "full" if full else "public"
    if sys.argv[1:] and sys.argv[1:] != ["--edition", edition]:
        raise ValueError("Edition changed since configuration. Reconfigure CMake.")
    layout = None
    if full:
        import runpy
        layout = runpy.run_path(str(ROOT / "native/extensions/services/title_layout.py"))
    sha = source_pin()
    if sha != PIN:
        raise ValueError("Review Title integration before updating upstream")
    parts = ['#include "title_state_host.h"']
    evidence, diffs = [], []
    for path, names in [("adv.c", ADV), ("sdfunc.c", SOUND), ("ps2_MemoryCard..c", CARD)]:
        text = source("src/ps2/veronica/prog/" + path)
        for name in names:
            original = extract(text, name)
            body = original
            change = None
            if name == "Adv_BioCvTitle":
                start = body.index("        if ((sys->ssd_flg & 0x1))")
                end = body.index("        if (ap->ExtraFlag != 0)", start)
                block = body[start:end]
                if "".join(block.split()) != "if((sys->ssd_flg&0x1)){ap->ExtraFlag=1;}":
                    raise ValueError("Battle title gate drift")
                body = replace_checked(body, block, "        ap->ExtraFlag = 1;\n\n")
                body = replace_checked(body, "ap->CursorMax[1] = 3;", "ap->CursorMax[1] = 4;")
                body = replace_checked(body, "ap->Cursor[1] = 0;", "sys->hard_story = 0;\n        ap->Cursor[1] = 0;")
                rows = 6 if layout else 5
                body = replace_checked(body, "ap->CursorMax[0] = 4;", f"ap->CursorMax[0] = {rows};")
                body = replace_checked(body, "ap->ExtraFlag = 1;", "ap->ExtraFlag = 1;\n        recvx_title_menu_reset();")
                if layout:
                    body = layout["customize"](body, replace_checked)
                change = f"{rows} rows with a deferred story control choice"
            if name == "CallSystemSeBasic":
                body = adapt_sound_bank(body)
                body = replace_checked(body, "    RequestInfo.BankNo =",
                    '    if (recvx_system_sound_control_status())\n'
                    '    {\n'
                    '        recvx_title_required("CallSystemSeBasic retained sound-control failure");\n'
                    '    }\n\n'
                    '    RequestInfo.BankNo =')
                change = "Extract encoded sound bank bits with unsigned shift; preserve negative MIDI IDs instead of signed division rounding; reject retained common sound-control failure before RequestInfo or fade writes"
            if name in ("FlushPlate", "DisplayGameModePlate"):
                old = "(unsigned int)ap->FlushCount2"
                count = 3 if name == "FlushPlate" else 1
                if body.count(old) != count:
                    raise ValueError("Menu float conversion drift")
                body = body.replace(old, "recvx_menu_fptoui(ap->FlushCount2)")
                change = "Preserve original fptoui negative-to-zero behavior; no undefined host float-to-unsigned cast"
            if name == "CheckStartButton":
                body = replace_checked(body, "Pad[temp->PortId].press",
                    "(Pad[temp->PortId].press | recvx_title_pointer_press(-1, 0))")
                change = "Allow the displayed Start plate to supply one local confirm edge"
            if name == "CheckButton":
                body = replace_checked(body, "Pad[ap->PortId].press", "menu_press", 3)
                body = replace_checked(body, "CheckAdvScreenSaverStopKey(ap->PortId);",
                    "CheckAdvScreenSaverStopKey(ap->PortId);\n"
                    "    const unsigned menu_press = Pad[ap->PortId].press | recvx_title_pointer_press(Level, Flag);")
                body = replace_checked(body, "    if ((Level == 0) && (ap->Cursor[Level] == 0) && (Flag == 0))",
                    "    if (Level == 1 && recvx_title_style_input(menu_press)) return -1;\n"
                    "    if ((Level == 0) && (ap->Cursor[Level] == 0) && (Flag == 0))")
                body = replace_checked(body, "if (ConnectFlag != 0)",
                    "if (ConnectFlag != 0 && !recvx_title_style_active())")
                # Original evaluates CursorFlag before checking cursor bounds.
                # The first condition only acts for cursor==0; short circuit
                # those scalar conditions first without reading outside a row.
                old = "(ap->CursorFlag[Level][ap->Cursor[Level]] != 0) && ((Level == 0) && (ap->Cursor[Level] == 0) && (Flag == 0))"
                new = "((Level == 0) && (ap->Cursor[Level] == 0) && (Flag == 0)) && (ap->CursorFlag[Level][ap->Cursor[Level]] != 0)"
                if body.count(old) != 2:
                    raise ValueError("Menu cursor guard drift")
                body = body.replace(old, new)
                body = replace_checked(body, "NewGameDef[3] = { 0, 1, 2 }", "NewGameDef[4] = { 0, 1, 2, 0 }")
                start = body.index("ap->AppMode = 1;", body.index("case 1:", body.index("switch (ap->ModeCommandId")))
                end = body.index("TitleCall(ap->PortId, 2);", start) + len("TitleCall(ap->PortId, 2);")
                if "sys->gm_mode = 0;" not in body[start:end]:
                    raise ValueError("New Game transition drift")
                body = replace_checked(body, body[start:end],
                    "ap->LastLevel = Level;\n                ap->NextMode = 11;\n                ap->Mode = 10;\n                CallSystemSe(0, 3);")
                body = replace_checked(body, "sys->gm_mode = NewGameDef[ap->Cursor[Level]];",
                    "ap->AppMode = 1;\n            ap->FromTitle = 0;\n            sys->hard_story = (ap->Cursor[Level] == 3);\n            sys->gm_mode = NewGameDef[(unsigned char)ap->Cursor[Level]];")
                change = "Guard cursor reads and pointer selection with the live load gate, enter source mode 11 and commit difficulty only on confirmation"
                # Keep ADV_WORK's 4x4 ABI. Options aliases the original command.
                body = replace_checked(body, "ap->AppMode = 1;\n            ap->FromTitle = 0;",
                    "if (!recvx_title_style_confirm()) break;\n            ap->AppMode = 1;\n            ap->FromTitle = 0;")
                body = replace_checked(body, "ap->CursorFlag[Level][ap->Cursor[Level]]",
                    "((Level == 0 && ap->Cursor[0] >= 4) ? 1 : ap->CursorFlag[Level][ap->Cursor[Level]])", 4)
                body = replace_checked(body, "switch (ap->ModeCommandId[ap->Cursor[Level]])",
                    layout["COMMAND"] if layout else
                    "switch (ap->Cursor[0] == 4 ? 5 : ap->ModeCommandId[(unsigned char)ap->Cursor[0]])")
                body = replace_checked(body, "0x1000, 0x1000, 0x8000", "0x1000, 0x1000, 0x1000")
                body = replace_checked(body, "0x4000, 0x4000, 0x2000", "0x4000, 0x4000, 0x4000")
                start = body.index("ap->AppMode = 1;", body.index("case 3:", body.index("switch (ap->Cursor[0]")))
                end = body.index("TitleCall(ap->PortId, 6);", start) + len("TitleCall(ap->PortId, 6);")
                start = body.rindex("case 3:", 0, start)
                body = replace_checked(body, body[start:end], """case 5:
                recvx_title_request_quit();
                break;
            case 3:
            """ + ("case 4:\n            " if layout else "") + """
                ap->LastLevel = Level;
                ap->Cursor[2] = 0;
                ap->NextMode = 14;
                ap->Mode = 10;
                CallSystemSe(0, 3);""")
                body = replace_checked(body, "sys->gm_mode = ExGameDef[ap->Cursor[Level]];", """
#ifdef RECVX_DISTRIBUTION
            if (ap->Cursor[2] != 0) {
#else
            if ((unsigned char)ap->Cursor[2] > 1u) {
#endif
                CallSystemSe(0, 1);
                break;
            }
            ap->AppMode = 1;
            ap->FromTitle = 3;
            sys->hard_story = 0;
            sys->gm_mode = ap->Cursor[2] == 1 ? 0 : ExGameDef[0];
            if (ap->Cursor[2] == 1) recvx_monitor_select_merc();""")
                start = body.index("sys->gm_mode = ap->Cursor[2] == 1 ? 0 : ExGameDef[0];")
                body = body[:start] + replace_checked(body[start:], "TitleCall(ap->PortId, 2);", "TitleCall(ap->PortId, 6);")
                change += "; Extra return 6, Battle or Mercenaries with a separate session and normal source profile"
            if name == "TitleCall":
                # A short menu confirm fits the half-fade. Keep ADV[3] and
                # the white flash paired with the other long title exits.
                old = ("    SetVolumeAdx2(0, 0); \n    \n    PlayAdx(0, ap->PatId, 3); \n    \n"
                       "    RequestAdvFade(3, GetSamurai(430)); \n    \n    ap->FlushCount = 180.0f; \n")
                body = replace_checked(body, old, """    if (ReturnCode == 6 && recvx_monitor_merc_session())
    {
        CallSystemSe(0, 3);
        RequestAdvFade(3, recvx_merc_title_fade_speed());
        ap->FlushCount = 0.0f;
    }
    else
    {
        SetVolumeAdx2(0, 0);
        PlayAdx(0, ap->PatId, 3);
        RequestAdvFade(3, GetSamurai(430));
        ap->FlushCount = 180.0f;
    }
""")
                change = "Use a short system confirm and black fade only on the Mercenaries handoff"
            if name == "DisplayGameModePlate":
                body = replace_checked(body, "    DivTbl[Cursor] = 1;", """    if (CursorMax < 1 || CursorMax > 6 || (unsigned)Cursor >= (unsigned)CursorMax)
        recvx_title_required("DisplayGameModePlate cursor");
    DivTbl[Cursor] = 1;""")
                body = replace_checked(body, "DivTbl[4] = { 2, 2, 2, 2 }", "DivTbl[6] = { 2, 2, 2, 2, 2, 2 }")
                plate = layout["PLATE"] if layout else """    if (CursorMax == 5) {
        qp[4] = qp[3];
        SetQuadPos(64.0f, 400.0f, 513.0f, 33.0f, &qp[4]);
        SetQuadUv2(0, 448.0f, 513.0f, 33.0f, 1, &qp[4]);
    }"""
                loop = "    for (i = 0; i < CursorMax; i++)"
                body = replace_checked(body, loop, plate + "\n" + loop)
                change = "Reserve the last title row for Exit"
            if name == "RequestAdvInsideFileEx":
                old = "RequestReadInsideFile(ap->PatId, InsideFileId, ap->ptr[MemoryBlockNo]);"
                if body.count(old) != 1:
                    raise ValueError("Request drift")
                body = body.replace(
                    old,
                    'if (RequestReadInsideFile(ap->PatId, InsideFileId, ap->ptr[MemoryBlockNo]) < 0)\n        recvx_title_required("RequestReadInsideFile rejected");',
                )
                change = "Check ignored read submission failure instead of proceeding with uninitialized bytes"
            warning_edits = {
                "CheckConnectVmDrive": [("{ \n    MEMORYCARDSTATE McDrive;", "{ \n    (void)param;\n    MEMORYCARDSTATE McDrive;")],
                "CallSystemSe": [("{\n    CallSystemSeEx", "{\n    (void)param;\n    CallSystemSeEx")],
                # FadeIn/OutPlate clamp FlushCount to0..255; unlike the
                # negative FlushCount2 pulse this is ordinary C truncation.
                "DisplayGameModePlate": [
                    ("Alpha = FadeRate;", "Alpha = (unsigned int)FadeRate;"),
                    ("0.5f, 1, FadeRate);", "0.5f, 1, (unsigned int)FadeRate);", 2)],
                "CheckButton": [("ap->LastLevel = Level;", "ap->LastLevel = (char)Level;", 6)],
                "CallSystemSeBasic": [
                    ("RequestInfo.ListNo = SeNo;", "RequestInfo.ListNo = (char)SeNo;"),
                    ("RequestInfo.Volume = Volume;", "RequestInfo.Volume = (char)Volume;"),
                    ("RequestInfo.FxLevel = FxLevel;", "RequestInfo.FxLevel = (char)FxLevel;")],
                "CreateMemoryCard": [
                    ('strcpy(pCard->cOpenFileName, "BASLUS-20184");',
                     '_Static_assert(sizeof(pCard->cOpenFileName) >= sizeof("BASLUS-20184"), "Card filename capacity");\n'
                     '    memcpy(pCard->cOpenFileName, "BASLUS-20184", sizeof("BASLUS-20184"));')],
            }.get(name, [])
            for edit in warning_edits:
                body = replace_checked(body, *edit)
            if warning_edits:
                change = ((change + "; ") if change else "") + (
                    "Fixed card literal copy includes NUL with capacity assertion"
                    if name == "CreateMemoryCard" else "Explicit source conversion or unused input; retain write order")
            # Trim only the host's newly adapted menu statements. Keep original
            # source bytes (including untouched whitespace) in the comparison.
            if name in ("Adv_BioCvTitle", "CheckButton", "DisplayGameModePlate"):
                markers = ("CursorMax[0] = ", "DivTbl[6]", "recvx_title_style_active()",
                           "ap->Cursor[0] >= 4", "switch (ap->Cursor[0] == ")
                body = "\n".join(line.rstrip() if any(m in line for m in markers) else line
                                 for line in body.split("\n"))
            evidence.append(
                {
                    "function": name,
                    "source_sha256": hashlib.sha256(original.encode()).hexdigest(),
                    "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                    "change": change,
                }
            )
            parts.append(body)
            diffs.extend(
                difflib.unified_diff(
                    (original + "\n").splitlines(True),
                    (body + "\n").splitlines(True),
                    fromfile=f"upstream/{name}",
                    tofile=f"host/{name}",
                )
            )
    out = WORKSPACE / "source/build/generated" / ("title_state.c" if full else "title_state-public.c")
    out.parent.mkdir(parents=True, exist_ok=True)
    types = source("include/ps2/veronica/prog/types.h")
    declarations = [
        re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", types, re.S)[0]
        for name in ["MEMORYCARDPORT", "MEMORYCARDSTATE"]
    ]
    (out.parent / "card_types.h").write_text(
        "#pragma once\n" + "\n".join(declarations) + "\n", encoding="utf-8", newline="\n"
    )
    out.write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    report = WORKSPACE / "source/build/reports/data/title_state_source.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        json.dumps({"upstream": sha, "functions": evidence}, indent=2) + "\n", encoding="utf-8"
    )
    (WORKSPACE / "source/build/reports/title_state_changes.diff").write_text("".join(diffs), encoding="utf-8")
    print(
        f"Generated {len(evidence)} Title/service bodies, {sum(e['change'] is None for e in evidence)} unchanged"
    )


if __name__ == "__main__":
    main()
