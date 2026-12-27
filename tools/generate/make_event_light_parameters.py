"""Adopt the pinned event light-parameter family over existing task/room owners."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


def main():
    if source_pin() != PIN:
        raise ValueError("Review event light family before changing the PS2 pin")
    original = source("src/ps2/veronica/prog/event.c")
    bodies, evidence, patches = [], [], []
    for name in ("bhLightParameterCSet", "bhLightParameterStart", "bhLightParameterSet"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static unsigned int source_" + name +
            "(const unsigned char **cursor, RecvxEventTask *task, RecvxRoomLightView *light)")
        new = new.replace("{", "{\n    (void)task; (void)light;", 1)
        new = new.replace("bhScePtr", "(*cursor)")
        new = new.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
        new = new.replace("bhCetask->e_lgt", "task->light_points")
        new = new.replace("bhCetask->cnt2", "task->loop_count2")
        new = new.replace("bhCetask->cnt3", "task->loop_count3")
        new = new.replace("LGT_WORK* lp;", "RecvxRoomLightView* lp;")
        new = new.replace("&rom->lgtp[v0]", "light").replace("&rom->evlp[v0]", "light")
        # Index and bank are admitted by the caller before borrowing this owner.
        new = new.replace("v0 = *(*cursor);", "v0 = *(*cursor);\n    (void)v0;")
        new = new.replace("lp->nr", "lp->near_range").replace("lp->fr", "lp->far_range")
        new = new.replace("njLinear", "event_light_linear")
        bodies.append(new)
        evidence.append({"function": name, "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                         "generated_sha256": hashlib.sha256(new.encode()).hexdigest()})
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_light_parameters.inc:" + name))
    math = '''/* ps2_NaMath.c::njLinear: separate subtract/multiply/add, no clamp.
 * PS2 VU instructions use two contiguous xyz vectors; attr is unused. */
static void event_light_linear(const float *input, float *output, const void *attr, float frame)
{
    (void)attr;
    for (unsigned i=0;i<3;++i) {
        const float difference=input[3+i]-input[i];
        const float scaled=difference*frame;
        output[i]=scaled+input[i];
    }
}
'''
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text() + "*/\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "event_light_parameters.inc").write_text(notice + math + "\n".join(bodies), encoding="utf-8")
    (out / "event_light_parameters.patch").write_text("".join(patches), encoding="utf-8")
    (out / "event_light_parameters.json").write_text(json.dumps({"upstream": PIN,
        "functions": evidence, "state": "direct existing RecvxEventTask/RecvxRoomLightView pointers; no retained projection",
        "math_source_sha256": hashlib.sha256(extract(source("src/ps2/veronica/prog/ps2_NaMath.c"), "njLinear").encode()).hexdigest()}, indent=2) + "\n")

    # Gameplay reset spine; legacy LIGHT pointer/device tail is not imported.
    init=extract(source("src/ps2/veronica/prog/light.c"),"bhInitLight")
    old=init[init.index("    LGT_WORK* lp;"):init.index("        lp->light = NULL;")].rstrip()
    replacements=[("LGT_WORK* lp;","RecvxRoomLightView* lp;"),
        ("int i;","unsigned int i;"),("rom->lgtp","room->lights"),
        ("rom->lgt_n","room->light_count"),("lp->flg","lp->flags"),("~0x2","~0x2u")]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError("Light initialization source drift: "+before)
        new=new.replace(before,after)
    prefix="static void source_bhInitLightRuntime(RecvxRoomRuntimeView *room)\n{\n"
    suffix="\n    }\n}"
    body=prefix+new+suffix
    (out / "room_light_init.inc").write_text(notice+body+"\n",encoding="utf-8")
    (out / "room_light_init.patch").write_text("".join(difflib.unified_diff(
        old.splitlines(True),body.splitlines(True),fromfile="light.c:bhInitLight.gameplay-reset",
        tofile="room_light_init.inc:source_bhInitLightRuntime")),encoding="utf-8")
    (out / "room_light_init.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhInitLight.gameplay-reset","source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_slice_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,
        "scope":"original ordinary-light flag/mode/counter reset; legacy LIGHT pointer tail excluded; no complete function claim",
        "owner":"same room lights; event lights and authored work parameters retained"}]},indent=2)+"\n",encoding="utf-8")


if __name__ == "__main__":
    main()
