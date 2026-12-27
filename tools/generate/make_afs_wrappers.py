"""Extract selected wrappers with checked host edits; no upstream writes/audio stubs."""
from project_paths import WORKSPACE
from source_inputs import source_bytes
import hashlib
import json
from pathlib import Path
import re
import difflib

ROOT = Path(__file__).resolve().parents[2]
UP = ROOT / "deps/sources/recvx-decomp"
NAMES = [
    "CreatePartitionEx",
    "SearchAdxFSlot",
    "OpenAfsInsideFile",
    "GetAfsInsideFileSize",
    "RequestReadAfsInsideFile",
    "CheckReadEndAfsInsideFile",
    "CloseAfsInsideFile",
    "StopAfsInsideFile",
]


def main():
    source = source_bytes("src/ps2/veronica/prog/adxwrap.c").replace(b"\r\n", b"\n").decode("utf-8")
    header = source_bytes("include/ps2/veronica/prog/adxwrap.h").replace(b"\r\n", b"\n").decode("utf-8")
    decl = re.search(r"typedef struct ADXF_INFO\s*\{.*?\}\s*ADXF_INFO;", header, re.S)
    if not decl:
        raise SystemExit("ADXF_INFO declaration not found")
    parts = [
        '#include "adxf.h"\n#include "file_wrappers.h"\n#include <stdio.h>\n#include <string.h>\n'
        "#define TRUE 1\ntypedef struct RecvxAdxf ADX_FS;\n",
        decl[0],
        "\nADXF_INFO AdxFInfo[8];\n"
        "typedef struct { unsigned char *pInfoPart; unsigned int PartAreaSize, Flag; } AFS_INFO;\n"
        "AFS_INFO AfsInfo[16];\nunsigned char RDX_FILE_PARTISION[880];\n"
        "void recvx_reset_file_wrappers(void) {\n"
        "for (int i=0;i<8;i++) if(AdxFInfo[i].Flag) StopAfsInsideFile(i);\n"
        "memset(AdxFInfo,0,sizeof(AdxFInfo)); memset(AfsInfo,0,sizeof(AfsInfo)); }\n",
    ]
    evidence = []
    diffs = []
    # Ignore comments/strings when counting braces; preserve original selected text.
    token = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\{[^\S\n]*|\}', re.S)
    for name in NAMES:
        start = re.search(r"^(?:int|void)\s+" + name + r"\([^)]*\)\s*\{", source, re.M)
        if not start:
            raise SystemExit("Missing original function: " + name)
        depth = 0
        for match in token.finditer(source, start.end() - 1):
            if match[0].startswith("{"):
                depth += 1
            elif match[0] == "}":
                depth -= 1
            if depth == 0:
                # Comments before first brace cannot occur: iteration begins at it.
                body = source[start.start() : match.end()]
                break
        else:
            raise SystemExit("Unbalanced function: " + name)
        original = body
        changes = []

        def change(old, new, label, expected=1):
            nonlocal body
            if body.count(old) != expected:
                raise SystemExit(f"Source drift in {name}: {label}")
            body = body.replace(old, new)
            changes.append(label)

        if name == "OpenAfsInsideFile":
            change(
                "SlotNo = SearchAdxFSlot();",
                "SlotNo = SearchAdxFSlot();\n" "    if (SlotNo >= 8) return -1;",
                "check exhausted slot before indexing",
            )
        if name in (
            "GetAfsInsideFileSize",
            "RequestReadAfsInsideFile",
            "CheckReadEndAfsInsideFile",
            "CloseAfsInsideFile",
            "StopAfsInsideFile",
        ):
            brace = body.index("{")
            guard = "return 0;" if name.startswith(("Get", "Check")) else "return;"
            body = (
                body[: brace + 1]
                + f"\n    if ((unsigned int)SlotNo >= 8) {{ {guard} }}\n"
                + body[brace + 1 :]
            )
            changes.append("bound caller slot")
        if name == "RequestReadAfsInsideFile":
            change(
                "ADXF_ReadNw32(AdxFInfo[SlotNo].Handle, ADXF_GetFsizeSct(AdxFInfo[SlotNo].Handle), Address);",
                "int result = ADXF_ReadNw32(AdxFInfo[SlotNo].Handle, ADXF_GetFsizeSct(AdxFInfo[SlotNo].Handle), Address);",
                "capture submission failure",
            )
            change(
                "ADXPS2_Unlock();",
                "ADXPS2_Unlock();\n"
                '        if (result < 0) recvx_file_required_failure("RequestReadAfsInsideFile");',
                "explicit failure instead of endless polling",
            )
        if name == "CheckReadEndAfsInsideFile":
            change(
                "if ((AdxFInfo[SlotNo].Flag != 0)",
                "if (AdxFInfo[SlotNo].Flag && ADXF_GetStat(AdxFInfo[SlotNo].Handle) == ADXF_STAT_ERROR)\n"
                '        recvx_file_required_failure("CheckReadEndAfsInsideFile");\n'
                "    if ((AdxFInfo[SlotNo].Flag != 0)",
                "explicit terminal I/O failure",
            )
        if name == "CreatePartitionEx":
            change(
                'printf("adx load partition error!',
                'fprintf(stderr,"adx load partition error!',
                "error diagnostics use stderr",
                2,
            )
            change(
                "char chg_AfsFile[256];",
                "char chg_AfsFile[256] = {0};",
                "initialize error-path filename",
            )
            # Validate entire sentinel list before original code indexes/copies anything.
            change(
                "    int ret;",
                "    int ret;\n"
                "    if (!ap) return -1;\n"
                "    int validated = 0;\n"
                "    for (; validated < 16 && ap[validated].AfsFileName; validated++) {\n"
                "        const AFS_PATINFO *p = ap + validated;\n"
                "        if (p->PartitionId < 0 || p->PartitionId >= 16 || !p->pInfoWork ||\n"
                "            strnlen(p->AfsFileName,255) > 254) return -1;\n"
                "    }\n    if (validated == 16) return -1;",
                "validate bounded partition list and filenames",
            )
            for expr in (
                "ADXF_LoadPartitionNw(ap->PartitionId, chg_AfsFile, NULL, ap->pInfoWork);",
                'ADXF_LoadPartitionNw(17, "\\\\RDX_LNK.AFS", NULL, RDX_FILE_PARTISION);',
            ):
                change(expr, "ret = " + expr, "capture mount submission")
            # Each request is immediately followed by Unlock; distinguish by preceding text.
            import re as _re

            body, n = _re.subn(
                r"(ret = ADXF_LoadPartitionNw\([^;]+;\s*ADXPS2_Unlock\(\);)",
                r"\1\n    if (ret < 0) return -1;",
                body,
            )
            if n != 2:
                raise SystemExit("Mount unlock source drift")
            changes.append("return mount submission error after unlocking")
            body, n = _re.subn(
                r'(fprintf\(stderr,"adx load partition error![^;]+;)\s*break;',
                r"\1\n                        return -1;",
                body,
            )
            if n != 2:
                raise SystemExit("Mount error source drift")
            changes.append("never flag failed partitions mounted")
            change(
                "sceGsSyncV(0);",
                "if (!recvx_mount_service_wait(0)) { ADXF_StopPtLd(); return -1; }",
                "pump native I/O and cancellation at original waits",
                2,
            )
        parts.append(body + "\n")
        diffs.extend(
            difflib.unified_diff(
                original.splitlines(keepends=True),
                body.splitlines(keepends=True),
                fromfile="upstream/" + name,
                tofile="host/" + name,
            )
        )
        evidence.append(
            {
                "symbol": name,
                "line": source[: start.start()].count("\n") + 1,
                "sha256": hashlib.sha256(original.encode()).hexdigest(),
                "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                "portability_changes": changes,
            }
        )
    out = WORKSPACE / "source/build/generated/afs_wrappers.c"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(parts), encoding="utf-8")
    report = WORKSPACE / "source/build/reports/data/afs_wrappers.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    (WORKSPACE / "source/build/reports/afs_wrapper_changes.diff").write_text("".join(diffs), encoding="utf-8")
    report.write_text(
        json.dumps(
            {
                "source": "src/ps2/veronica/prog/adxwrap.c",
                "functions": evidence,
                "scope": "Selected original bodies with checked, documented host portability edits",
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
