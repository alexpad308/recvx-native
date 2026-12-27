"""Extract pinned CRI floating ADX decoder bodies, without editing upstream."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source, replace_checked
from make_title_state import extract
import difflib


def main():
    sha = source_pin()
    if sha != PIN:
        raise ValueError("Review ADX decoder before updating upstream")
    prefix = "src/cri/mwlib/ee/lib/libadxe/"
    bodies = []
    evidence = []
    adapted = []
    for file, name in [
        ("adx_dcd.c", "ADX_GetCoefficient"),
        ("adx_dcd3.c", "ADX_DecodeSteFloatAsSte"),
    ]:
        body = extract(source(prefix + file), name)
        source_sha256 = hashlib.sha256(body.encode()).hexdigest()
        if name == "ADX_GetCoefficient":
            # Round only at the original float math calls and final Sint16 stores.
            conversions = [
                ("cosf((PI_2 * cof) / sfreq)", "cosf((Float32)((PI_2 * cof) / sfreq))", 1),
                ("sqrtf((val1 + val2) * (val1 - val2))",
                 "sqrtf((Float32)((val1 + val2) * (val1 - val2)))", 1),
                ("*k0 = (2 * r) * 4096;", "*k0 = (Sint16)((2 * r) * 4096);", 1),
                ("*k1 = (-r * r) * 4096;", "*k1 = (Sint16)((-r * r) * 4096);", 1),
            ]
        else:
            # EE CVT.W.S saturates out-of-range fixed-point samples before
            # the original arithmetic shift. Preserve the float predictor.
            conversions = [
                ("dt16 = d0_l;", "dt16 = adx_ee_cvt_w(d0_l);", 2),
                ("dt16 = d0_r;", "dt16 = adx_ee_cvt_w(d0_r);", 2),
            ]
            conversions += [(f"(Sint32)d{delay}_{channel} >> 16",
                             f"adx_ee_cvt_w(d{delay}_{channel}) >> 16", 1)
                            for channel in ("l", "r") for delay in (0, 1)]
            # A signed 16-bit delay scaled by 2^16 and gains 1..8192 are exact in Float32.
            conversions += [
                (f"= dly_{channel}[{delay}] * 65536;", f"= (Float32)(dly_{channel}[{delay}] * 65536);", 1)
                for channel in ("l", "r") for delay in (0, 1)
            ] + [
                ("= (code & 0x1FFF) + 1;", "= (Float32)((code & 0x1FFF) + 1);", 2),
            ]
        source_body = body
        for before, after, count in conversions:
            body = replace_checked(body, before, after, count)
        restored = body
        for before, after, count in reversed(conversions):
            restored = replace_checked(restored, after, before, count)
        if restored != source_body:
            raise ValueError("ADX inverse conversion drift: " + name)
        adapted.append({"name": name, "source_sha256": source_sha256,
                        "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                        "inverse_matches_source": True, "conversions": conversions})
        bodies.append(body)
    tables = source(prefix + "adx_qtbl.c")
    for name in ["AdxQtblFloat0", "AdxQtblFloat1"]:
        body = re.search(r"const Float32 " + name + r"\[256\]\s*=\s*\{.*?\};", tables, re.S)[0]
        bodies.insert(0, body)
        evidence.append({"name": name, "sha256": hashlib.sha256(body.encode()).hexdigest()})
    header = """#include "adx_original.h"
#include <math.h>
typedef int8_t Sint8;
typedef uint8_t Uint8;
typedef int16_t Sint16;
typedef uint16_t Uint16;
typedef int32_t Sint32;
typedef float Float32;
#define PI_2 (3.14159265 * 2)
#define BSWAP_U16EX(x) ((uint16_t)(((uint16_t)(x) >> 8) | ((uint16_t)(x) << 8)))

