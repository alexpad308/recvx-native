"""Extract pinned original game-sound reset and MIDI control state bodies."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract, adapt_sound_bank, replace_checked



def adapt_complete_footstep(old):
    """Adapt the whole controller; checked services preserve accepted prefixes."""
    replacements = [
        ("void CallPlayerFootStepSeEx(int FloorType, int Type, int Flag, int Id, NJS_POINT3* pPos)",
         "int recvx_source_player_footstep(RecvxGameSoundContext *sound,int FloorType,int Type,int Flag,int Id,const float pPos[3])", 1),
        ("Get3DSoundParameter(&CameraPos, pPos, &RequestInfo.Pan, &RequestInfo.Volume, &Distance, 0);",
         "if (recvx_game_sound_footstep_spatial(sound,pPos,&RequestInfo.Pan,&RequestInfo.Volume,&Distance)) return -2;", 1),
        ("SetSyukanModeSoundParam();",
         "if (sound->game_flags & 0x01000000u) {\n"
         "        RequestInfo.Volume = 0;\n"
         "        RequestInfo.VolumeDelayTime = 0;\n"
         "        RequestInfo.Pan = 0;\n"
         "        RequestInfo.PanDelayTime = 0;\n"
         "    }", 1),
        ("xPan = RequestInfo.Pan;", "sound->footstep_pan = RequestInfo.Pan;", 1),
        ("xVol = RequestInfo.Volume;", "sound->footstep_volume = RequestInfo.Volume;", 1),
        ("xAng = AngBak;", "sound->footstep_angle = sound->spatial_angle;", 1),
        ("GetPlayerActionSeSlotNo(Type, Id)",
         # Both EE builds leave AngBak in v0 when the RM2040 alias passes
         # disabled type 0x9e. Never index past the 20 real SE flags.
         "(Type == 0x9e && !Flag && !Id ? (unsigned)sound->footstep_angle : "
         "(unsigned)recvx_source_action_slot(Type,Id,sound->footstep_switch))", 1),
        ("rand()", "recvx_game_sound_footstep_rand(sound)", 2),
        # Only the final volume adjustment is reached by a disabled request.
        ("if (!(GsSlotInfoSe[RequestInfo.SlotNo].Flag & 0x2)) ",
         "if (RequestInfo.SlotNo >= 20u || !(GsSlotInfoSe[RequestInfo.SlotNo] & 2u))", 1),
        ("if ((GsSlotInfoSe[RequestInfo.SlotNo].Flag &", "if ((GsSlotInfoSe[RequestInfo.SlotNo] &", 2),
        ("RequestInfo.ListNo = FloorType;", "RequestInfo.ListNo = (char)(uint8_t)FloorType;", 1),
        ("RequestInfo.Volume += Room_SoundEnv.VolPlayerAction;",
         "RequestInfo.Volume = (char)(uint8_t)((int)RequestInfo.Volume + (int)Room_SoundEnv.VolPlayerAction);", 1),
        ("ExPlaySe(&RequestInfo);",
         # The disabled alias has ListNo, all three delays and FxInput -1.
         # Neither SeInfo registration state performs a device operation.
         "if (Type == 0x9e && !Flag && !Id && RequestInfo.SlotNo >= 20u) {\n"
         "        if (RequestInfo.SlotNo >= 360u || RequestInfo.ListNo != -1 ||\n"
         "            RequestInfo.PanDelayTime != -1 || RequestInfo.VolumeDelayTime != -1 ||\n"
         "            RequestInfo.PitchDelayTime != -1 || RequestInfo.FxInput != -1) return -2;\n"
         "        return 0; /* No addressable SE port, no control or play requested. */\n"
         "    }\n"
         "    return recvx_game_sound_footstep_submit(sound,&RequestInfo);", 1),
    ]
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError("Complete footstep source operand drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after, count in reversed(replacements):
        if inverse.count(after) != count:
            raise ValueError("Complete footstep inverse operand drift: " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Complete footstep body inverse differs")
    return new, replacements



def adapt_complete_weapon(old):
    """Retain the whole source gate/slot/request order on the live sound owner."""
    replacements = [
        ("void CallPlayerWeaponSeEx(NJS_POINT3* pPos, int SeNo, int SlotNo)",
         "int recvx_source_player_weapon(RecvxGameSoundContext *sound,const float pPos[3],int SeNo,int SlotNo,unsigned request_flag)", 1),
        ("SpqFileReadRequestFlag != 2", "request_flag != 2u", 1),
        ("NeoSlotNo = (SeNo & 0xFFFF00FF) | 0x100;",
         "NeoSlotNo = (int)(((uint32_t)SeNo & 0xFFFF00FFu) | 0x100u);", 1),
        ("WeaponSeSlotSwitch", "sound->weapon_switch", 3),
        ("SetupSeGenericParm(temp, NeoSlotNo, pPos, 1, GsSlotInfoSe[temp].Flag);",
         "if (recvx_game_sound_weapon_setup(sound,temp,NeoSlotNo,pPos,GsSlotInfoSe[temp])) return -2;", 1),
        ("SetSyukanModeSoundParam();",
         "if (sound->game_flags & 0x01000000u) {\n"
         "            RequestInfo.Volume = 0;\n"
         "            RequestInfo.VolumeDelayTime = 0;\n"
         "            RequestInfo.Pan = 0;\n"
         "            RequestInfo.PanDelayTime = 0;\n"
         "        }", 1),
        ("if (!(GsSlotInfoSe[temp].Flag & 0x2))", "if (!(GsSlotInfoSe[temp] & 0x2))", 1),
        ("RequestInfo.Volume += Room_SoundEnv.VolWeaponSe;",
         "RequestInfo.Volume = (char)(uint8_t)((int)RequestInfo.Volume + (int)Room_SoundEnv.VolWeaponSe);", 1),
        ("ExPlaySe(&RequestInfo);", "return recvx_game_sound_weapon_submit(sound,&RequestInfo);", 1),
        ("    }\n}", "    }\n    return 0; /* Original SPQ request2 gate performs no writes. */\n}", 1),
    ]
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError("Complete weapon source operand drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after, count in reversed(replacements):
        if inverse.count(after) != count:
            raise ValueError("Complete weapon inverse operand drift: " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Complete weapon body inverse differs")
    return new, replacements



def adapt_complete_voice(old):
    """Keep source request writes on the shared owner and check service refusal."""
    replacements = [
        ("void CallPlayerVoice(int SeNo)",
         "int recvx_source_player_voice(RecvxGameSoundContext *sound,int SeNo)", 1),
        ("SetupSeGenericParm(7, SeNo, &PlayerPos, 1, GsSlotInfoSe[7].Flag);",
         "if (recvx_game_sound_source_setup(sound,7,SeNo,sound->player_position,GsSlotInfoSe[7])) return -2;", 1),
        ("if (!(GsSlotInfoSe[7].Flag & 2))", "if (!(GsSlotInfoSe[7] & 2))", 1),
        ("RequestInfo.Volume += Room_SoundEnv.VolPlayerVoice;",
         "RequestInfo.Volume = (char)(uint8_t)((int)RequestInfo.Volume + (int)Room_SoundEnv.VolPlayerVoice);", 1),
        ("ExPlaySe(&RequestInfo);", "return recvx_game_sound_voice_submit(sound,&RequestInfo);", 1),
    ]
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError("Complete voice source operand drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after, count in reversed(replacements):
        if inverse.count(after) != count:
            raise ValueError("Complete voice inverse operand drift: " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Complete voice body inverse differs")
    return new, replacements



def adapt_complete_se(name, old):
    """Keep complete SE control order; checked lower services retain prefixes."""
    if name == "ExPlaySe":
        replacements = [
            ("void ExPlaySe(SND_REQ* pRequestInfo)",
             "int recvx_source_ex_play_se(SND_REQ* pRequestInfo)", 1),
            ("SetPanSe(pRequestInfo->SlotNo, 0, 0);",
             "if (recvx_system_sound_source_pan(pRequestInfo->SlotNo, 0, 0)) return -1;", 1),
            ("SetPanSe(pRequestInfo->SlotNo, pRequestInfo->Pan, pRequestInfo->PanDelayTime);",
             "if (recvx_system_sound_source_pan(pRequestInfo->SlotNo, pRequestInfo->Pan, pRequestInfo->PanDelayTime)) return -1;", 1),
            ("SetVolumeSe(pRequestInfo->SlotNo, SdcSeDefaultVolume, 0);",
             "if (recvx_system_sound_source_volume(pRequestInfo->SlotNo, SdcSeDefaultVolume, 0)) return -1;", 1),
            ("SetVolumeSe(pRequestInfo->SlotNo, pRequestInfo->Volume, pRequestInfo->VolumeDelayTime);",
             "if (recvx_system_sound_source_volume(pRequestInfo->SlotNo, pRequestInfo->Volume, pRequestInfo->VolumeDelayTime)) return -1;", 1),
            ("SetPitchSe(pRequestInfo->SlotNo, 0, 0);",
             "if (recvx_system_sound_source_pitch(pRequestInfo->SlotNo, 0, 0)) return -1;", 1),
            ("SetPitchSe(pRequestInfo->SlotNo, pRequestInfo->Pitch, pRequestInfo->PitchDelayTime);",
             "if (recvx_system_sound_source_pitch(pRequestInfo->SlotNo, pRequestInfo->Pitch, pRequestInfo->PitchDelayTime)) return -1;", 1),
            ("sdShotSetFxLev(SeHandle[pRequestInfo->SlotNo], 0);",
             "if (recvx_system_sound_source_fx(pRequestInfo->SlotNo, 0)) return -1;", 1),
            ("sdShotSetFxLev(SeHandle[pRequestInfo->SlotNo], pRequestInfo->FxLevel);",
             "if (recvx_system_sound_source_fx(pRequestInfo->SlotNo, pRequestInfo->FxLevel)) return -1;", 1),
            ("PlaySe(pRequestInfo->SlotNo, pRequestInfo->BankNo, pRequestInfo->ListNo, pRequestInfo->Priority);",
             "return recvx_system_sound_source_play(pRequestInfo->SlotNo, pRequestInfo->BankNo, pRequestInfo->ListNo, pRequestInfo->Priority);", 1),
            ("    }\n}", "    }\n    return 0; /* Original unregistered source slot performs no writes. */\n}", 1),
        ]
    elif name == "SetPanSe2":
        replacements = [
            ("void SetPanSe2(unsigned int SlotNo, float Pan, short DelayTime)",
             "int recvx_source_se_pan(unsigned int SlotNo, float Pan, short DelayTime)", 1),
            ("sdShotSetPan(SeHandle[SlotNo], Pan, DelayTime);",
             "if (recvx_system_sound_source_pan_driver(SlotNo, Pan, DelayTime)) return -1;", 1),
            ("    }\n}", "    }\n    return 0;\n}", 1),
        ]
    elif name == "SetVolumeSeEx":
        replacements = [
            ("void SetVolumeSeEx(unsigned int SlotNo, float Volume, short DelayTime, int Flag)",
             "int recvx_source_se_volume(unsigned int SlotNo, float Volume, short DelayTime, int Flag)", 1),
            ("sdShotSetVol(SeHandle[SlotNo], Volume, DelayTime);",
             "if (recvx_system_sound_source_volume_driver(SlotNo, Volume, DelayTime)) return -1;", 1),
            ("RequestSeFadeFunctionEx(SlotNo, -1, Volume, SeInfo[SlotNo].FadeCntMax);",
             "if (recvx_system_sound_source_fade_request(SlotNo, -1, Volume, SeInfo[SlotNo].FadeCntMax)) return -1;", 1),
            ("sdShotSetVol(SeHandle[SlotNo], SeInfo[SlotNo].Volume, 0);",
             "if (recvx_system_sound_source_volume_driver(SlotNo, SeInfo[SlotNo].Volume, 0)) return -1;", 1),
            ("    }\n}", "    }\n    return 0;\n}", 1),
        ]
    elif name == "RequestSeFadeFunctionEx":
        replacements = [
            ("void RequestSeFadeFunctionEx(int SlotNo, int StartVol, int LastVol, int Frame)",
             "int recvx_source_se_fade_request(int SlotNo, int StartVol, int LastVol, int Frame)", 1),
            ("StartVol = sp->Volume;", "if (recvx_system_sound_source_float_int(sp->Volume, &StartVol)) return -2;", 1),
            ("sp->Volume = StartVol;", "sp->Volume = (float)StartVol;", 1),
            ("sp->VolLast = LastVol;", "sp->VolLast = (float)LastVol;", 1),
            (" / sp->FadeCntMax", " / (float)sp->FadeCntMax", 1),
            ("sp->FadeFunc = Func;\n}", "sp->FadeFunc = Func;\n    return 0;\n}", 1),
        ]
    else:
        raise ValueError("Unknown complete SE source body: " + name)
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError("Complete SE source operand drift: " + name + ": " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after, count in reversed(replacements):
        if inverse.count(after) != count:
            raise ValueError("Complete SE inverse operand drift: " + name + ": " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Complete SE body inverse differs: " + name)
    return new, replacements


def adapt_complete_continuous(name, old):
    """Whole original managers; lower refusals preserve prior live writes."""
    replacements = []
    new = old

    def change(before, after, count=1):
        nonlocal new
        if new.count(before) != count:
            raise ValueError((name, "source drift", before, new.count(before), count))
        new = new.replace(before, after)
        replacements.append((before, after, count))

    if name == "ExecSoundFadeManager":
        symbol = "recvx_source_sound_fade_tick"
        change("int ExecSoundFadeManager() {",
               "int recvx_source_sound_fade_tick(unsigned *lane,unsigned *cursor,unsigned *service) {")
        change("    int ReturnCode;", "    int ReturnCode;\n    int result;\n    int terminal_volume;")
        change("    ReturnCode = 0;",
               "    if (!lane || !cursor || !service) return -2;\n    ReturnCode = 0;")
        change("        mp = &MidiInfo[i];",
               "        *lane = 0; *cursor = (unsigned)i; *service = 0;\n        mp = &MidiInfo[i];")
        change("        sp = &SeInfo[i];",
               "        *lane = 1; *cursor = (unsigned)i; *service = 0;\n        sp = &SeInfo[i];")
        change("                mp->FadeCntMax--;",
               "                if (mp->FadeCntMax == INT_MIN) return -2;\n                mp->FadeCntMax--;")
        change("                sp->FadeCntMax -= 1;",
               "                if (sp->FadeCntMax == INT_MIN) return -2;\n                sp->FadeCntMax -= 1;")
        for owner in ("mp", "sp"):
            change("if ((int)" + owner + "->Volume == -0x7F) {",
                   "if (recvx_system_sound_source_float_int(" + owner + "->Volume, &terminal_volume)) return -2;\n"
                   "                    if (terminal_volume == -0x7F) {")
        for before, after in (
            ("StopMidi(i);", "recvx_game_sound_source_control_stop((unsigned)i)"),
            ("StopSe(i);", "recvx_system_sound_source_fade_stop((unsigned)i)"),
            ("SetVolumeMidiEx(i, mp->Volume, 0, 1);", "recvx_game_sound_source_control_volume((unsigned)i, mp->Volume)"),
            ("SetVolumeSeEx(i, sp->Volume, 0, 1);", "recvx_system_sound_source_fade_volume((unsigned)i, sp->Volume)"),
        ):
            change(before, "*service = " + ("1" if before.startswith("Stop") else "2") + "; result = " + after + "; if (result) return result;")
    elif name == "ExecSoundPanManager":
        symbol = "recvx_source_sound_pan_tick"
        change("int ExecSoundPanManager() {",
               "int recvx_source_sound_pan_tick(unsigned *lane,unsigned *cursor,unsigned *service) {")
        change("    int ReturnCode;", "    int ReturnCode;\n    int result;")
        change("    ReturnCode = 0;",
               "    if (!lane || !cursor || !service) return -2;\n    ReturnCode = 0;")
        change("        sp = &MidiInfo[i];",
               "        *lane = 0; *cursor = (unsigned)i; *service = 0;\n        sp = &MidiInfo[i];")
        change("        sp = &SeInfo[i];",
               "        *lane = 1; *cursor = (unsigned)i; *service = 0;\n        sp = &SeInfo[i];")
        change("            sp->PanCntMax -= 1;",
               "            if (sp->PanCntMax == INT_MIN) return -2;\n            sp->PanCntMax -= 1;")
        change("            sp->PanCntMax  -= 1;",
               "            if (sp->PanCntMax == INT_MIN) return -2;\n            sp->PanCntMax  -= 1;")
        change("SetPanMidi2(i, sp->Pan, 0);",
               "*service = 3; result = recvx_game_sound_source_control_pan((unsigned)i, sp->Pan); if (result) return result;")
        change("SetPanSe2(i, sp->Pan, 0);",
               "*service = 3; result = recvx_system_sound_source_pan_tick((unsigned)i, sp->Pan); if (result) return result;")
    else:
        raise ValueError((name, "unknown continuous manager"))

    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
                  source=old[i:j], adapted=new[a:b])
             for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
             if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError((name, "inverse span drift"))
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError((name, "whole inverse differs"))
    return new, replacements, symbol, spans


def adapt_se_fade_loop(manager):
    """Retain the original SE loop only; MIDI remains a separate host contract."""
    start = "    for(i = 0; i < 20; i++) {"
    end = "    return ReturnCode;"
    if manager.count(start) != 1 or manager.count(end) != 1:
        raise ValueError("SE fade manager slice markers changed")
    old = manager[manager.index(start):manager.index(end)]
    replacements = [
        ("sp = &SeInfo[i];", "*cursor = (unsigned)i;\n        sp = &SeInfo[i];\n"
         "        if (sp->FadeFunc < 0 || sp->FadeFunc > 2) return -2;", 1),
        ("sp->FadeCntMax -= 1;", "if (sp->FadeCntMax == INT_MIN) return -2;\n"
         "                sp->FadeCntMax -= 1;", 1),
        ("if ((int)sp->Volume == -0x7F) {",
         "if (recvx_system_sound_source_float_int(sp->Volume, &terminal_volume)) return -2;\n"
         "                    if (terminal_volume == -0x7F) {", 1),
        ("StopSe(i);", "result = recvx_system_sound_source_fade_stop((unsigned)i); if (result) return result;", 1),
        ("SetVolumeSeEx(i, sp->Volume, 0, 1);",
         "result = recvx_system_sound_source_fade_volume((unsigned)i, sp->Volume); if (result) return result;", 1),
    ]
    adapted = old
    for before, after, count in replacements:
        if adapted.count(before) != count:
            raise ValueError("SE fade slice operand drift: " + before)
        adapted = adapted.replace(before, after)
    inverse = adapted
    for before, after, count in reversed(replacements):
        if inverse.count(after) != count:
            raise ValueError("SE fade inverse operand drift: " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("SE fade slice inverse differs")
    prefix = ("int recvx_source_se_fade_tick(unsigned *cursor) {\n"
              "    int i;\n    int ReturnCode = 0;\n"
              "    SDS_INFO *sp;\n    int terminal_volume;\n    int result;\n")
    suffix = "    return ReturnCode;\n}"
    return old, prefix + adapted + suffix, adapted, replacements, prefix, suffix


def adapt_complete_enemy(name, old):
    """Whole PS2 enemy controller with checked services at original crossings."""
    replacements = []
    new = old
    def change(before, after, count=1):
        nonlocal new
        if new.count(before) != count:
            raise ValueError((name, before, new.count(before), count))
        new = new.replace(before, after)
        replacements.append((before, after, count))
    if name == "RequestEnemySeBasic":
        change("void RequestEnemySeBasic", "int RequestEnemySeBasic")
        change("char VolDownTbl[8] = { 0, 254, 252, 250, 248, 247, 246, 245 };",
               "char VolDownTbl[8] = { 0, -2, -4, -6, -8, -9, -10, -11 };")
        change("Get3DSoundParameter(&CameraPos, pPos, &eip->Pan, &eip->Vol, &eip->Dist, 0);",
               "if (recvx_game_sound_enemy_spatial(pPos, &eip->Pan, &eip->Vol, &eip->Dist)) return -1;")
        change("eip->Vol += Room_SoundEnv.VolEnemySe;",
               "eip->Vol = (char)(uint8_t)((int)eip->Vol + Room_SoundEnv.VolEnemySe);")
        change("eip->Vol += VolDownTbl[(SeNo & 0xF00000) >> 20];",
               'if (((SeNo & 0xF00000) >> 20) >= 8) return recvx_game_sound_enemy_required("request-volume-table", -2);\n    eip->Vol = (char)(uint8_t)((int)eip->Vol + VolDownTbl[(SeNo & 0xF00000) >> 20]);')
        change("eip->Prio = (SeNo & 0xF0000) >> 16;", "eip->Prio = (char)((SeNo & 0xF0000) >> 16);")
        change("eip->CallFlag = Flag;", "eip->CallFlag = (char)Flag;")
        change("eip->CallFlagV = Flag;", "eip->CallFlagV = (char)Flag;")
    elif name == "RequestEnemySe":
        change("void RequestEnemySe(", "int RequestEnemySe(")
        change("RequestEnemySeBasic(EnemyNo, pPos, SeNo, 1, 0);", "return RequestEnemySeBasic(EnemyNo, pPos, SeNo, 1, 0);")
    elif name == "ExecEnemySeManager":
        change("void ExecEnemySeManager()", "int ExecEnemySeManager(void)")
        change("int FreeEnemySlotCnt;", "int playing;\n    int attenuation;")
        change("    FreeEnemySlotCnt = 0;\n", "")
        change("        return;", "        return 0;")
        change("if (CheckPlaySe(i) == 0)", "if (recvx_game_sound_enemy_status(i, &playing)) return -1;\n        if (playing == 0)")
        change("            FreeEnemySlotCnt++;\n", "")
        change("RequestList[MaxRequestList] = i;", "RequestList[MaxRequestList] = (unsigned char)i;")
        change("rlp1 = rlp1 = RequestList;", "rlp1 = RequestList;")
        change("eip->Vol += CheckCollision4Sound(&eip->Pos);",
               "if (recvx_game_sound_enemy_collision(j, &eip->Pos, &attenuation)) return -1;\n        eip->Vol = (char)(uint8_t)((int)eip->Vol + attenuation);")
        for sound in ["SeNo", "SeNoV"]:
            flag = "CallFlagV" if sound.endswith("V") else "CallFlag"
            call = f"CallEnemySeMain(SlotNo, eip->{sound}, eip->Pan, eip->Vol, eip->{flag}, eip->FadeRate);"
            change(call, f"if (CallEnemySeMain((unsigned)SlotNo, eip->{sound}, eip->Pan, eip->Vol, eip->{flag}, eip->FadeRate)) return -1;", 2)
    elif name == "RegistEnemySlot":
        change("EnemySlotPtr->EnemyNo = EnemyNo;", "EnemySlotPtr->EnemyNo = (unsigned short)EnemyNo;")
        change("EnemySlotPtr->Attrib = (SeNo & 0xF000000) >> 0x18;", "EnemySlotPtr->Attrib = (unsigned short)((SeNo & 0xF000000) >> 0x18);")
        change("EnemySlotPtr->Prio = (SeNo & 0xF0000) >> 0x10;", "EnemySlotPtr->Prio = (unsigned short)((SeNo & 0xF0000) >> 0x10);")
    elif name == "CallEnemySeMain":
        change("void CallEnemySeMain(", "int CallEnemySeMain(")
        change("    short* var_at;\n", "    int fade;\n")
        change("if (CheckFadeEndSe(SlotNo) == 0)", "if (CheckFadeEndSe((int)SlotNo, &fade)) return -1;\n        if (fade == 0)")
        change("StopSe(SlotNo);", "if (recvx_game_sound_enemy_stop(SlotNo)) return -1;")
        change("RequestInfo.BankNo = ((SeNo >> 0x8) & 0xF);", "RequestInfo.BankNo = (char)((SeNo >> 0x8) & 0xF);")
        change("RequestInfo.ListNo = SeNo;", "RequestInfo.ListNo = (char)(uint8_t)SeNo;")
        change("StopFadeSe(SlotNo);", "if (StopFadeSe((int)SlotNo)) return -1;")
        change("        block_8:\n", "")
        change("ExPlaySe(&RequestInfo);", "if (recvx_game_sound_enemy_submit(&RequestInfo)) return -1;")
        change("RequestSeFadeFunctionEx(SlotNo, -0x7F, Vol, FadeRate);",
               "if (recvx_game_sound_enemy_fade(SlotNo, -0x7F, Vol, FadeRate)) return -1;")
    elif name == "StopFadeSe":
        change("void StopFadeSe(int SlotNo)", "int StopFadeSe(int SlotNo)")
        change("    SeInfo[SlotNo].FadeFunc = 0;", '    if (recvx_game_sound_enemy_port(SlotNo, "stop-fade-port")) return -1;\n    SeInfo[SlotNo].FadeFunc = 0;')
    elif name == "CheckFadeEndSe":
        change("int CheckFadeEndSe(int SlotNo)", "int CheckFadeEndSe(int SlotNo, int *active)")
        change("    if (SeInfo[SlotNo].FadeFunc == 0)", '    if (recvx_game_sound_enemy_port(SlotNo, "check-fade-port")) return -1;\n    if (SeInfo[SlotNo].FadeFunc == 0)')
        change("        return 0;", "        *active = 0;\n        return 0;")
        change("    return 1;", "    *active = 1;\n    return 0;")
    if name in ("SearchPlayingEnemySe", "SearchFreeEnemySeSlot"):
        change("while (TRUE)", "while (1)")
    if name in ("RequestEnemySeBasic", "ExecEnemySeManager", "CallEnemySeMain", "StopFadeSe"):
        # A new return value propagates service refusal; every source write stays in order.
        suffix = new[new.rfind("\n}"):]
        change(suffix, "\n    return 0;" + suffix)
    symbols = {
        "RequestEnemySeBasic": "recvx_source_enemy_request_basic", "RequestEnemySe": "recvx_source_enemy_request",
        "ChechPlayEnemySe": "recvx_source_enemy_check", "SearchPlayingEnemySe": "recvx_source_enemy_search_playing",
        "SearchFreeEnemySeSlot": "recvx_source_enemy_search_free", "CheckPlaySameSe": "recvx_source_enemy_check_same",
        "RegistEnemySlot": "recvx_source_enemy_register", "CallEnemySeMain": "recvx_source_enemy_call",
        "ExecEnemySeManager": "recvx_source_enemy_manager", "StopFadeSe": "recvx_source_enemy_stop_fade",
        "CheckFadeEndSe": "recvx_source_enemy_check_fade"}
    for symbol, generated in symbols.items():
        pattern = r"\b" + symbol + r"\b"
        count = len(re.findall(pattern, new))
        if count:
            new = re.sub(pattern, generated, new)
            replacements.append((symbol, generated, count))
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError((name, "enemy inverse span mismatch"))
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError((name, "enemy inverse mismatch"))
    return new, replacements, symbols[name], spans

def adapt_complete_object(name, old):
    """Whole object controllers; each checked crossing retains source prefixes."""
    replacements = []
    new = old
    def change(before, after, count=1):
        nonlocal new
        if new.count(before) != count:
            raise ValueError((name, before, new.count(before), count))
        new = new.replace(before, after)
        replacements.append((before, after, count))
    if name == "RequestObjectSeEx":
        change("void RequestObjectSeEx(", "int RequestObjectSeEx(")
        change("    oip = &oip[ObjectNo];",
            '    if (ObjectNo < 0 || ObjectNo >= 16) return recvx_game_sound_object_required("request-object", -2);\n    oip = &oip[ObjectNo];\n    (void)SeNo; (void)Prio;')
        for mode in (0, 1):
            change(f"Get3DSoundParameter(&CameraPos, pPos, &oip->Pan, &oip->Vol, &oip->Dist, {mode});",
                f"if (recvx_game_sound_object_spatial(ObjectNo, pPos, {mode}, &oip->Pan, &oip->Vol, &oip->Dist)) return -1;")
        change("oip->Vol += Room_SoundEnv.VolObjectSe;",
            "oip->Vol = (char)(uint8_t)((int)oip->Vol + Room_SoundEnv.VolObjectSe);")
    elif name == "SearchFreeObjectSeSlot":
        change("int SearchFreeObjectSeSlot()", "int SearchFreeObjectSeSlot(void)")
        change("        if (osp->Flag == 0)",
            "        if (recvx_game_sound_object_slot_index(i)) return -2;\n        if (osp->Flag == 0)")
    elif name == "CallObjectSe2":
        change("void CallObjectSe2(unsigned int SlotNo, Object* oip, int Flag)",
            "int CallObjectSe2(unsigned int SlotNo, int ObjectNo, Object* oip, int Flag)")
        change("    if (oip->Type == 0)",
            '    int attenuation;\n    if (ObjectNo < 0 || ObjectNo >= 16 || oip != &ObjectInfo[ObjectNo])\n        return recvx_game_sound_object_required("call-object-owner", -2);\n    if (oip->Type == 0)')
        change("        RequestInfo.SlotNo = DefObj[SlotNo];",
            '        if (SlotNo >= 3u || recvx_game_sound_object_slot_index((int)SlotNo)) return -2;\n        RequestInfo.SlotNo = (unsigned)DefObj[SlotNo];')
        change("RequestInfo.BankNo = (oip->SeNo / 256) & 0xF;",
            "RequestInfo.BankNo = (char)(((unsigned)oip->SeNo >> 8) & 0xFu);")
        change("RequestInfo.ListNo = oip->SeNo;", "RequestInfo.ListNo = (char)(uint8_t)oip->SeNo;")
        change("RequestMidiFadeFunctionEx(DefObj[SlotNo], oip->VolFadeP[0], oip->VolFadeP[1], oip->VolFadeP[2]);",
            "if (recvx_game_sound_fade_midi_ex(DefObj[SlotNo], oip->VolFadeP[0], oip->VolFadeP[1], oip->VolFadeP[2])) return -1;")
        change("RequestInfo.Volume += CheckCollision4Sound(&oip->pos);",
            "if (recvx_game_sound_object_collision(ObjectNo, &oip->pos, &attenuation)) return -1;\n            RequestInfo.Volume = (char)(uint8_t)((int)RequestInfo.Volume + attenuation);")
        change("RequestMidiPanFunctionEx(DefObj[SlotNo], oip->PanFadeP[0], oip->PanFadeP[1], oip->PanFadeP[2]);",
            "if (recvx_game_sound_object_pan(DefObj[SlotNo], oip->PanFadeP[0], oip->PanFadeP[1], oip->PanFadeP[2])) return -1;")
        change("ExPlayMidi(&RequestInfo);",
            "if (recvx_game_sound_object_midi(ObjectNo, &RequestInfo)) return -1;")
        change("SetPanAdx(0, 0, oip->Pan);",
            "if (recvx_game_sound_object_adx_pan(0, 0, oip->Pan)) return -1;")
        change("SetVolumeAdx(0, oip->Vol);",
            "if (recvx_game_sound_object_adx_volume(0, oip->Vol)) return -1;")
        change("PlayAdx(0, PatId[0], oip->SeNo);",
            "if (recvx_game_sound_object_adx_play(0, oip->SeNo)) return -1;")
    elif name == "RegistObjectSlot":
        change("void RegistObjectSlot(", "int RegistObjectSlot(")
        change("    ObjectSlotPtr = ObjectSlotInfo;",
            '    if (recvx_game_sound_object_slot_index(SlotNo)) return -2;\n    if (ObjectNo < 0 || ObjectNo >= 16) return recvx_game_sound_object_required("register-object", -2);\n    ObjectSlotPtr = ObjectSlotInfo;')
        change("ObjectSlotPtr->ObjectNo = ObjectNo;", "ObjectSlotPtr->ObjectNo = (short)ObjectNo;")
    elif name == "ExecObjectSeManager":
        change("void ExecObjectSeManager()", "int ExecObjectSeManager(void)")
        change("        return;", "        return 0;")
        change("        j = ObjectReqList[i];",
            "        if (recvx_game_sound_object_request_index(i, &j)) return -2;", 3)
        change("        RequestObjectSeEx(\n", "        if (RequestObjectSeEx(\n")
        change("            oip->Type      \n        );", "            oip->Type      \n        )) return -1;")
        change("            SlotNo = SearchPlayingObjectSe(j);",
            "            SlotNo = SearchPlayingObjectSe(j);\n            if (SlotNo < -1) return -2;")
        change("                oip->SlotNo = SlotNo;", "                oip->SlotNo = (char)SlotNo;")
        change("                if ((SlotNo = SearchFreeObjectSeSlot() )>= 0) {",
            "                SlotNo = SearchFreeObjectSeSlot();\n                if (SlotNo < -1) return -2;\n                if (SlotNo >= 0) {")
        change("                    CallObjectSe2(SlotNo, oip, 1);",
            "                    if (CallObjectSe2((unsigned)SlotNo, j, oip, 1)) return -1;")
        change("                    RegistObjectSlot(SlotNo, j, oip->SeNo);",
            "                    if (RegistObjectSlot(SlotNo, j, oip->SeNo)) return -2;")
        change("                CallObjectSe2(oip->SlotNo, oip, 0);",
            "                if (CallObjectSe2((unsigned)oip->SlotNo, j, oip, 0)) return -1;")
        change("                RegistObjectSlot(oip->SlotNo, j, oip->SeNo);",
            "                if (RegistObjectSlot(oip->SlotNo, j, oip->SeNo)) return -2;")
        change("        osp->FindFlag = 0;",
            "        if (recvx_game_sound_object_slot_index(i)) return -2;\n        osp->FindFlag = 0;")
    if name in ("RequestObjectSeEx", "CallObjectSe2", "RegistObjectSlot", "ExecObjectSeManager"):
        suffix = new[new.rfind("\n}"):]
        change(suffix, "\n    return 0;" + suffix)
    symbols = {"RequestObjectSeEx": "recvx_source_object_request",
        "SearchPlayingObjectSe": "recvx_source_object_search_playing",
        "SearchFreeObjectSeSlot": "recvx_source_object_search_free",
        "CallObjectSe2": "recvx_source_object_call",
        "RegistObjectSlot": "recvx_source_object_register",
        "ExecObjectSeManager": "recvx_source_object_manager"}
    for symbol, generated in symbols.items():
        pattern = r"\b" + symbol + r"\b"
        count = len(re.findall(pattern, new))
        if count:
            new = re.sub(pattern, generated, new)
            replacements.append((symbol, generated, count))
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError((name, "object inverse span mismatch"))
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError((name, "object inverse mismatch"))
    return new, replacements, symbols[name], spans

def adapt_complete_midi_request(name, old):
    """Keep complete request logic on the actual live or explicit staged owner."""
    generated = {"RequestMidiFadeFunctionEx": "recvx_source_midi_fade_request",
        "RequestMidiPanFunctionEx": "recvx_source_midi_pan_request"}[name]
    channel = "Vol" if name == "RequestMidiFadeFunctionEx" else "Pan"
    field = "Volume" if channel == "Vol" else "Pan"
    start, last = "Start" + channel, "Last" + channel
    replacements = [
        ("void " + name + "(int SlotNo, int " + start + ", int " + last + ", int Frame)",
         "void " + generated + "(SDS_INFO *mp, int " + start + ", int " + last + ", int Frame)", 1),
        ("    SDS_INFO* mp;\n", "", 1),
        ("    mp = &MidiInfo[SlotNo];\n", "", 1),
        (start + " = mp->" + field + ";", start + " = (int)mp->" + field + ";", 1),
        ("mp->" + field + " = " + start + ";", "mp->" + field + " = (float)" + start + ";", 1),
        ("mp->" + channel + "Last = " + last + ";", "mp->" + channel + "Last = (float)" + last + ";", 1),
        ("/ mp->" + channel + "CntMax)", "/ (float)mp->" + channel + "CntMax)", 1),
    ]
    # Fade stores its duration under FadeCntMax; pan uses PanCntMax.
    if channel == "Vol":
        replacements[-1] = ("/ mp->FadeCntMax)", "/ (float)mp->FadeCntMax)", 1)
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError((name, "MIDI request source drift", before))
        new = new.replace(before, after)
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError((name,"MIDI request inverse span drift"))
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old:
        raise ValueError((name,"MIDI request inverse differs"))
    return new,replacements,generated,spans


def adapt_complete_midi_play(name, old):
    """Preserve whole Play control and every CPU write after an old Stop refusal."""
    if name == "PlayMidi":
        generated = "recvx_source_midi_play"
        replacements = [
            ("void PlayMidi(unsigned int SlotNo, char BankNo, char ListNo, char Priority)",
             "int recvx_source_midi_play(unsigned int SlotNo,char BankNo,char ListNo,char Priority,SDS_INFO *owner,RecvxMidiPort *port,int initialized,unsigned activity)", 1),
            ("{\n    if ((MidiInfo[SlotNo].Flag", "{\n    (void)SlotNo;\n    if ((MidiInfo[SlotNo].Flag", 1),
            ("MidiInfo[SlotNo].Flag", "owner->Flag", 1),
            ("sdMidiPlay(MidiHandle[SlotNo], BankNo, ListNo, Priority);",
             "return recvx_source_sd_midi_play(port, BankNo, ListNo, Priority, initialized, activity);", 1),
            ("    }\n}", "    }\n    return 0; /* Original unregistered slot or ListNo sentinel performs no writes. */\n}", 1),
        ]
    elif name == "sdMidiPlay":
        generated = "recvx_source_sd_midi_play"
        replacements = [
            ("SDE_ERR\tsdMidiPlay( SDMIDI handle, const Sint8 bank_num, const Sint8 data_num, const Sint8 priority)",
             "int recvx_source_sd_midi_play(SDMIDI handle,char bank_num,char data_num,char priority,int initialized,unsigned activity)", 1),
            ("    SND_WORK* temp; // not from the DWARF",
             "    RecvxMidiPort *temp; // not from the DWARF\n    int stop_result = 0;", 1),
            ("    unsigned int ch_check;", "    unsigned int ch_check;\n    (void)priority;", 1),
            ("__sg_sd_snd_init__", "initialized", 1),
            ("temp = (SND_WORK*)*handle;", "temp = handle;", 1),
            ("ch_check = temp->port_num;", "ch_check = (unsigned)temp->port;", 1),
            ("get_iop_snddata.midi_info", "activity", 1),
            ("SdrBgmStop(ch_check);", "stop_result = recvx_game_sound_midi_stop_submit(temp);", 1),
            ("temp->port_num = ch_check;", "temp->port = (int32_t)ch_check;", 1),
            ("temp->channel_num", "temp->sequence", 1),
            ("temp->bank_num", "temp->bank", 1),
            ("temp->req", "temp->request", 1),
            ("return SDE_ERR_HANDLE_NULL;", "return -2;", 1),
            ("return SDE_ERR_NOTHING;", "return stop_result;", 1),
            ("return SDE_ERR_NO_INIT;", "return -1;", 1),
        ]
    else:
        raise ValueError((name, "unknown complete MIDI Play source"))
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError((name, "MIDI Play source drift", before))
        new = new.replace(before, after)
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError((name,"MIDI Play inverse span drift"))
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old:
        raise ValueError((name,"whole MIDI Play inverse differs"))
    return new, replacements, generated, spans


def adapt_complete_midi_stop(name, old):
    """Keep whole Stop controllers over the existing live/FIFO transport owner."""
    if name == "StopMidi":
        generated = "recvx_source_midi_stop"
        replacements = [
            ("void StopMidi(unsigned int SlotNo)",
             "int recvx_source_midi_stop(unsigned int SlotNo)", 1),
            ("sdMidiStop(MidiHandle[SlotNo]);",
             "return recvx_source_sd_midi_stop(MidiHandle[SlotNo], recvx_game_sound_midi_stop_initialized());", 1),
            ("    }\n}", "    }\n    return 0; /* Original unregistered source slot performs no writes. */\n}", 1),
        ]
    elif name == "sdMidiStop":
        generated = "recvx_source_sd_midi_stop"
        replacements = [
            ("SDE_ERR\tsdMidiStop( SDMIDI handle)",
             "int recvx_source_sd_midi_stop(SDMIDI handle,int initialized)", 1),
            ("    SND_WORK* temp; // not from the DWARF",
             "    RecvxMidiPort *temp; // not from the DWARF\n    int result;", 1),
            ("__sg_sd_snd_init__", "initialized", 1),
            ("temp = (SND_WORK*)*handle;", "temp = recvx_game_sound_midi_stop_work(handle);", 1),
            ("SdrBgmStop(temp->port_num) == 0",
             "(result = recvx_game_sound_midi_stop_submit(temp)) == 0", 1),
            ("return SDE_ERR_HANDLE_NULL;", "return -2;", 1),
            ("return SDE_ERR_NOTHING;", "return 0;", 1),
            ("return SDE_ERR_HOST_CMD_BUF_NO_ENOUGH;", "return result;", 1),
            ("return SDE_ERR_NO_INIT;", "return -1;", 1),
        ]
    else:
        raise ValueError((name, "unknown complete MIDI Stop source"))
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError((name, "MIDI Stop source drift", before))
        new = new.replace(before, after)
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError((name,"MIDI Stop inverse span drift"))
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old:
        raise ValueError((name,"whole MIDI Stop inverse differs"))
    return new, replacements, generated, spans


def adapt_complete_midi_pan_set(old):
    """Keep whole SetPanMidi2 over an admitted live or isolated staged owner."""
    replacements = [
        ("void SetPanMidi2(unsigned int SlotNo, float Pan, short DelayTime)",
         "int recvx_source_midi_pan_set(SDS_INFO *owner,RecvxMidiPort *port,float Pan,short DelayTime)", 1),
        ("{\n    if ((MidiInfo[SlotNo].Flag", "{\n    int result;\n    if ((MidiInfo[SlotNo].Flag", 1),
        ("MidiInfo[SlotNo].", "owner->", 4),
        ("sdMidiSetPan(MidiHandle[SlotNo], Pan, DelayTime);",
         "if ((result = recvx_game_sound_midi_pan_driver(port, Pan, DelayTime)) != 0) return result;", 1),
        ("    }\n}", "    }\n    return 0; /* Original registered/pan/fade gate performs no writes. */\n}", 1),
    ]
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError(("SetPanMidi2", "source drift", before))
        new = new.replace(before, after)
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError(("SetPanMidi2", "inverse span drift"))
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old:
        raise ValueError(("SetPanMidi2", "whole inverse differs"))
    return new, replacements, spans


def adapt_complete_ex_play_midi(old):
    """Retain the whole source controller on the caller-selected MIDI owner."""
    replacements = [
        ("void ExPlayMidi(SND_REQ* pRequestInfo)",
         "int recvx_source_ex_play_midi(SND_REQ *pRequestInfo,SDS_INFO *owner,RecvxMidiPort *port,int object)", 1),
        ("{\n    if (MidiInfo[pRequestInfo->SlotNo].Flag != 0)",
         "{\n    int result;\n    if (owner->Flag != 0)", 1),
    ]
    for family in ("Pan", "Volume", "Pitch", "Speed"):
        default = "SdcSeDefaultVolume" if family == "Volume" else "0"
        for value, delay in ((default, "0"),
                ("pRequestInfo->" + family, "pRequestInfo->" + family + "DelayTime")):
            before = "Set" + family + "Midi(pRequestInfo->SlotNo, " + value + ", " + delay + ");"
            after = ("if ((result = recvx_game_sound_source_midi_" + family.lower() +
                "(pRequestInfo->SlotNo, " + value + ", " + delay +
                ", owner, port)) != 0) return result;")
            replacements.append((before, after, 1))
    replacements += [
        ("sdMidiSetFxLev(MidiHandle[pRequestInfo->SlotNo], pRequestInfo->FxLevel);",
         "if ((result = recvx_game_sound_source_midi_fx(pRequestInfo->SlotNo, pRequestInfo->FxLevel, owner, port)) != 0) return result;", 1),
        ("PlayMidi(pRequestInfo->SlotNo, pRequestInfo->BankNo, pRequestInfo->ListNo, pRequestInfo->Priority);",
         "return recvx_game_sound_source_midi_play(object, pRequestInfo, owner, port);", 1),
        ("    }\n}", "    }\n    return 0; /* Original unregistered source slot performs no writes. */\n}", 1),
    ]
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError(("ExPlayMidi", "source drift", before))
        new = new.replace(before, after)
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError(("ExPlayMidi", "inverse span drift"))
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old:
        raise ValueError(("ExPlayMidi", "whole inverse differs"))
    return new, replacements, spans


def adapt_complete_sound_start_init(old):
    """Execute the entire PS2 command3 on the existing sound/FIFO owners."""
    replacements = [
        ("void Com_StartInitScript()", "int recvx_source_sound_start_init(void)", 1),
        ("{\n    StartInitScriptFlag", "{\n    int result;\n    StartInitScriptFlag", 1),
        ("    ResetObjectSeInfo();", "    ResetObjectSeInfo();\n    if ((result = recvx_game_sound_init_object_reset()) != 0) return result;", 1),
    ]
    for slot in range(3, 8):
        replacements.append(("StopMidi(" + str(slot) + ");",
            "if ((result = recvx_game_sound_init_stop(" + str(slot) + ")) != 0) return result;", 1))
    replacements.append(("    CustomMidiSlotDef(1, 4);",
        "    if (CustomMidiSlotDef(1, 4) != 0) return -1;\n    return 0;", 1))
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError(("Com_StartInitScript", "source drift", before))
        new = new.replace(before, after)
    import difflib
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError(("Com_StartInitScript", "inverse span drift"))
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old:
        raise ValueError(("Com_StartInitScript", "whole inverse differs"))
    return new, replacements, spans


def generate_sound_bank_monitor(output, notice):
    import difflib
    # Task21 owns the authored bank-request switch; soft reset remains separate.
    snd_full = extract(source("src/ps2/veronica/prog/system.c"), "bhSysCallSndMonitor")
    snd_start = snd_full.index("    if ((sys->sdm_flg & 0x1))")
    snd_old = snd_full[snd_start:snd_full.index("    ExecSoundSystemMonitor();", snd_start)].rstrip()
    snd_replacements = [
        ("CheckTransEndSoundBank()", "recvx_monitor_sound_bank_pending()"),
        ("else if (recvx_monitor_sound_bank_pending() == 0)\n            {\n                RequestRoomSoundBank",
         "else if (recvx_monitor_sound_request_pending(1u) == 0)\n            {\n                RequestRoomSoundBank"),
        ("else if (recvx_monitor_sound_bank_pending() == 0) \n            {\n                RequestPlayerVoiceSoundBank",
         "else if (recvx_monitor_sound_request_pending(4u) == 0) \n            {\n                RequestPlayerVoiceSoundBank"),
        ("else if (recvx_monitor_sound_bank_pending() == 0) \n            {\n                RequestArmsSoundBank",
         "else if (recvx_monitor_sound_request_pending(2u) == 0) \n            {\n                RequestArmsSoundBank"),
        ("RequestRoomSoundBank(sys->stg_no, sys->rom_no, GetRoomSoundCaseNo());",
         "const int request = recvx_monitor_sound_request_room();\n                if (request == RECVX_GAME_SOUND_WAITING) return 1;\n                if (request) return 0;"),
        ("RequestPlayerVoiceSoundBank(sys->ply_id);",
         "const int request = recvx_monitor_sound_request_voice();\n                if (request == RECVX_GAME_SOUND_WAITING) return 1;\n                if (request) return 0;"),
        ("RequestArmsSoundBank(WpnTab[plp->wpnr_no].snd_wpno);",
         "const int request = recvx_monitor_sound_request_arms();\n                if (request == RECVX_GAME_SOUND_WAITING) return 1;\n                if (request) return 0;"),
        ("*(unsigned int*)&sys->sdm_mode = 0;", "sys->sdm_mode = 0;"),
    ]
    snd_new = snd_old
    for before, after in snd_replacements:
        if not snd_new.count(before): raise ValueError("SoundMonitor source drift: " + before)
        snd_new = snd_new.replace(before, after)
    inverse = snd_new
    for before, after in reversed(snd_replacements):
        inverse = inverse.replace(after, before)
    if inverse != snd_old: raise ValueError("SoundMonitor inverse drift")
    snd_body = "static int source_sound_bank_monitor(void)\n{\n" + snd_new + "\n    return 1;\n}\n"
    (output/'sound_bank_monitor.inc').write_text(notice+snd_body,encoding='utf-8',newline='\n')
    (output/'sound_bank_monitor.patch').write_text(''.join(difflib.unified_diff(
        snd_old.splitlines(True),snd_new.splitlines(True),fromfile='system.c:bhSysCallSndMonitor/bank-switch',
        tofile='sound_bank_monitor.inc:source_sound_bank_monitor')),encoding='utf-8',newline='\n')
    (output/'sound_bank_monitor.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'bhSysCallSndMonitor','source_file':'system.c','complete':False,
        'source_scope':'entire sdm_flg/sdm_mode request switch, excluding soft reset and ExecSoundSystemMonitor tail',
        'source_function_sha256':hashlib.sha256(snd_full.encode()).hexdigest(),
        'source_slice_sha256':hashlib.sha256(snd_old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(snd_new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(snd_body.encode()).hexdigest(),
        'generated_symbol':'source_sound_bank_monitor','replacements':snd_replacements,
        'inverse_matches_source':True,'owner':'live native SYS sdm_flg/sdm_mode; task21 requests, existing Vsync room/arms progression',
        'boundary':'checked native requests; common reservation survives unaccepted WAITING; request gates resume only their own room1/voice4/arms2 reservation; completion gates remain busy; voice request4 advances at Vsync; independent actor sync subset shares consumer; soft-reset/full loader/IOP timing remain open'}]},indent=2)+'\n',encoding='utf-8',newline='\n')



def generate_user_sound_controls(output, notice, spatial):
    """Whole event/set/reset bodies on the existing live sound owners."""
    import difflib
    evidence, patches, event_parts, control_parts = [], [], [], []

    def record(filename, name, old, new, destination):
        spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
                      source=old[i:j], adapted=new[a:b])
                 for op,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
                 if op != "equal"]
        inverse = new
        for span in reversed(spans):
            a,b = span["adapted_start"],span["adapted_end"]
            if inverse[a:b] != span["adapted"]: raise ValueError(name + " inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError(name + " inverse differs")
        evidence.append(dict(function=name, source_file=filename, complete=True,
            source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
            output=destination, reversible_spans=spans, inverse_matches_source=True))
        patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile=filename+":"+name,tofile=destination,n=100000))

    events = source("src/ps2/veronica/prog/event.c")
    for name, call, args in [
        ("bh3dSoundFlagSet", "Set3dSoundFlag(v0, v1, v2);", "0u,v0,v1,v2,0,0"),
        ("bhSoundVolumeSet", "SetUserSoundVolume(v0, v1, v2, v3, v4);", "1u,v0,v1,v2,v3,v4"),
        ("bhSoundFlagReSet", "Reset3dSoundFlag();", "2u,0,0,0,0,0")]:
        old = extract(events,name)
        new = replace_checked(old,"unsigned int "+name+"()",
            "static int source_"+name+"(RecvxEventRuntime *r,const unsigned char **cursor)")
        new = new.replace("bhScePtr", "(*cursor)")
        new = replace_checked(new,call,
            "const int service = r->sound_control ? r->sound_control(r->sound_control_context,"+args+") : -1;\n"
            "    if (service) return service == -2 ? -1 : -2;")
        event_parts.append(new)
        record("event.c",name,old,new,"event_sound_controls.inc")

    # bhInitMidiSlotSet consumes both operands and padding before the call.
    # CustomMidiSlotDef returns 1 after installing the source default partition.
    name = "bhInitMidiSlotSet"
    old = extract(events, name)
    new = replace_checked(old, "unsigned int bhInitMidiSlotSet()",
        "static int source_bhInitMidiSlotSet(RecvxEventRuntime *r,const unsigned char **cursor)")
    new = new.replace("bhScePtr", "(*cursor)")
    new = replace_checked(new, "CustomMidiSlotDef(v0, v1);",
        "if (r->midi_slot_set(r->midi_slot_set_context, (unsigned)v0, (unsigned)v1) != 0) return -2;")
    event_parts.append(new)
    record("event.c",name,old,new,"event_sound_controls.inc")

    # Complete read-only source predicate; the same production owner services
    # direct instructions and Ewhile conditions without ticking audio here.
    old = extract(spatial,"CheckPlayEndAdx")
    new = replace_checked(old,"int CheckPlayEndAdx(int SlotNo)",
        "static int source_CheckPlayEndAdx(RecvxEventRuntime *r,int SlotNo)")
    new = replace_checked(new,"return AdxPlayFlag[SlotNo];",
        "return event_adx_play_flag(r,SlotNo);")
    event_parts.append(new)
    record("sdfunc.c","CheckPlayEndAdx",old,new,"event_sound_controls.inc")
    old = extract(events,"bhAdxCk")
    new = replace_checked(old,"unsigned int bhAdxCk()",
        "static int source_bhAdxCk(RecvxEventRuntime *r,const unsigned char **cursor)")
    new = new.replace("bhScePtr","(*cursor)")
    new = replace_checked(new,"return CheckPlayEndAdx(v1);",
        "(void)ret; /* Source reads the byte but never branches on it. */\n"
        "    return source_CheckPlayEndAdx(r,(int)v1);")
    event_parts.append(new)
    record("event.c","bhAdxCk",old,new,"event_sound_controls.inc")

    bg = re.search(r"short DefBg\[3\]\s*=\s*\{.*?\};",spatial,re.S)[0]
    control_parts.append(bg.replace("short DefBg", "static const short source_DefBg"))
    for name in ("Set3dSoundFlag", "Reset3dSoundFlag", "SetUserSoundVolume"):
        old = extract(spatial,name)
        new = replace_checked(old,"void "+name+"(","static int source_"+name+"(")
        new = new.replace("DefBg[", "source_DefBg[")
        # Bounds guard exactly the selected table/array, not a room allocation census.
        if name != "Reset3dSoundFlag":
            limits = {1:4,5:6,6:3,7:5,8:16}
            for kind,limit in limits.items():
                anchor = "    case %d:" % kind
                new = replace_checked(new,anchor,anchor+"\n        if (SlotNo < 0 || SlotNo >= %d) return -2;" % limit)
        if name == "Set3dSoundFlag":
            new = re.sub(r"(GsSlotInfo(?:Se|Mi)\[[^\n]+?\])\.Flag",r"\1",new)
            new = new.replace("GsSlotInfoAx->Flag", "GsSlotInfoAx[0]")
            new = re.sub(r"(GsSlotInfo(?:Se|Mi|Ax)\[[^\n]+?\] = )Flag;",r"\1(uint8_t)Flag;",new)
            new = new.replace("ObjectInfo[SlotNo].Flag = Flag;", "ObjectInfo[SlotNo].Flag = (int)Flag;")
            # Search can refuse a stale/malformed source slot after the object flag write.
            new = replace_checked(new,"        if ((No = SearchPlayingObjectSeEx(SlotNo, 0)) >= 0)",
                "        No = SearchPlayingObjectSeEx(SlotNo, 0);\n        if (No < -1) return -2;\n        if (No >= 0)")
        elif name == "SetUserSoundVolume":
            new = re.sub(r"(GsSlotInfo(?:Se|Mi)\[[^\n]+?\])\.Flag",r"\1",new)
            new = new.replace("GsSlotInfoAx->Flag", "GsSlotInfoAx[0]")
        else:
            new = replace_checked(new,"    for(i = 0; i < MaxSlotObjectSe; i++) {",
                "    if (MaxSlotObjectSe < 0 || MaxSlotObjectSe > 5) return -2;\n    for(i = 0; i < MaxSlotObjectSe; i++) {")
            new = replace_checked(new,"    for(i = 0; i < MaxSlotEventSe; i++) {",
                "    if (MaxSlotEventSe < 0 || MaxSlotEventSe > 5) return -2;\n    for(i = 0; i < MaxSlotEventSe; i++) {")
        services = {
            "SetVolumeSe2":"user_sound_se_volume", "SetPanSe":"user_sound_se_pan",
            "SetVolumeMidi2":"user_sound_midi_volume", "SetPanMidi":"user_sound_midi_pan",
            "SetVolumeAdx":"user_sound_adx_volume", "RequestSeFadeFunctionEx":"user_sound_se_fade",
            "RequestMidiFadeFunctionEx":"user_sound_midi_fade", "RequestAdxFadeFunctionEx":"user_sound_adx_fade",
            "Set3dSoundFlag":"source_Set3dSoundFlag"}
        for symbol,target in services.items():
            new = re.sub(r"(?m)^(\s*)"+symbol+r"\(([^;\n]*)\);",r"\1if ((result = "+target+r"(\2)) != 0) return result;",new)
        new = new.replace("{\n", "{\n    int result;\n",1)
        new = new[:-1] + "    return 0;\n}"
        control_parts.append(new)
        record("sdfunc.c",name,old,new,"sound_user_controls.inc")
    (output/"event_sound_controls.inc").write_text(notice+"\n\n".join(event_parts)+"\n",encoding="utf-8",newline="\n")
    (output/"sound_user_controls.inc").write_text(notice+"\n\n".join(control_parts)+"\n",encoding="utf-8",newline="\n")
    (output/"sound_user_controls.patch").write_text("".join(patches),encoding="utf-8",newline="\n")
    (output/"sound_user_controls.json").write_text(json.dumps(dict(upstream=PIN,functions=evidence,
        DefBg_source_sha256=hashlib.sha256(bg.encode()).hexdigest(),
        caller="RM3000 event8 ev190 RDX1e2ed6..1e2eee and1e3170; static reached-route successors, not runtime claim",
        owner="existing byte GsSlotInfo arrays / SeInfo / MidiInfo / ObjectInfo; BGM runtime.source[0]",
        boundary="original per-service order, type8 write-before-search, reset loop names preserved; late refusal retains prefix until terminal sound retirement",
        midi_partition="RM9321 scenario0 EVT+0x1a0, opcode75 -> CustomMidiSlotDef, including original default 1/4",
        registration="six prior plus two ADX predicate and one MIDI caller complete identities pending historical dedup; B/P/M totals unchanged",
        adx_predicate="RM5001 event4 RDX1be4f4 slot1; complete6-byte decoder, ret byte read/unused; source playback flag from same native slot owner, pure query; task21 handles completion; runtime unverified"),indent=2)+"\n",encoding="utf-8",newline="\n")



def generate_native_event_se(output, notice):
    import difflib
    old = extract(source("src/ps2/veronica/prog/sdfunc.c"), "CallNativeEventSe")
    new = old.replace("int CallNativeEventSe(int SlotNo, NJS_POINT3* pPos, int SeNo, int Mode)", "static int source_CallNativeEventSe(RecvxGameSoundContext *sound,int SlotNo,const float pPos[3],int SeNo,int Mode)")
    new = new.replace("RequestInfo.BankNo = (SeNo / 256) & 0xF;", "RequestInfo.BankNo = (char)((SeNo / 256) & 0xF);")
    new = new.replace("RequestInfo.ListNo = SeNo;", "RequestInfo.ListNo = (char)(uint8_t)SeNo;")
    new = new.replace("Get3DSoundParameter(&CameraPos, pPos, &RequestInfo.Pan, &RequestInfo.Volume, &Distance, 0);", "if (recvx_game_sound_footstep_spatial(sound,pPos,&RequestInfo.Pan,&RequestInfo.Volume,&Distance)) return -2;")
    new = new.replace("GsSlotInfoMi[SlotDef[SlotNo]].Flag", "GsSlotInfoMi[SlotDef[SlotNo]]")
    new = new.replace("ExPlayMidi(&RequestInfo);", "return native_event_midi_submit(sound,&RequestInfo);")
    new = new.replace("return native_event_midi_submit(sound,&RequestInfo);\n    \n    return 0;", "return native_event_midi_submit(sound,&RequestInfo);")
    spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=old[a:b],adapted=new[c:d]) for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for x in reversed(spans): inverse = inverse[:x['adapted_start']] + x['source'] + inverse[x['adapted_end']:]
    if inverse != old: raise ValueError("CallNativeEventSe inverse")
    (output/'native_event_se.inc').write_text(notice+new+'\n',encoding='utf8',newline='\n')
    (output/'native_event_se.json').write_text(json.dumps(dict(function='CallNativeEventSe',complete=True,source_sha256=hashlib.sha256(old.encode()).hexdigest(),generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,owner='same RequestInfo MidiInfo GsSlotInfoMi ports and existing begin_midi_play/FIFO'),indent=2)+'\n',encoding='utf8',newline='\n')
    (output/'native_event_se.patch').write_text(''.join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sdfunc.c:CallNativeEventSe',tofile='native_event_se.inc')),encoding='utf8',newline='\n')

def main():
    if (
        source_pin()
        != PIN
    ):
        raise ValueError("Game sound pin changed")
    declarations = []
    for path, names in [
        ("types.h", ["Object", "ObjectSlot", "NO_NAME_30", "EnemySlot", "Enemy"]),
        ("sdfunc.h", ["RM_SNDENV", "SND_CMD"]),
        ("sdc.h", ["SDS_INFO"]),
    ]:
        text = source("include/ps2/veronica/prog/" + path)
        for name in names:
            declarations.append(
                re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", text, re.S)[0]
            )
    notice = "/* Generated from AshfordFamily/recvx-decomp " + PIN + ".\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    parts = [notice + '#include "game_sound_host.h"\n#include <limits.h>']
    evidence = []
    spatial = source("src/ps2/veronica/prog/sdfunc.c")
    # Keep slot selection and the complete request tail source-owned. Spatial
    # preparation and checked device delivery remain existing host services.
    slot_old = extract(spatial, "GetPlayerActionSeSlotNo")
    slot_new = slot_old.replace("int GetPlayerActionSeSlotNo(int Type, int Id)",
        "static int recvx_source_action_slot(int Type,int Id,int switches[3])")
    slot_new = slot_new.replace("PlayerFootStepSwitch", "switches")
    slot_new = slot_new[:-1] + "    return -1; /* Checked caller admits types0..3. */\n}"
    foot = extract(spatial, "CallPlayerFootStepSeEx")
    tables = foot[foot.index("short WalkPitchTbl"):foot.index("float Distance;")]
    tail = foot[foot.index("RequestInfo.SlotNo ="):foot.index("ExPlaySe(&RequestInfo);")]
    foot_old = tables + tail
    foot_new = tail.replace("GetPlayerActionSeSlotNo(Type, Id)",
        "recvx_source_action_slot(Type,Id,switches)")
    foot_new = foot_new.replace("GsSlotInfoSe[RequestInfo.SlotNo].Flag", "slot_flags")
    foot_new = foot_new.replace("Room_SoundEnv.VolPlayerAction", "room_volume")
    foot_new = foot_new.replace("rand()", "((int)random_sample)")
    foot_new = foot_new.replace("RequestInfo", "(*request)")
    foot_new = replace_checked(foot_new, "(*request).ListNo = FloorType;",
        "(*request).ListNo = (char)(uint8_t)FloorType;")
    foot_new = replace_checked(foot_new, "(*request).Volume += room_volume;",
        "(*request).Volume = (char)(uint8_t)((int)(*request).Volume + room_volume);")
    foot_new = ("void recvx_source_footstep_request(int FloorType,int Type,int Flag,int Id,\n"
        "int switches[3],unsigned random_sample,unsigned slot_flags,int room_volume,SND_REQ *request) {\n" +
        tables + foot_new + "\n}")
    action_old = extract(spatial, "CallPlayerActionSe")
    action_new = action_old.replace("void CallPlayerActionSe(int SeNo, int Flag)",
        "int recvx_source_player_action_sound(void *context,int SeNo,int Flag,const float position[3])")
    action_new = action_new.replace("CallPlayerFootStepSeEx(SeNo, 3, Flag, 0, &PlayerPos);",
        "return recvx_game_sound_action_delivery(context,SeNo,3,Flag,0,position);")
    complete_foot, foot_replacements = adapt_complete_footstep(foot)
    weapon = extract(spatial, "CallPlayerWeaponSeEx")
    complete_weapon, weapon_replacements = adapt_complete_weapon(weapon)
    voice = extract(spatial, "CallPlayerVoice")
    complete_voice, voice_replacements = adapt_complete_voice(voice)
    action_bodies = [("GetPlayerActionSeSlotNo",slot_old,slot_new),
        ("CallPlayerFootStepSeEx/request-tail",foot_old,foot_new),
        ("CallPlayerActionSe",action_old,action_new),
        ("CallPlayerFootStepSeEx",foot,complete_foot),
        ("CallPlayerWeaponSeEx",weapon,complete_weapon),
        ("CallPlayerVoice",voice,complete_voice)]
    for name, old_body, new_body in action_bodies:
        parts.append(new_body)
        evidence.append({"name":name,"file":"sdfunc.c",
            "sha256":hashlib.sha256(old_body.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new_body.encode()).hexdigest(),"unchanged":False})
        if name == "CallPlayerFootStepSeEx":
            evidence[-1].update({"complete": True, "complete_body": True,
                "source_symbol": name, "source_scope": "complete-function",
                "source_file": "src/ps2/veronica/prog/sdfunc.c",
                "generated_symbol": "recvx_source_player_footstep",
                "replacements": [list(row[:2]) for row in foot_replacements],
                "replacement_counts": [row[2] for row in foot_replacements],
                "inverse_matches_source": True,
                "owner": "live RequestInfo, session footstep_switch and shared SYS random_state",
                "boundary": "checked spatial/submission services; source prefix retained on refusal"})
        if name == "CallPlayerWeaponSeEx":
            evidence[-1].update({"complete": True, "complete_body": True,
                "source_symbol": name, "source_scope": "complete-function",
                "source_file": "src/ps2/veronica/prog/sdfunc.c",
                "generated_symbol": "recvx_source_player_weapon",
                "replacements": [list(row[:2]) for row in weapon_replacements],
                "replacement_counts": [row[2] for row in weapon_replacements],
                "inverse_matches_source": True,
                "owner": "live RequestInfo and session weapon_switch; real arms SPQ request gate",
                "boundary": "checked source mode0 setup/submission services; source prefix retained on refusal"})
        if name == "CallPlayerVoice":
            evidence[-1].update({"complete": True, "complete_body": True,
                "source_symbol": name, "source_scope": "complete-function",
                "source_file": "src/ps2/veronica/prog/sdfunc.c",
                "generated_symbol": "recvx_source_player_voice",
                "replacements": [list(row[:2]) for row in voice_replacements],
                "replacement_counts": [row[2] for row in voice_replacements],
                "inverse_matches_source": True,
                "owner": "live RequestInfo and session PlayerPos snapshot; existing player voice bank owner",
                "boundary": "checked source mode0 setup/submission services; source prefix retained on refusal"})
    # Eleven whole enemy request/continuous-control bodies use the live original owners.
    enemy_sources = [(name, "sdfunc.c", spatial) for name in (
        "RequestEnemySeBasic", "RequestEnemySe", "ChechPlayEnemySe", "SearchPlayingEnemySe",
        "SearchFreeEnemySeSlot", "CheckPlaySameSe", "RegistEnemySlot", "CallEnemySeMain", "ExecEnemySeManager")]
    enemy_sources += [(name, "sdc.c", source("src/ps2/veronica/prog/sdc.c"))
        for name in ("StopFadeSe", "CheckFadeEndSe")]
    for name, filename, original in enemy_sources:
        enemy_old = extract(original, name)
        enemy_new, enemy_replacements, enemy_symbol, enemy_spans = adapt_complete_enemy(name, enemy_old)
        parts.append(enemy_new)
        action_bodies.append((name, enemy_old, enemy_new))
        evidence.append({"name": name, "file": filename,
            "sha256": hashlib.sha256(enemy_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(enemy_new.encode()).hexdigest(),
            "unchanged": enemy_old == enemy_new, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "inverse_spans": enemy_spans,
            "source_file": "src/ps2/veronica/prog/" + filename,
            "generated_symbol": enemy_symbol,
            "replacements": [list(row[:2]) for row in enemy_replacements],
            "replacement_counts": [row[2] for row in enemy_replacements],
            "inverse_matches_source": True,
            "owner": "live EnemyInfo[128],RequestList[128],MaxRequestList,EnemySlotInfo[6],RequestInfo,SeInfo[20]",
            "boundary": "source-ordered request-time spatial,task21 collision,status/stop/play/fade; failed prefix survives room bind until sound-session retirement"})
    # Whole source command3 owns reset, five real Stop crossings and flag tail.
    start_init_old = extract(spatial, "Com_StartInitScript")
    start_init_new, start_init_replacements, start_init_spans = adapt_complete_sound_start_init(start_init_old)
    parts.append(start_init_new)
    action_bodies.append(("Com_StartInitScript", start_init_old, start_init_new))
    evidence.append({"name": "Com_StartInitScript", "file": "sdfunc.c",
        "sha256": hashlib.sha256(start_init_old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(start_init_new.encode()).hexdigest(),
        "unchanged": False, "complete": True, "complete_body": True,
        "source_symbol": "Com_StartInitScript", "source_scope": "complete-function",
        "source_file": "src/ps2/veronica/prog/sdfunc.c",
        "generated_symbol": "recvx_source_sound_start_init", "inverse_spans": start_init_spans,
        "replacements": [list(row[:2]) for row in start_init_replacements],
        "replacement_counts": [row[2] for row in start_init_replacements],
        "inverse_matches_source": True,
        "owner": "live StartInitScriptFlag,EnemyInfo,ObjectInfo,ObjectSlotInfo,GS flags and existing MIDI Stop FIFO/driver; terminal source refusal owner",
        "caller": "source_bhInitEvent -> recvx_game_sound_command(3) -> recvx_source_sound_start_init",
        "boundary": "source reset/Stop3..7/flag-tail order and accepted failure prefix; derived reset hook; high pending play ordering remains checked required; nested optional TARGET_PC cheat_warp_sound excluded"})
    se_source = source("src/ps2/veronica/prog/sdc.c")
    # Whole source Play controllers publish route/bank/list/request in original
    # order even when the preceding old-route Stop cannot be accepted.
    play_hashes = []
    for name, play_file in (("PlayMidi", "sdc.c"), ("sdMidiPlay", "ps2_sg_sd.c")):
        play_source = se_source if play_file == "sdc.c" else source("src/ps2/veronica/prog/" + play_file)
        play_old = extract(play_source, name)
        play_new, play_replacements, play_symbol, play_spans = adapt_complete_midi_play(name, play_old)
        parts.append(play_new)
        play_hashes.append((hashlib.sha256(play_old.encode()).hexdigest(), hashlib.sha256(play_new.encode()).hexdigest()))
        action_bodies.append((name, play_old, play_new))
        evidence.append({"name": name, "file": play_file,
            "sha256": hashlib.sha256(play_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(play_new.encode()).hexdigest(),
            "unchanged": False, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "source_file": "src/ps2/veronica/prog/" + play_file,
            "generated_symbol": play_symbol, "inverse_spans": play_spans,
            "replacements": [list(row[:2]) for row in play_replacements],
            "replacement_counts": [row[2] for row in play_replacements],
            "inverse_matches_source": True,
            "owner": "actual production MidiInfo/RecvxMidiPort with checked queue activity and existing ordered Stop/Start FIFO; no new state or scheduler; isolated APIs retain their separate owner contract",
            "caller": "shared production MIDI Start callers -> recvx_source_midi_play -> recvx_source_sd_midi_play -> existing checked Stop FIFO and Start service",
            "boundary": "original Flag/ListNo sentinel then initialization/typed handle/activity/old Stop/route2-8-9/sequence/bank/request order; checked old Stop rejection is returned only after all authored CPU writes; null=-2/no-init=-1; production caller admits typed pointer and route range; isolated/selfcheck retains separate midi_play_stage and does not call this complete lower; no full server/IOP timing claim"})
    # Native evidence lookup is derived from the two whole bodies, not a source body.
    parts.append("const char *recvx_source_midi_play_hash(int lower,int adapted)\n{\n"
        + "    static const char *const hashes[2][2] = {\n"
        + "\n".join('        {"' + a + '","' + b + '"},' for a, b in play_hashes)
        + "\n    };\n    return (unsigned)lower<=1u && (unsigned)adapted<=1u ? hashes[lower][adapted] : 0;\n}\n")
    # Complete StopMidi/sdMidiStop share the admitted live slot/work owner.
    # The lower crossing retains host required/malformed categories and FIFO order.
    for name, stop_file in (("StopMidi", "sdc.c"), ("sdMidiStop", "ps2_sg_sd.c")):
        stop_source = se_source if stop_file == "sdc.c" else source("src/ps2/veronica/prog/" + stop_file)
        stop_old = extract(stop_source, name)
        stop_new, stop_replacements, stop_symbol, stop_spans = adapt_complete_midi_stop(name, stop_old)
        parts.append(stop_new)
        action_bodies.append((name, stop_old, stop_new))
        evidence.append({"name": name, "file": stop_file,
            "sha256": hashlib.sha256(stop_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(stop_new.encode()).hexdigest(),
            "unchanged": False, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "source_file": "src/ps2/veronica/prog/" + stop_file,
            "generated_symbol": stop_symbol, "inverse_spans": stop_spans,
            "replacements": [list(row[:2]) for row in stop_replacements],
            "replacement_counts": [row[2] for row in stop_replacements],
            "inverse_matches_source": True,
            "owner": "actual live MidiInfo/MidiHandle/RecvxMidiPort and existing ordered low FIFO; no new state or scheduler",
            "caller": "shared game_sound_stop_midi -> recvx_source_midi_stop -> recvx_source_sd_midi_stop -> checked Stop FIFO service",
            "boundary": "original Flag then initialization/handle/Stop order; typed x64 handle lookup replaces PS2 double indirection; source success/null/no-init categories and checked host rejection retained; idle/resource/device admission remains host-owned; no SdrBgmStop body claim"})
    # Whole source pan setter is shared by live object and existing staged
    # Event/background/system/typewriter/door/continuous control callers.
    pan_set_old = extract(se_source, "SetPanMidi2")
    pan_set_new, pan_set_replacements, pan_set_spans = adapt_complete_midi_pan_set(pan_set_old)
    parts.append(pan_set_new)
    action_bodies.append(("SetPanMidi2", pan_set_old, pan_set_new))
    evidence.append({"name": "SetPanMidi2", "file": "sdc.c",
        "sha256": hashlib.sha256(pan_set_old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(pan_set_new.encode()).hexdigest(),
        "unchanged": False, "complete": True, "complete_body": True,
        "source_symbol": "SetPanMidi2", "source_scope": "complete-function",
        "source_file": "src/ps2/veronica/prog/sdc.c",
        "generated_symbol": "recvx_source_midi_pan_set", "inverse_spans": pan_set_spans,
        "replacements": [list(row[:2]) for row in pan_set_replacements],
        "replacement_counts": [row[2] for row in pan_set_replacements],
        "inverse_matches_source": True,
        "owner": "caller-selected live MidiInfo/RecvxMidiPort or existing isolated staged copies; original source gate and lower-write-before-Pan order",
        "caller": "shared midi_set_pan -> object ExPlayMidi,Event7,continuous controls,background,system,typewriter,door",
        "boundary": "whole source Flag/PanFunc/FadeFunc gate; checked immediate CPU lower driver with explicit float/int/byte conversion; unsupported timed driver retains required; no new scheduler,device or gameplay owner"})
    # Whole ExPlayMidi owns its authored control order; accepted playback
    # remains with the existing caller's checked transport/resource owner.
    ex_midi_old = extract(se_source, "ExPlayMidi")
    ex_midi_new, ex_midi_replacements, ex_midi_spans = adapt_complete_ex_play_midi(ex_midi_old)
    parts.append(ex_midi_new)
    action_bodies.append(("ExPlayMidi", ex_midi_old, ex_midi_new))
    evidence.append({"name": "ExPlayMidi", "file": "sdc.c",
        "sha256": hashlib.sha256(ex_midi_old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(ex_midi_new.encode()).hexdigest(),
        "unchanged": False, "complete": True, "complete_body": True,
        "source_symbol": "ExPlayMidi", "source_scope": "complete-function",
        "source_file": "src/ps2/veronica/prog/sdc.c",
        "generated_symbol": "recvx_source_ex_play_midi", "inverse_spans": ex_midi_spans,
        "replacements": [list(row[:2]) for row in ex_midi_replacements],
        "replacement_counts": [row[2] for row in ex_midi_replacements],
        "inverse_matches_source": True,
        "owner": "caller-selected actual live MidiInfo slot and RecvxMidiPort; RequestInfo remains original shared source work; no new scheduler",
        "caller": "task21 -> complete CallObjectSe2 -> recvx_game_sound_object_midi -> recvx_source_ex_play_midi",
        "boundary": "source registered gate and pan/volume/pitch/speed/Fx/Play order; checked lower crossings retain accepted prefixes/categories; existing low FIFO owns Start/CHG/Stop; broader generic/staged callers and high/low ordering remain open"})
    # Complete MIDI requests replace shared handwritten live/staged arithmetic.
    for name in ("RequestMidiFadeFunctionEx", "RequestMidiPanFunctionEx"):
        request_old = extract(se_source, name)
        request_new, request_replacements, request_symbol, request_spans = adapt_complete_midi_request(name, request_old)
        parts.append(request_new)
        action_bodies.append((name, request_old, request_new))
        evidence.append({"name": name, "file": "sdc.c",
            "sha256": hashlib.sha256(request_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(request_new.encode()).hexdigest(),
            "unchanged": False, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "source_file": "src/ps2/veronica/prog/sdc.c",
            "generated_symbol": request_symbol, "inverse_spans": request_spans,
            "replacements": [list(row[:2]) for row in request_replacements],
            "replacement_counts": [row[2] for row in request_replacements],
            "inverse_matches_source": True,
            "owner": "caller-selected SDS_INFO: actual live MidiInfo slot or existing isolated atomic Event/control copy; no new state owner",
            "caller": "shared midi_fade_request/midi_pan_request -> Event/background/system/object/room-fade live or staged owner",
            "boundary": "pre-admitted pointer/value domain; source order and frame-zero retained speed; backend/queue acceptance remains with existing callers"})
    for name, generated_symbol in [("ExPlaySe", "recvx_source_ex_play_se"),
                                    ("SetPanSe2", "recvx_source_se_pan"),
                                    ("SetVolumeSeEx", "recvx_source_se_volume"),
                                    ("RequestSeFadeFunctionEx", "recvx_source_se_fade_request")]:
        se_old = extract(se_source, name)
        se_new, se_replacements = adapt_complete_se(name, se_old)
        parts.append(se_new)
        action_bodies.append((name, se_old, se_new))
        evidence.append({"name": name, "file": "sdc.c",
            "sha256": hashlib.sha256(se_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(se_new.encode()).hexdigest(),
            "unchanged": False, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "source_file": "src/ps2/veronica/prog/sdc.c",
            "generated_symbol": generated_symbol,
            "replacements": [list(row[:2]) for row in se_replacements],
            "replacement_counts": [row[2] for row in se_replacements],
            "inverse_matches_source": True,
            "owner": "shared live SeInfo and native per-slot SHOT control owner",
            "boundary": "checked source-ordered lower driver/play services; accepted control prefixes retained"})
    # Hash literals are derived provenance only, not another control owner.
    control_hashes = []
    # Whole original managers execute once on the common live Vsync/smoke owner.
    for name in ("ExecSoundFadeManager", "ExecSoundPanManager"):
        manager_old = extract(se_source, name)
        manager_new, manager_replacements, manager_symbol, manager_spans = adapt_complete_continuous(name, manager_old)
        parts.append(manager_new)
        control_hashes.append((hashlib.sha256(manager_old.encode()).hexdigest(), hashlib.sha256(manager_new.encode()).hexdigest()))
        action_bodies.append((name, manager_old, manager_new))
        evidence.append({"name": name, "file": "sdc.c",
            "sha256": hashlib.sha256(manager_old.encode()).hexdigest(),
            "source_function_sha256": hashlib.sha256(manager_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(manager_new.encode()).hexdigest(),
            "unchanged": False, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "source_file": "src/ps2/veronica/prog/sdc.c",
            "generated_symbol": manager_symbol, "inverse_spans": manager_spans,
            "replacements": [list(row[:2]) for row in manager_replacements],
            "replacement_counts": [row[2] for row in manager_replacements],
            "inverse_matches_source": True,
            "owner": "live MidiInfo[8]/SeInfo[20], existing MIDI FIFO/native port and SHOT device owner; one cold-session refusal receipt",
            "caller": "Vsync/explicit smoke -> recvx_game_sound_tick -> complete fade then pan on the common live owner",
            "cursor": "lane0=MIDI/lane1=SE; service0=arithmetic/1=Stop/2=Volume/3=Pan",
            "boundary": "whole MIDI8 then SE20 loops; source arithmetic/count/terminal stop/clear/lower order; reached lower services preserve categories and accepted prefix; live SE pan without device ownership remains required",
            "promotes_partial": "ExecSoundFadeManager/SE-loop" if name == "ExecSoundFadeManager" else None})
    parts.append("const char *recvx_source_sound_control_hash(unsigned phase,unsigned adapted)\n{\n"
        + "    static const char *const hashes[2][2] = {\n"
        + "\n".join('        {"' + a + '","' + b + '"},' for a, b in control_hashes)
        + "\n    };\n    return phase>=1u && phase<=2u && adapted<=1u ? hashes[phase-1u][adapted] : 0;\n}\n")
    # Isolated historical SE inspection keeps its original contract. It has no
    # production scheduler and is excluded from P after full Fade promotion.
    fade_manager = extract(se_source, "ExecSoundFadeManager")
    fade_slice, fade_body, fade_adapted, fade_replacements, fade_prefix, fade_suffix = adapt_se_fade_loop(fade_manager)
    parts.append(fade_body)
    action_bodies.append(("ExecSoundFadeManager/SE-loop", fade_slice, fade_body))
    evidence.append({"name": "ExecSoundFadeManager/SE-loop", "file": "sdc.c",
        "sha256": hashlib.sha256(fade_slice.encode()).hexdigest(),
        "source_function_sha256": hashlib.sha256(fade_manager.encode()).hexdigest(),
        "source_slice_sha256": hashlib.sha256(fade_slice.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(fade_body.encode()).hexdigest(),
        "generated_slice_sha256": hashlib.sha256(fade_adapted.encode()).hexdigest(),
        "unchanged": False, "complete": False, "complete_body": False,
        "source_symbol": "ExecSoundFadeManager", "source_scope": "SE20-loop",
        "source_file": "src/ps2/veronica/prog/sdc.c",
        "source_slice": "for(i = 0; i < 20; i++) through before return ReturnCode",
        "generated_symbol": "recvx_source_se_fade_tick",
        "replacements": [list(row[:2]) for row in fade_replacements],
        "replacement_counts": [row[2] for row in fade_replacements],
        "wrapper_prefix": fade_prefix, "wrapper_suffix": fade_suffix,
        "inverse_matches_source": True,
        "owner": "live SeInfo and existing per-slot SHOT driver/device owner",
        "boundary": "Isolated historical inspection only; checked stop/volume preserve source prefixes",
        "production": False, "count_in_partial": False,
        "superseded_by": "ExecSoundFadeManager",
        "counting": "excluded compatibility slice after complete Fade promotion"})
    for name, size, padding in [("ThreeDVolTbl", 510, 1),
                                ("PanTbl360", 68, 4), ("PanTbl360Vol", 68, 4)]:
        declaration = re.search(r"char " + name + r"\[" + str(size) +
                                r"\].*?=\s*\{([^}]+)\};", spatial, re.S)
        if not declaration:
            raise ValueError(f"Missing spatial table {name}")
        values = re.findall(r"0x[0-9A-Fa-f]+", declaration[1])
        if len(values) != size:
            raise ValueError(f"Spatial table size changed: {name}")
        parts.append(f"const uint8_t Recvx{name}[{size + padding}] = {{" +
                     ",".join(values + ["0"] * padding) + "};")
        evidence.append({"name": name, "file": "sdfunc.c",
                         "sha256": hashlib.sha256(declaration[0].encode()).hexdigest(),
                         "unchanged": False, "adaptation": "unsigned byte storage plus ELF-verified zero padding"})
    for path, names in [
        (
            "sdfunc.c",
            [
                "InitGameSoundSystem",
                "SetRoomSoundCaseNo",
                "GetRoomSoundCaseNo",
                "ResetEnemySeInfo",
                "ResetObjectSeInfo",
                "CustomMidiSlotDef",
                "ResetRoomSoundEnvParam",
                "ResetSoundComInfo",
                "AllStopEnemySe",
                "StopEnemySe",
                "SetRoomSoundFxLevel",
                "SetRoomSoundFxLevelEx",
                "PlayBgm2",
                "StopBgm2",
            ],
        ),
        (
            "sdc.c",
            ["InitMidiInfo", "RegistMidiSlot", "FreeMidiSlot", "SetVolumeMidi2", "SetVolumeMidiEx",
             "RequestMidiFadeFunction", "RequestSeFadeFunction", "StopFadeMidi"],
        ),
    ]:
        text = source("src/ps2/veronica/prog/" + path)
        for name in names:
            original = extract(text, name)
            body = original
            if name == "AllStopEnemySe":
                body = replace_checked(body, "void AllStopEnemySe(void)", "int AllStopEnemySe(void)")
                body = replace_checked(body, "    int i;", "    int i;\n    int result;")
                body = replace_checked(body, "RequestSeFadeFunction(DefEne[i], 2, 0xC8);",
                    "if ((result = recvx_game_sound_enemy_modal_fade(i, DefEne[i], 2, 0xC8)) != 0) return result;")
                body = replace_checked(body, "StopEnemySe(i);",
                    "if ((result = StopEnemySe(i)) != 0) return result;")
                body = body[:-1] + "    return 0;\n}"
                action_bodies.append((name, original, body))
            elif name == "StopEnemySe":
                body = replace_checked(body, "void StopEnemySe(int SlotNo)", "int StopEnemySe(int SlotNo)")
                body = replace_checked(body, "    StopSe(DefEne[SlotNo]);",
                    "    if (SlotNo < 0 || SlotNo >= 6) return -2;\n    return recvx_game_sound_enemy_modal_stop(SlotNo, DefEne[SlotNo]);")
                action_bodies.append((name, original, body))
            if name == "SetVolumeMidiEx":
                body = replace_checked(body, "sdMidiSetVol(MidiHandle[SlotNo], Volume, DelayTime);",
                    "sdMidiSetVol(MidiHandle[SlotNo], (signed char)(uint8_t)(int)Volume, DelayTime);")
                body = replace_checked(body, "RequestMidiFadeFunctionEx(SlotNo, -1, Volume, MidiInfo[SlotNo].FadeCntMax);",
                    "RequestMidiFadeFunctionEx(SlotNo, -1, (int)Volume, MidiInfo[SlotNo].FadeCntMax);")
                body = replace_checked(body, "sdMidiSetVol(MidiHandle[SlotNo], MidiInfo[SlotNo].Volume, 0);",
                    "sdMidiSetVol(MidiHandle[SlotNo], (signed char)(uint8_t)(int)MidiInfo[SlotNo].Volume, 0);")
                action_bodies.append((name, original, body))
            parts.append(body)
            evidence.append(
                {
                    "name": name,
                    "file": path,
                    "sha256": hashlib.sha256(original.encode()).hexdigest(),
                    "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                    "unchanged": body == original,
                }
            )
            if name in ("AllStopEnemySe", "StopEnemySe"):
                import difflib
                spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
                    source=original[i:j], adapted=body[a:b])
                    for op,i,j,a,b in difflib.SequenceMatcher(None,original,body,autojunk=False).get_opcodes()
                    if op != "equal"]
                inverse = body
                for span in reversed(spans):
                    a,b = span["adapted_start"],span["adapted_end"]
                    if inverse[a:b] != span["adapted"]: raise ValueError("Modal stop inverse span drift")
                    inverse = inverse[:a]+span["source"]+inverse[b:]
                if inverse != original: raise ValueError("Modal stop full inverse drift")
                evidence[-1].update({"adaptation": "checked actual source fade/stop crossings; original per-slot clear order and final vibration retained",
                    "reversible_spans": spans, "inverse_matches_source": True,
                    "owner": "live EnemySlotInfo and SeInfo; one source controller for production and independent preflight facade",
                    "already_registered_complete": True, "M_complete": 0})
            if name == "SetVolumeMidiEx":
                evidence[-1]["adaptation"] = "Explicit original float-to-int truncation then low-byte driver conversion and float-to-fade-int truncation; keep switch fallthrough and write order"
    # Complete registration/search/retirement family shares authoritative
    # ObjectInfo/ObjectSlotInfo/ObjectReqList with the existing reset owner.
    for name in ("RegistObjectSe", "SearchPlayingObjectSeEx", "FreeObjectSe"):
        old_object = extract(spatial, name)
        new_object = old_object
        if name == "RegistObjectSe":
            new_object = replace_checked(new_object, "oip->Prio = Prio;", "oip->Prio = (char)Prio;")
            new_object = replace_checked(new_object, "ObjectReqList[i] = ObjectNo;",
                "ObjectReqList[i] = (unsigned char)ObjectNo;")
        if name == "SearchPlayingObjectSeEx":
            new_object = replace_checked(new_object, "        if ((osp->Flag != 0)",
                "        if (recvx_game_sound_object_slot_index(i)) return -2;\n        if ((osp->Flag != 0)")
        if name == "FreeObjectSe":
            new_object = new_object.replace("void FreeObjectSe(int ObjectNo)",
                "int recvx_source_free_object_se(int ObjectNo)")
            # Source copies the inactive list tail (including index16 at
            # capacity). Keep live ordering without reading beyond storage.
            new_object = new_object.replace("ObjectReqList[i + 1]",
                "(i + 1 < 16 ? ObjectReqList[i + 1] : 0)")
            new_object = replace_checked(new_object, "    SlotNo = SearchPlayingObjectSeEx(ObjectNo, 0);",
                "    SlotNo = SearchPlayingObjectSeEx(ObjectNo, 0);\n    if (SlotNo < -1) return -2;")
            new_object = new_object.replace("StopMidi(DefObj[SlotNo]);",
                "return recvx_game_sound_object_stop((unsigned)SlotNo);")
            new_object = new_object[:-1] + "    return 0;\n}"
        parts.append(new_object)
        evidence.append({"name": name, "file": "sdfunc.c",
            "sha256": hashlib.sha256(old_object.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(new_object.encode()).hexdigest(),
            "unchanged": old_object == new_object,
            "adaptation": "checked StopMidi/search result and bounded inactive list tail" if name == "FreeObjectSe" else
                ("Explicit source byte stores; retain registration/write order" if name == "RegistObjectSe" else "Per-index source slot range checks; retain first hit and FindFlag prefix")})
        action_bodies.append((name, old_object, new_object))
    # Whole object continuous controllers run over the same source arrays.
    for name in ("RequestObjectSeEx", "SearchPlayingObjectSe", "SearchFreeObjectSeSlot",
            "CallObjectSe2", "RegistObjectSlot", "ExecObjectSeManager"):
        object_old = extract(spatial, name)
        object_new, object_replacements, object_symbol, object_spans = adapt_complete_object(name, object_old)
        parts.append(object_new)
        action_bodies.append((name, object_old, object_new))
        evidence.append({"name": name, "file": "sdfunc.c",
            "sha256": hashlib.sha256(object_old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(object_new.encode()).hexdigest(),
            "unchanged": object_old == object_new, "complete": True, "complete_body": True,
            "source_symbol": name, "source_scope": "complete-function",
            "source_file": "src/ps2/veronica/prog/sdfunc.c", "generated_symbol": object_symbol,
            "inverse_spans": object_spans, "replacements": [list(row[:2]) for row in object_replacements],
            "replacement_counts": [row[2] for row in object_replacements], "inverse_matches_source": True,
            "owner": "live ObjectInfo[16],ObjectSlotInfo[3],ObjectReqList[16],RequestInfo,MidiInfo[8]",
            "caller": "task21 after enemy manager; Event registration0x8b and retirement0x45",
            "boundary": "Type0 checked spatial/collision/fade/pan/ordered MIDI start-control-stop; Type!=0 ADX services remain required; source loop bounds and accepted prefixes retained"})
    for table_name in ("DefObj", "DefEvt"):
        parts.append(re.search(r"short " + table_name + r"\[5\]\s*=\s*\{.*?\};", spatial, re.S)[0])
    background_old = extract(spatial, "CallBackGroundSeEx")
    background_new = adapt_sound_bank(background_old).replace(
        "void CallBackGroundSeEx(unsigned int SlotNo, int SeNo, short Timer)",
        "int recvx_source_background(void *context, unsigned int SlotNo, int SeNo, short Timer)")
    background_new = background_new.replace("return;", "return 0;").replace(
        "ExPlayMidi(&RequestInfo);", "if (recvx_game_sound_background_midi(context, &RequestInfo)) return -1;")
    background_new = replace_checked(background_new, "RequestInfo.ListNo = SeNo;",
        "RequestInfo.ListNo = (char)SeNo;")
    background_new = background_new[:-1] + "    return 0;\n}"
    parts.append(background_new)
    evidence.append({"name": "CallBackGroundSeEx", "file": "sdfunc.c",
        "sha256": hashlib.sha256(background_old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(background_new.encode()).hexdigest(), "unchanged": False})
    # The shared controller checks each real operand in authored order.
    # Count guards occur immediately before their own DefObj/DefEvt spans.
    fade_old=extract(spatial,"RequestSoundFade")
    fade_replacements=[
        ("void RequestSoundFade(int Func, int Attr, short Timer)",
         "int recvx_source_sound_fade(int Func, int Attr, short Timer)"),
        ("    int i;", "    int i;\n    int result;"),
        ("        for (i = 0; i < MaxSlotObjectSe; i++)",
         "        if (recvx_game_sound_fade_count(MaxSlotObjectSe)) return -2;\n        for (i = 0; i < MaxSlotObjectSe; i++)"),
        ("        for (i = 0; i < MaxSlotEventSe; i++)",
         "        if (recvx_game_sound_fade_count(MaxSlotEventSe)) return -2;\n        for (i = 0; i < MaxSlotEventSe; i++)"),
    ]
    for slot in (11,12,0,1,2,3,4,5):
        fade_replacements.append((f"RequestSeFadeFunction({slot}, Func, Timer);",
            f"result = recvx_game_sound_fade_se({slot}, Func, Timer); if (result) return result;"))
    for slot in ("0","1","DefObj[i]","DefEvt[i]"):
        fade_replacements.append((f"RequestMidiFadeFunction({slot}, Func, Timer);",
            f"result = recvx_game_sound_fade_midi({slot}, Func, Timer); if (result) return result;"))
    fade_replacements.extend([
        ("        for (i = 0; i < MaxSlotObjectSe; i++) \n        {",
         "        for (i = 0; i < MaxSlotObjectSe; i++) \n        {\n            if (recvx_game_sound_fade_index(i)) return -2;"),
        ("        for (i = 0; i < MaxSlotEventSe; i++) \n        {",
         "        for (i = 0; i < MaxSlotEventSe; i++) \n        {\n            if (recvx_game_sound_fade_index(i)) return -2;"),
        ("RequestMidiFadeFunctionEx(DefObj[i], -127, -64, ((Timer / 100) * 30) + (((Timer % 100) * 6) / 10));",
         "result = recvx_game_sound_fade_midi_ex(DefObj[i], -127, -64, ((Timer / 100) * 30) + (((Timer % 100) * 6) / 10)); if (result) return result;"),
        ("RequestAdxFadeFunction(0, Func, Timer);",
         "result = recvx_game_sound_fade_adx(0, Func, Timer); if (result) return result;"),
        ("RequestAdxFadeFunction(1,  Func, Timer);",
         "result = recvx_game_sound_fade_adx(1, Func, Timer); if (result) return result;"),
        ("\n}", "\n    return 0;\n}"),
    ])
    fade_new=fade_old
    for before,after in fade_replacements:
        fade_new=replace_checked(fade_new,before,after)
    departure_old=extract(spatial,"Com_ExecRoomFadeOut")
    departure_replacements=[
        ("void Com_ExecRoomFadeOut()", "int recvx_source_room_fade_out(void)"),
        ("    int FadeAttr;", "    int FadeAttr;\n    int result;"),
        ("RequestSoundFade(2, FadeAttr, 400);",
         "result = recvx_source_sound_fade(2, FadeAttr, 400); if (result) return result;"),
        ("\n}", "\n    return 0;\n}"),
    ]
    departure_new=departure_old
    for before,after in departure_replacements:
        departure_new=replace_checked(departure_new,before,after)
    import difflib
    for name,old_body,new_body in [("RequestSoundFade",fade_old,fade_new),
                                   ("Com_ExecRoomFadeOut",departure_old,departure_new)]:
        spans=[dict(source_start=i,source_end=j,adapted_start=a,adapted_end=b,
            source=old_body[i:j],adapted=new_body[a:b])
            for op,i,j,a,b in difflib.SequenceMatcher(None,old_body,new_body,autojunk=False).get_opcodes() if op!="equal"]
        inverse=new_body
        for span in reversed(spans):
            a,b=span["adapted_start"],span["adapted_end"]
            if inverse[a:b]!=span["adapted"]: raise ValueError(name+" inverse span drift")
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse!=old_body: raise ValueError(name+" inverse drift")
        parts.append(new_body)
        evidence.append({"name":name,"file":"sdfunc.c",
            "sha256":hashlib.sha256(old_body.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new_body.encode()).hexdigest(),"unchanged":False,
            "inverse_spans":spans,"inverse_matches_source":True,
            "adaptation":"checked actual fade operands; original order and partial writes retained",
            "owner":"live source SE/MIDI controls and separate existing ADX owners",
            "already_registered_complete":name=="RequestSoundFade","M_complete":int(name=="Com_ExecRoomFadeOut")})
    (WORKSPACE / "source/build/reports/data/game_sound_departure.diff").write_text("".join(
        "".join(difflib.unified_diff(a.splitlines(True),b.splitlines(True),fromfile=n+".original",tofile=n+".host"))
        for n,a,b in [("Com_ExecRoomFadeOut",departure_old,departure_new),("RequestSoundFade",fade_old,fade_new)]),
        encoding="utf-8",newline="\n")
    # Preserve the complete arrival scheduler. Only fallible host service
    # boundaries return early; preceding original writes remain committed.
    old = extract(spatial, "Com_ExecRoomFadeIn")
    new = old.replace("void Com_ExecRoomFadeIn()", "int recvx_source_room_fade_in(void *context)")
    new = new.replace("PlayBgmEx(CurrentBgmNo, 120, CurrentBgmVolume);",
                      "if (recvx_game_sound_arrival_bgm(context)) return -1;")
    new = new.replace("RequestAdxFadeFunctionEx(0, -1, CurrentBgmVolume, 42);",
                      "if (recvx_game_sound_arrival_bgm_volume(CurrentBgmVolume, 42)) return -1;")
    new = new.replace("CallBackGroundSeEx(i, CurrentBgSeNo[i], 120);",
                      "if (recvx_game_sound_arrival_background(context, i, CurrentBgSeNo[i], 120)) return -1;")
    new = new.replace("CallBackGroundSeEx(i, BgSePrmBuf[i].SeNo, BgSePrmBuf[i].Timer) ;",
                      "if (recvx_game_sound_arrival_background(context, i, BgSePrmBuf[i].SeNo, BgSePrmBuf[i].Timer)) return -1;")
    new = new.replace("RequestSoundFade(1, 0xA3, 120);",
                      "if (recvx_game_sound_arrival_fade(1, 0xA3, 120)) return -1;")
    new = new[:-1] + "    return 0;\n}"
    parts.append(new)
    evidence.append({"name": "Com_ExecRoomFadeIn", "file": "sdfunc.c",
                     "sha256": hashlib.sha256(old.encode()).hexdigest(),
                     "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
                     "unchanged": False, "adaptation": "checked host calls and defined C result; partial original writes retained"})
    import difflib
    (WORKSPACE / "source/build/reports/data/game_sound_action.diff").write_text("".join(
        "".join(difflib.unified_diff(old_body.splitlines(True),new_body.splitlines(True),
            fromfile=name+".original",tofile=name+".host"))
        for name,old_body,new_body in action_bodies),encoding="utf-8",newline="\n")
    (WORKSPACE / "source/build/reports/data/game_sound_arrival.diff").write_text("".join(difflib.unified_diff(
        old.splitlines(True),new.splitlines(True),fromfile="upstream/Com_ExecRoomFadeIn",tofile="native/Com_ExecRoomFadeIn"))+
        "".join(difflib.unified_diff(fade_old.splitlines(True),fade_new.splitlines(True),fromfile="upstream/RequestSoundFade",tofile="native/RequestSoundFade"))+
        "".join(difflib.unified_diff(background_old.splitlines(True),background_new.splitlines(True),fromfile="upstream/CallBackGroundSeEx",tofile="native/CallBackGroundSeEx")),encoding="utf-8",newline="\n")
    output = WORKSPACE / "source/build/generated"
    output.mkdir(parents=True, exist_ok=True)
    (output / "game_sound_types.h").write_text(
        '#pragma once\n#include "opening_geometry.h"\n' + "\n".join(declarations) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    (output / "game_sound.c").write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    (WORKSPACE / "source/build/reports/data/game_sound_source.json").write_text(
        json.dumps(
            {
                "upstream": PIN,
                "functions": evidence,
                "types_sha256": hashlib.sha256("\n".join(declarations).encode()).hexdigest(),
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
        newline="\n",
    )

    # The real request has observable environment writes before any file read.
    # Generate into the host owner unit so request fields have one authority.
    request_old=extract(spatial, "RequestRoomSoundBank")
    request_replacements=[
        ("void RequestRoomSoundBank(int StageNo, int RoomNo, int CaseNo)",
         "static void source_RequestRoomSoundBank(unsigned StageNo, unsigned RoomNo, unsigned CaseNo)"),
        ('sprintf(SpqFileName, "RM_%01u%02u%01u.SPQ", StageNo, RoomNo, CaseNo);',
         'snprintf(room_case_request.name, sizeof(room_case_request.name), "RM_%01u%02u%01u.SPQ", StageNo, RoomNo, CaseNo);'),
        ("SpqKeyCode", "room_case_request.key"),
        ("SpqFileReadRequestFlag", "room_case_request.active"),
    ]
    request_new=request_old
    for before,after in request_replacements:
        if request_new.count(before)!=1:raise ValueError('Room sound request source drift: '+before)
        request_new=request_new.replace(before,after)
    inverse=request_new
    for before,after in reversed(request_replacements):
        if inverse.count(after)!=1:raise ValueError('Room sound request inverse drift: '+after)
        inverse=inverse.replace(after,before)
    if inverse!=request_old:raise ValueError('Room sound request complete inverse drift')
    (output/'room_sound_request.inc').write_text(notice+request_new+'\n',encoding='utf-8',newline='\n')
    import difflib
    (output/'room_sound_request.patch').write_text(''.join(difflib.unified_diff(
        request_old.splitlines(True),request_new.splitlines(True),
        fromfile='sdfunc.c:RequestRoomSoundBank',tofile='room_sound_request.inc:source_RequestRoomSoundBank')),encoding='utf-8',newline='\n')
    (output/'room_sound_request.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'RequestRoomSoundBank','source_file':'sdfunc.c','complete':True,
        'source_sha256':hashlib.sha256(request_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(request_new.encode()).hexdigest(),
        'generated_symbol':'source_RequestRoomSoundBank','replacements':request_replacements,
        'inverse_matches_source':True,
        'owner':'existing room_case_request; source active1 retained through actual Vsync transfer/Fx completion',
        'boundary':'admitted native unsigned operands; bounded filename; source ResetRoomSoundEnvParam and key/request order; independent prepare_room remains atomic; full LoadSoundPackFile/global transfer and Monitor after-InitEvent scheduling open'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    # Source type5 header writes one environment owner in authored order.
    loader = extract(spatial, "LoadSoundPackFile")
    env_start = loader.index("            memcpy(Room_SoundEnv,")
    env_end = loader.index("\n        }", env_start)
    env_old = loader[env_start:env_end]
    env_replacements = [
        ("memcpy(Room_SoundEnv, &pSdReadBuf[pSpqHeader->Offset], sizeof(RM_SNDENV));",
         "memcpy(environment, payload, sizeof(RM_SNDENV));"),
        ("FxLevelTimer", "fx->timer"),
        ("RoomFxLevel = Room_SoundEnv.RoomFxLevel * 256;",
         "fx->target = (int)(signed char)environment->RoomFxLevel * 256;"),
        ("AddFxLevel = (RoomFxLevel - CurrentFxLevel) / 16;",
         "fx->add = (fx->target - fx->current) / 16;"),
    ]
    env_new = env_old
    for before, after in env_replacements:
        if env_new.count(before) != 1: raise ValueError("SPQ environment source drift: " + before)
        env_new = env_new.replace(before, after)
    inverse = env_new
    for before, after in reversed(env_replacements):
        inverse = inverse.replace(after, before)
    if inverse != env_old: raise ValueError("SPQ environment inverse drift")
    env_body = ("static void source_spq_environment(RM_SNDENV *environment, "
                "RecvxRoomFxState *fx, const unsigned char *payload)\n{\n" + env_new + "\n}\n")
    (output/'spq_environment.inc').write_text(notice + env_body, encoding='utf-8', newline='\n')
    (output/'spq_environment.patch').write_text(''.join(difflib.unified_diff(
        (env_old + '\n').splitlines(True), (env_new + '\n').splitlines(True),
        fromfile='sdfunc.c:LoadSoundPackFile/type5', tofile='spq_environment.inc:source_spq_environment')),
        encoding='utf-8', newline='\n')
    (output/'spq_environment.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'LoadSoundPackFile','source_file':'sdfunc.c','complete':False,
        'source_scope':'case2 type5 environment branch',
        'source_function_sha256':hashlib.sha256(loader.encode()).hexdigest(),
        'source_slice_sha256':hashlib.sha256(env_old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(env_new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(env_body.encode()).hexdigest(),
        'generated_symbol':'source_spq_environment','replacements':env_replacements,
        'inverse_matches_source':True,
        'owner':'live Room_SoundEnv/room_fx for source requests; explicit staged values for independent atomic room preparation',
        'boundary':'checked16-byte payload; source memcpy/timer/target/add order; host-valid/core projection outside source; full loader and unified serial request still open'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    # Complete player-voice request publishes to one native pending owner.
    voice_request_old = extract(spatial, "RequestPlayerVoiceSoundBank")
    voice_request_replacements = [
        ("void RequestPlayerVoiceSoundBank(int PlayerNo)", "static void source_RequestPlayerVoiceSoundBank(unsigned PlayerNo)"),
        ('sprintf(SpqFileName, "CORE_%03u.SPQ", PlayerNo);',
         'snprintf(player_voice_bank_pending.name, sizeof(player_voice_bank_pending.name), "CORE_%03u.SPQ", PlayerNo);'),
        ("SpqKeyCode", "player_voice_bank_pending.key"),
        ("SpqFileReadRequestFlag", "player_voice_bank_pending.request"),
    ]
    voice_request_new = voice_request_old
    for before, after in voice_request_replacements:
        if voice_request_new.count(before) != 1: raise ValueError("Voice request source drift: " + before)
        voice_request_new = voice_request_new.replace(before, after)
    inverse = voice_request_new
    for before, after in reversed(voice_request_replacements): inverse = inverse.replace(after, before)
    if inverse != voice_request_old: raise ValueError("Voice request inverse drift")
    (output/'voice_bank_request.inc').write_text(notice+voice_request_new+'\n',encoding='utf-8',newline='\n')
    (output/'voice_bank_request.patch').write_text(''.join(difflib.unified_diff(
        voice_request_old.splitlines(True),voice_request_new.splitlines(True),
        fromfile='sdfunc.c:RequestPlayerVoiceSoundBank',tofile='voice_bank_request.inc:source_RequestPlayerVoiceSoundBank')),encoding='utf-8',newline='\n')
    (output/'voice_bank_request.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'RequestPlayerVoiceSoundBank','complete':True,'source_file':'sdfunc.c',
        'source_sha256':hashlib.sha256(voice_request_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(voice_request_new.encode()).hexdigest(),
        'generated_symbol':'source_RequestPlayerVoiceSoundBank','replacements':voice_request_replacements,
        'inverse_matches_source':True,'owner':'one player_voice_bank_pending request/key/name; native unsigned admitted player0..3',
        'caller':'task21 -> recvx_monitor_sound_request_voice -> recvx_game_sound_prepare_player_voice',
        'boundary':'request4 survives Vsync header processing/checked FX; sound session retirement owns failed prefix'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    # Original loader cases2/3 share the checked native header/transfer owner.
    load_start = loader.index("    case 2:")
    load_end = loader.index("\n    }", load_start)
    voice_load_old = loader[load_start:load_end]
    voice_load_replacements = [
        ("pSpqHeader->Type", "header.type"),
        ("pSpqHeader->BankNo", "header.bank"),
        ("CheckSpecialBank(header.type, header.bank)", "voice_bank_special(&header)"),
        ("SetSoundData(SdTypeDef[header.type], header.bank, &pSdReadBuf[pSpqHeader->Offset], pSpqHeader->Size);",
         "const int result = voice_bank_submit(&header);\n                if (result) return result;"),
        ("            memcpy(Room_SoundEnv, &pSdReadBuf[pSpqHeader->Offset], sizeof(RM_SNDENV)); \n            \n            FxLevelTimer = 16;\n            \n            RoomFxLevel = Room_SoundEnv.RoomFxLevel * 256;\n            AddFxLevel = (RoomFxLevel - CurrentFxLevel) / 16;",
         "            const int result = voice_bank_environment(&header);\n            if (result) return result;"),
        ("SdReadMode++", "player_voice_bank_pending.read_mode++"),
        ("CheckTransComplete()", "voice_bank_transfer_pending()"),
        ("pSpqHeader++;", "if (voice_bank_advance(&header)) return -2;"),
        ("pSpqHeader->Offset", "header.offset"),
        ("bhReleaseFreeMemory(pSdReadBuf);", "/* Pending bytes stay owned through the checked FX tail. */"),
        ("SetRoomSoundFxLevelEx();", "const int result = voice_bank_finish();\n                    if (result) return result;"),
        ("SdReadMode = 0;", "player_voice_bank_pending.read_mode = 0;"),
        ("SdReadMode = 2;", "player_voice_bank_pending.read_mode = 2;"),
    ]
    voice_load_new = voice_load_old
    for before, after in voice_load_replacements:
        if not voice_load_new.count(before): raise ValueError("Voice loader source drift: " + before)
        voice_load_new = voice_load_new.replace(before, after)
    inverse = voice_load_new
    for before, after in reversed(voice_load_replacements): inverse = inverse.replace(after, before)
    if inverse != voice_load_old: raise ValueError("Voice loader inverse drift")
    voice_load_body = ("static int source_voice_bank_transfer(void)\n{\n"
        "    RecvxVoiceBankHeader header;\n    if (voice_bank_header(&header)) return -2;\n"
        "    if (header.offset && header.type != 5u && !(header.type == 2u && header.bank == 4u)) return -1;\n"
        "    switch (player_voice_bank_pending.read_mode)\n    {\n" + voice_load_new +
        "\n        break; /* Source case3 exits its enclosing switch. */\n    default: return -2;\n    }\n    return RECVX_GAME_SOUND_WAITING;\n}\n")
    (output/'voice_bank_transfer.inc').write_text(notice+voice_load_body,encoding='utf-8',newline='\n')
    (output/'voice_bank_transfer.patch').write_text(''.join(difflib.unified_diff(
        voice_load_old.splitlines(True),voice_load_new.splitlines(True),fromfile='sdfunc.c:LoadSoundPackFile/cases2-3',
        tofile='voice_bank_transfer.inc:source_voice_bank_transfer')),encoding='utf-8',newline='\n')
    (output/'voice_bank_transfer.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'LoadSoundPackFile','complete':False,'source_file':'sdfunc.c','source_scope':'complete cases2/3 transfer control; async read0/1 native service',
        'source_function_sha256':hashlib.sha256(loader.encode()).hexdigest(),
        'source_slice_sha256':hashlib.sha256(voice_load_old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(voice_load_new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(voice_load_body.encode()).hexdigest(),
        'replacements':voice_load_replacements,'inverse_matches_source':True,
        'owner':'same pending pack/cursor/mode; task21 request, Vsync once-per-frame progression; sync actor drives same consumer',
        'boundary':'bounded header offsets; supported type5/bank4 only, other types required; checked copy installation is native transfer completion; retain storage through checked FX refusal instead of freeing before it; no PS2 IOP timing claim'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    # Door request3 uses the same authored request identity and Vsync header
    # consumer, while its staged resource/CPU bytes remain under door owner.
    door_request_old = extract(spatial, "RequestDoorSoundBank")
    door_request_replacements = [
        ("void RequestDoorSoundBank(int DoorNo)", "static void source_RequestDoorSoundBank(unsigned DoorNo)"),
        ('sprintf(SpqFileName, "DOOR_%03u.SPQ", DoorNo);',
         'snprintf(door_bank_pending.name, sizeof(door_bank_pending.name), "DOOR_%03u.SPQ", DoorNo);'),
        ("CurrentDoorNo", "door_bank_pending.number"),
        ("SpqKeyCode", "door_bank_pending.key"),
        ("SpqFileReadRequestFlag", "door_bank_pending.request"),
    ]
    door_request_new = door_request_old
    for before, after in door_request_replacements:
        if door_request_new.count(before) != 1: raise ValueError("Door request source drift: " + before)
        door_request_new = door_request_new.replace(before, after)
    inverse = door_request_new
    for before, after in reversed(door_request_replacements): inverse = inverse.replace(after, before)
    if inverse != door_request_old: raise ValueError("Door request inverse drift")
    (output/'door_bank_request.inc').write_text(notice+door_request_new+'\n',encoding='utf-8',newline='\n')
    (output/'door_bank_request.patch').write_text(''.join(difflib.unified_diff(
        door_request_old.splitlines(True),door_request_new.splitlines(True),
        fromfile='sdfunc.c:RequestDoorSoundBank',tofile='door_bank_request.inc:source_RequestDoorSoundBank')),encoding='utf-8',newline='\n')
    (output/'door_bank_request.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'RequestDoorSoundBank','complete':True,'source_file':'sdfunc.c',
        'source_sha256':hashlib.sha256(door_request_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(door_request_new.encode()).hexdigest(),
        'generated_symbol':'source_RequestDoorSoundBank','replacements':door_request_replacements,
        'inverse_matches_source':True,'caller':'bhReadDoorData case1 -> Monitor door stage/commit -> Vsync request3',
        'owner':'one door_bank_pending request/name/key/number; copied staged CPU pack and shared door_bank MIDI owner',
        'boundary':'request identity is accepted before header transfer; other type/bank records remain required; read0/1 and IOP timing open'}]},indent=2)+'\n',encoding='utf-8',newline='\n')
    door_load_old = voice_load_old
    door_load_replacements = [
        ("pSpqHeader->Type", "header.type"),
        ("pSpqHeader->BankNo", "header.bank"),
        ("CheckSpecialBank(header.type, header.bank)", "door_bank_special(&header)"),
        ("if (door_bank_special(&header) == 0)", "if (door_bank_special(&header) != 0) return -1;"),
        ("SetSoundData(SdTypeDef[header.type], header.bank, &pSdReadBuf[pSpqHeader->Offset], pSpqHeader->Size);",
         "const int result = door_bank_submit(&header);\n                if (result) return result;"),
        ("            memcpy(Room_SoundEnv, &pSdReadBuf[pSpqHeader->Offset], sizeof(RM_SNDENV)); \n            \n            FxLevelTimer = 16;\n            \n            RoomFxLevel = Room_SoundEnv.RoomFxLevel * 256;\n            AddFxLevel = (RoomFxLevel - CurrentFxLevel) / 16;",
         "            const int result = door_bank_environment(&header);\n            if (result) return result;"),
        ("SdReadMode++", "door_bank_pending.read_mode++"),
        ("CheckTransComplete()", "door_bank_transfer_pending()"),
        ("pSpqHeader++;", "if (door_bank_advance(&header)) return -2;"),
        ("pSpqHeader->Offset", "header.offset"),
        ("bhReleaseFreeMemory(pSdReadBuf);", "/* Pending bytes stay owned through the checked FX tail. */"),
        ("SetRoomSoundFxLevelEx();", "const int result = door_bank_finish();\n                    if (result) return result;"),
        ("SdReadMode = 0;", "door_bank_pending.read_mode = 0;"),
        ("SdReadMode = 2;", "door_bank_pending.read_mode = 2;"),
    ]
    door_load_new = door_load_old
    for before, after in door_load_replacements:
        if not door_load_new.count(before): raise ValueError("Door loader source drift: " + before)
        door_load_new = door_load_new.replace(before, after)
    inverse = door_load_new
    for before, after in reversed(door_load_replacements): inverse = inverse.replace(after, before)
    if inverse != door_load_old: raise ValueError("Door loader inverse drift")
    door_load_body = ("static int source_door_bank_transfer(void)\n{\n"
        "    RecvxDoorBankHeader header;\n    if (door_bank_header(&header)) return -2;\n"
        "    if (header.offset && !(header.type == 5u || (header.type == 1u && header.bank == 1u))) return -1;\n"
        "    switch (door_bank_pending.read_mode)\n    {\n" + door_load_new +
        "\n        break;\n    default: return -2;\n    }\n    return RECVX_GAME_SOUND_WAITING;\n}\n")
    (output/'door_bank_transfer.inc').write_text(notice+door_load_body,encoding='utf-8',newline='\n')
    (output/'door_bank_transfer.patch').write_text(''.join(difflib.unified_diff(
        door_load_old.splitlines(True),door_load_new.splitlines(True),fromfile='sdfunc.c:LoadSoundPackFile/cases2-3',
        tofile='door_bank_transfer.inc:source_door_bank_transfer')),encoding='utf-8',newline='\n')
    (output/'door_bank_transfer.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'LoadSoundPackFile','complete':False,'source_file':'sdfunc.c','source_scope':'request3 cases2/3 header transfer only',
        'source_function_sha256':hashlib.sha256(loader.encode()).hexdigest(),
        'source_slice_sha256':hashlib.sha256(door_load_old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(door_load_new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(door_load_body.encode()).hexdigest(),
        'replacements':door_load_replacements,'inverse_matches_source':True,
        'owner':'door_bank_pending copied SPQ bytes, existing door_bank commit owner, Vsync one header per tick',
        'boundary':'type1/bank1 and type5 only; all other records required; partial prefix retained on submit/environment/FX refusal; read0/1 and exact PS2 transfer timing open'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    # Keep the original request2 field order on the production ARMS owner.
    # The PS2 filename is derived by the ADXF service from the accepted arms
    # number; retaining a second filename buffer would create another owner.
    arms_request_old = extract(spatial, "RequestArmsSoundBank")
    arms_request_replacements = [
        ("void RequestArmsSoundBank(int ArmsNo)",
         "static int source_RequestArmsSoundBank(RecvxArmsSoundBank *state, unsigned ArmsNo)"),
        ('sprintf(SpqFileName, "ARMS_%03u.SPQ", ArmsNo);',
         '/* ADXF derives ARMS_%03u.SPQ from state->arms_number. */'),
        ("SpqKeyCode = ArmsNo | 0x4000;",
         "state->key = (uint16_t)(ArmsNo | 0x4000u);"),
        ("SpqFileReadRequestFlag = 2;",
         "state->request = 2u;"),
    ]
    arms_request_new = arms_request_old
    for before, after in arms_request_replacements:
        if arms_request_new.count(before) != 1:
            raise ValueError("ARMS request source drift: " + before)
        arms_request_new = arms_request_new.replace(before, after)
    arms_request_new = arms_request_new[:-1] + "    return 0;\n}"
    inverse = arms_request_new
    for before, after in reversed(arms_request_replacements):
        inverse = inverse.replace(after, before)
    inverse = inverse.replace("    return 0;\n}", "}")
    if inverse != arms_request_old:
        raise ValueError("ARMS request inverse drift")
    (output/'arms_sound_request.inc').write_text(
        notice + arms_request_new + '\n', encoding='utf-8', newline='\n')
    (output/'arms_sound_request.patch').write_text(''.join(difflib.unified_diff(
        arms_request_old.splitlines(True), arms_request_new.splitlines(True),
        fromfile='sdfunc.c:RequestArmsSoundBank',
        tofile='arms_sound_request.inc:source_RequestArmsSoundBank')),
        encoding='utf-8', newline='\n')
    (output/'arms_sound_request.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'RequestArmsSoundBank','complete':True,'source_file':'sdfunc.c',
        'source_sha256':hashlib.sha256(arms_request_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(arms_request_new.encode()).hexdigest(),
        'generated_symbol':'source_RequestArmsSoundBank',
        'replacements':arms_request_replacements,'inverse_matches_source':True,
        'caller':'bhSysCallSndMonitor case request2 -> monitor_weapon_sound_request',
        'owner':'RecvxArmsSoundBank request/key; ADXF owner derives bounded ARMS filename from arms_number',
        'boundary':'source request identity and authored key/request order only; IDX/AFS/read0/read1 and native SHOT_BANK acceptance remain owner services; sdBankDownload/IOP completion is not claimed'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    # Preserve the original cases2/3 transfer order on the ARMS owner.  The
    # ADXF/file-service prefix and type admission remain outside this slice;
    # this body owns only header submission, next-header advancement and the
    # source completion tail.
    arms_load_replacements = [
        ("CheckSpecialBank(pSpqHeader->Type, pSpqHeader->BankNo)",
         "arms_source_special(state)"),
        ("SetSoundData(SdTypeDef[pSpqHeader->Type], pSpqHeader->BankNo, &pSdReadBuf[pSpqHeader->Offset], pSpqHeader->Size);",
         "const int result = arms_source_submit(state);\n                if (result) return result;"),
        ("            memcpy(Room_SoundEnv, &pSdReadBuf[pSpqHeader->Offset], sizeof(RM_SNDENV)); \n            \n            FxLevelTimer = 16;\n            \n            RoomFxLevel = Room_SoundEnv.RoomFxLevel * 256;\n            AddFxLevel = (RoomFxLevel - CurrentFxLevel) / 16;",
         "            const int result = arms_source_environment(state);\n            if (result) return result;"),
        ("pSpqHeader->Type", "state->type"),
        ("SdReadMode++", "state->read_mode++"),
        ("CheckTransComplete()", "arms_source_transfer_pending(state)"),
        ("pSpqHeader++;", "if (arms_source_advance(state)) return -2;"),
        ("pSpqHeader->Offset", "state->offset"),
        ("bhReleaseFreeMemory(pSdReadBuf);", "/* ARMS owner retains bytes through the checked FX tail. */"),
        ("SetRoomSoundFxLevelEx();", "const int result = arms_source_finish(state);\n                    if (result) return result;"),
        ("SdReadMode = 0;", "state->read_mode = 0;"),
        ("SdReadMode = 2;", "state->read_mode = 2;"),
    ]
    arms_load_old = voice_load_old
    arms_load_new = arms_load_old
    for before, after in arms_load_replacements:
        if not arms_load_new.count(before):
            raise ValueError("ARMS loader source drift: " + before)
        arms_load_new = arms_load_new.replace(before, after)
    inverse = arms_load_new
    for before, after in reversed(arms_load_replacements):
        inverse = inverse.replace(after, before)
    if inverse != arms_load_old:
        raise ValueError("ARMS loader inverse drift")
    arms_load_body = ("static int source_arms_sound_transfer(RecvxArmsSoundBank *state)\n{\n"
        "    if (!state || !state->data) return -2;\n"
        "    switch (state->read_mode)\n    {\n" + arms_load_new +
        "\n        break;\n    default: return -2;\n    }\n"
        "    return RECVX_ARMS_SOUND_WAITING;\n}\n")
    (output/'arms_sound_transfer.inc').write_text(notice+arms_load_body,encoding='utf-8',newline='\n')
    (output/'arms_sound_transfer.patch').write_text(''.join(difflib.unified_diff(
        arms_load_old.splitlines(True), arms_load_new.splitlines(True),
        fromfile='sdfunc.c:LoadSoundPackFile/cases2-3',
        tofile='arms_sound_transfer.inc:source_arms_sound_transfer')),
        encoding='utf-8',newline='\n')
    (output/'arms_sound_transfer.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'LoadSoundPackFile','complete':False,'source_file':'sdfunc.c',
        'source_scope':'complete cases2/3 ARMS transfer control; async read0/1 remains ADXF owner',
        'source_function_sha256':hashlib.sha256(loader.encode()).hexdigest(),
        'source_slice_sha256':hashlib.sha256(arms_load_old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(arms_load_new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(arms_load_body.encode()).hexdigest(),
        'generated_symbol':'source_arms_sound_transfer','replacements':arms_load_replacements,
        'inverse_matches_source':True,
        'caller':'recvx_monitor_arms_sound_tick -> recvx_arms_sound_bank_tick',
        'owner':'RecvxArmsSoundBank data/header cursor/read mode; existing install/environment/FX services',
        'boundary':'type2/bank1 and type5 are admitted by existing ARMS services; unsupported records remain required; native acceptance is not sdBankDownload/IOP completion; read0/read1 and cross-request arbitration stay open'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    generate_sound_bank_monitor(output, notice)

    # Keep Monitor's common case16 stores in their source order too.
    monitor_full = extract(source("src/ps2/veronica/prog/system.c"), "bhSysCallMonitor")
    tail_start = monitor_full.index("                sys->fog_ct = sys->fog_cngct - 3;")
    tail_old = monitor_full[tail_start:monitor_full.index("                if ((sys->ss_flg & 0x400))", tail_start)].rstrip()
    tail_new = tail_old.replace("sys->ef_flg", "sys->effect_flags")
    if tail_new.replace("sys->effect_flags", "sys->ef_flg") != tail_old:
        raise ValueError("Monitor sound common-tail inverse drift")
    tail_body = "static void source_room_sound_finish_flags(void)\n{\n" + tail_new + "\n}\n"
    (output/'room_sound_finish.inc').write_text(notice+tail_body,encoding='utf-8',newline='\n')
    (output/'room_sound_finish.patch').write_text(''.join(difflib.unified_diff(
        tail_old.splitlines(True),tail_new.splitlines(True),fromfile='system.c:bhSysCallMonitor/case16-common-flags',
        tofile='room_sound_finish.inc:source_room_sound_finish_flags')),encoding='utf-8',newline='\n')
    (output/'room_sound_finish.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'bhSysCallMonitor','source_file':'system.c','complete':False,
        'source_scope':'case16 fog/effect/task/background/play-clock/common-game flags after checked command1',
        'source_function_sha256':hashlib.sha256(monitor_full.encode()).hexdigest(),
        'source_slice_sha256':hashlib.sha256(tail_old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(tail_new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(tail_body.encode()).hexdigest(),
        'replacements':[['sys->ef_flg','sys->effect_flags']], 'inverse_matches_source':True,
        'boundary':'native scalar SYS; save snapshot/special hardware switch remain excluded; command1 checked once before this common tail'}]},indent=2)+'\n',encoding='utf-8',newline='\n')

    generate_native_event_se(output, notice)
    generate_user_sound_controls(output, notice, spatial)

    print(f"Generated {sum(e['unchanged'] for e in evidence)} unchanged game-sound bodies; adapted families recorded in receipt")


if __name__ == "__main__":
    main()