static Sint32 adx_ee_cvt_w(Float32 value)
{
    if (value >= -2147483648.0f && value < 2147483648.0f)
        return (Sint32)value;
    return signbit(value) ? INT32_MIN : INT32_MAX;
}
"""
    out = WORKSPACE / "source/build/generated/adx_decoder.c"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(header + "\n\n".join(bodies) + "\n", encoding="utf-8", newline="\n")
    report = WORKSPACE / "source/build/reports/data/adx_decoder_source.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        json.dumps({"upstream": sha, "unchanged": evidence, "adapted": adapted}, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    # Original ADX control family. Native opaque handles never overlay PS2 data.
    layout = re.search(r"typedef struct ADXT_INFO\s*\{.*?\} ADXT_INFO;",
                       source("include/ps2/veronica/prog/adxwrap.h"), re.S)[0]
    layout = layout.replace("ADX_TALK*", "void*").replace("ADXT_INFO", "RecvxAdxSourceState")
    # Upstream annotations describe the PS2's 32-bit ABI, not this host owner.
    layout = re.sub(r"//[^\n]*", "", layout)
    layout = "/* Native work owner: PS2 original=64 bytes; x64=72 bytes.\n * This structure is never read from disk or overlaid on PS2 memory. */\n" + layout
    declarations = '''
void recvx_adx_source_request(RecvxAdxSourceState *states, int SlotNo, int Func, int Timer, int FirstVolume);
void recvx_adx_source_request_ex(RecvxAdxSourceState *states, int SlotNo, int StartVol, int LastVol, int Frame);
int recvx_adx_source_tick(RecvxAdxSourceState *states, unsigned *stop_mask);
'''
    notice = "/* Generated from AshfordFamily/recvx-decomp " + PIN + ".\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    generated = WORKSPACE / "source/build/generated"
    (generated / "adx_fade_source.h").write_text(notice + '#pragma once\n#ifdef __cplusplus\nextern "C" {\n#endif\n' +
        layout + declarations + '\n#ifdef __cplusplus\n}\n#endif\n', encoding="utf-8", newline="\n")
    adx = source("src/ps2/veronica/prog/adxwrap.c")
    parts, receipts, diffs = [], [], []
    for name, signature in [
        ("RequestAdxFadeFunction2", "void recvx_adx_source_request(RecvxAdxSourceState *AdxTInfo, int SlotNo, int Func, int Timer, int FirstVolume)"),
        ("RequestAdxFadeFunctionEx", "void recvx_adx_source_request_ex(RecvxAdxSourceState *AdxTInfo, int SlotNo, int StartVol, int LastVol, int Frame)"),
        ("ExecAdxFadeManager", "int recvx_adx_source_tick(RecvxAdxSourceState *AdxTInfo, unsigned *stop_mask)")]:
        old = extract(adx, name)
        new = signature + old[old.index("\n{"):]
        new = new.replace("ADXT_INFO*", "RecvxAdxSourceState*")
        if name == "RequestAdxFadeFunction2":
            new = replace_checked(new, "tp->Volume = FirstVolume;", "tp->Volume = (float)FirstVolume;")
        elif name == "RequestAdxFadeFunctionEx":
            # The -1 sentinel resumes from the current volume truncated toward zero.
            new = replace_checked(new, "StartVol = tp->Volume;", "StartVol = (int)tp->Volume;")
            new = replace_checked(new, "tp->Volume = StartVol;", "tp->Volume = (float)StartVol;")
            new = replace_checked(new, "tp->VolLast = LastVol;", "tp->VolLast = (float)LastVol;")
        # Capture source output intent on staged state. The host submits it once,
        # then commits the source work; it does not run a second fade machine.
        new = new.replace("StopAdx(i);", "*stop_mask |= 1u << i;")
        new = new.replace("SetVolumeAdx2(i, tp->Volume);", "/* Volume output is tp->Volume; consumed by host after this pass. */")
        new = new.replace("SetPanAdx2(i, 0, tp->Pan);", "/* Pan output is tp->Pan; unsupported by current callers. */")
        parts.append(new)
        receipts.append({"name": name, "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                         "generated_sha256": hashlib.sha256(new.encode()).hexdigest()})
        diffs.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True), fromfile="upstream/"+name, tofile="native/"+name))
    (generated / "adx_fade_source.c").write_text(notice + '#include "adx_fade_source.h"\n' + "\n\n".join(parts), encoding="utf-8", newline="\n")
    (WORKSPACE / "source/build/reports/data/adx_fade_source.json").write_text(json.dumps({"upstream": PIN, "functions": receipts}, indent=2)+"\n", encoding="utf-8", newline="\n")
    (WORKSPACE / "source/build/reports/data/adx_fade_portability.diff").write_text("".join(diffs), encoding="utf-8", newline="\n")
    print("Generated 2 CRI ADX bodies with explicit numeric and EE conversions and 2 unchanged coefficient tables")


if __name__ == "__main__":
    main()
