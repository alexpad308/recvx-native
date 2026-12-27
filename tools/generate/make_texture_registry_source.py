"""Generate pinned texture-registry control with explicit complete/partial scope."""
from project_paths import WORKSPACE
from source_inputs import enhanced_source, source_pin
import difflib
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


SOURCE_FILE = "src/ps2/veronica/prog/ps2_NaTextureFunction.c"


def tokens(text):
    text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
    return re.findall(r"\w+|[^\s]", text)


def adapt(original, name):
    body = original
    replacements = []
    operations = []

    def replace(before, after, expected=None):
        nonlocal body
        count = body.count(before)
        if not count or (expected is not None and count != expected):
            raise ValueError(f"{name} source drift: {before!r} count={count}")
        positions = [m.start() for m in re.finditer(re.escape(before), body)]
        for offset in reversed(positions):
            body = body[:offset] + after + body[offset + len(before):]
            operations.append([offset, before, after])
        replacements.append([before, after, count])

    signatures = {
        "SearchNumber": (
            "int SearchNumber(unsigned int global_index, unsigned int bank)",
            "static int source_SearchNumber(RecvxTextureRegistry *registry, unsigned int global_index, unsigned int bank)"),
        "SearchNullNumber": (
            "int SearchNullNumber()",
            "static int source_SearchNullNumber(RecvxTextureRegistry *registry)"),
        "njLoadTexture": (
            "Sint32\tnjLoadTexture(NJS_TEXLIST *texlist)",
            "static int source_njLoadTexture(RecvxTextureRegistry *registry, RegistryName *names, unsigned int list_count)"),
        "njReleaseTexture": (
            "Sint32\tnjReleaseTexture(NJS_TEXLIST *texlist)",
            "static int source_njReleaseTexture(RecvxTextureRegistry *registry, RegistryName *names, unsigned int list_count)"),
    }
    if name == "Init_PS2_SAVE_TEX":
        replace("void Init_PS2_SAVE_TEX()",
            "static void source_Init_PS2_SAVE_TEX(RecvxTextureRegistry *registry)", 1)
        replace("unsigned int i;", "RecvxTextureRegistrySave *saved;", 1)
        replace("for (i = 0; i < 2; i++)",
            "for (saved = registry->saves; saved; saved = saved->allocated_next)", 1)
        replace("Ps2_tex_save[i].num = 0;", "saved->num = 0;\n        saved->list = NULL;", 1)
    elif name == "njInitTexture":
        replace("void\tnjInitTexture(NJS_TEXMEMLIST *addr,Uint32 n)",
            "static void source_njInitTexture(RecvxTextureRegistry *registry)", 1)
        replace("Init_PS2_SAVE_TEX();", "source_Init_PS2_SAVE_TEX(registry);", 1)
        a = original.index("    Ps2_tm_list_1st.admin.gindex")
        ring = original[a:original.index("    Ps2_tex_info = addr;", a)].rstrip()
        replace(ring, "    registry->first = NULL;\n    registry->last = NULL;", 1)
        replace("Ps2_tex_info = addr;", "/* Embedded registry entries own the source addr binding. */", 1)
        replace("Ps2_texmemlist_num = n;", "/* The admitted registry has exactly 256 entries. */", 1)
        a = original.index("    Ps2_1st_tmlist.texinfo")
        sentinels = original[a:original.index("    Ps2_now_free =", a)].rstrip()
        replace(sentinels, "    /* Unconsumed raw TEXMEMLIST sentinel writes; see provenance. */", 1)
        replace("Ps2_now_free = Ps2_tex_buff;", "registry->arena_cursor = 0;", 1)
        replace("Ps2_free_texmemsize = 10485760;", "registry->backing_free_bytes = 10485760u;", 1)
        replace("Ps2_free_last = (unsigned char*)Ps2_tex_buff + Ps2_free_texmemsize;",
            "/* Stable backing uses the same fixed 10MiB admission bound. */", 1)
        replace("Ps2_texcontinue_no = 0;", "registry->continue_no = 0;", 1)
        replace("Ps2_current_gindex = 0;", "/* No pinned source reader of current_gindex; see provenance. */", 1)
        replace("Ps2_current_texbreak = 1;", "registry->texbreak = 1;", 1)
        replace("i < n", "i < 256", 1)
        replace("addr[i]", "registry->entries[i]")
        replace("globalIndex = -1;", "globalIndex = UINT32_MAX;", 1)
        replace("bank = -1;", "bank = UINT32_MAX;", 1)
    elif name == "isVQ":
        replace("int isVQ(unsigned char type)", "static int source_isVQ(unsigned char type)", 1)
    elif name in ("Ps2AlphaIs000", "Ps2AlphaIsHalf", "Ps2Alpha4to8"):
        result = "void" if name == "Ps2AlphaIs000" else "unsigned int"
        replace(result + " " + name + "(unsigned int* cp, unsigned int num)",
            "static void source_" + name + "(unsigned int* cp, unsigned int num)", 1)
        if name != "Ps2AlphaIs000":
            replace("    // no return ", "    /* Original return value is unused; native signature is void. */", 1)
        if name == "Ps2Alpha4to8":
            replace("((unsigned char*)cp)[3] = val | (val >> 4);",
                "((unsigned char*)cp)[3] = (unsigned char)(val | (val >> 4));", 1)
    elif name == "Ps2CheckTextureAlpha":
        replace("int Ps2CheckTextureAlpha(void* pp)",
            "static int source_Ps2CheckTextureAlpha(unsigned char* pp)", 1)
        replace("TIM2_PICTUREHEADER_EX*", "TextureAlphaHeader_DISK*", 1)
        replace("temp2 = pp;", "temp2 = (TextureAlphaHeader_DISK*)pp;", 1)
        replace("(int)pp", "(uintptr_t)pp", 1)
        replace("temp2->ClutChange = flag;", "temp2->ClutChange = (uint16_t)flag;", 1)
        replace("isVQ(", "source_isVQ(", 1)
        for helper in ("Ps2AlphaIs000", "Ps2AlphaIsHalf", "Ps2Alpha4to8"):
            replace(helper + "(", "source_" + helper + "(")
        replace('printf("ARGB1555\\n", temp2->OrgColorType);', 'printf("ARGB1555\\n");', 1)
        replace('printf("RGB565\\n", temp2->OrgColorType);', 'printf("RGB565\\n");', 1)
        replace('printf("ERROR ERROR ERROR ERROR ERROR %04x\\n", temp2->OrgColorType);',
            'fprintf(stderr,"Texture alpha boundary=MON-TEXTURE-ALPHA-TYPE-01 type=%u required\\n", temp2->OrgColorType);\n            return -1;', 2)
        # ClampFlag is produced here, not imported from the raw TIM2. Share
        # this exact scalar source range with direct model texture consumers.
        replace("    unsigned int temp; // not from the DWARF\n", "", 1)
        clamp = original[original.index("    temp = temp2->Gindex & 0xFFFFF;"):
            original.index("    Ps2PxlconvCheck(pp);")].rstrip()
        replace(clamp, "    temp2->ClampFlag = source_texture_clamp(temp2->Gindex);", 1)
        replace("Ps2PxlconvCheck(pp);", "if (!texture_alpha_linear_pixels(pp)) return -1;", 1)
    elif name == "Ps2GetTim2Size":
        replace("unsigned int Ps2GetTim2Size(void* p)",
            "static unsigned int source_Ps2GetTim2Size(uint32_t total_size)", 1)
        replace("((TIM2_PICTUREHEADER_EX*)p)->TotalSize", "total_size", 1)
    elif name == "Ps2TextureMalloc":
        replace("int Ps2TextureMalloc(NJS_TEXMEMLIST* p)",
            "static int source_Ps2TextureMalloc(RecvxTextureRegistry *registry, RegistryEntry* p)", 1)
        replace("TIM2_PICTUREHEADER_EX*", "RegistrySurface*")
        replace("if ((unsigned int)((int)Ps2_now_free + size) >= (unsigned int)Ps2_free_last)",
            "if (size >= 10485760u || registry->arena_cursor >= 10485760u - size)", 2)
        replace("StoreRenderTex(Ps2_now_free);",
            "if (!registry_render_texture_capture_required(registry, size, &timp)) return -1;", 1)
        replace("timp = p->texinfo.texaddr = Ps2_now_free;", "p->texinfo.texaddr = timp;", 1)
        replace("timp = p->texinfo.texaddr;",
            "const RegistryInput *input = registry_allocation_input(p);\n    if (!input) return -1;", 1)
        replace("size = Ps2GetTim2Size(timp);",
            "size = source_Ps2GetTim2Size(read_u32(input->data + input->texture->payload_offset + 0x80u));", 1)
        # Native backing is acquired at the reached first write, after the
        # original capacity check. ADMIN/link/entry writes remain source-owned.
        replace("    timp->admin.size = p->texinfo.texsurface.TextureSize = size;",
            "    timp = registry_surface_backing(registry, input, size);\n    if (!timp) return -1;\n    timp->admin.size = p->texinfo.texsurface.TextureSize = size;", 2)
        # The first occurrence belongs to Type11: its capture service owns backing.
        replace("        timp = registry_surface_backing(registry, input, size);\n    if (!timp) return -1;\n    timp->admin.size",
            "        timp->admin.size", 1)
        replace("Ps2_tm_list_last.admin.before", "registry->last")
        replace("timp->admin.before", "timp->before")
        replace("timp->admin.after", "timp->after")
        replace("timp->after = &Ps2_tm_list_last;", "timp->after = NULL;", 2)
        replace("last2->admin.after = Ps2_now_free;",
            "if (last2) last2->after = timp; else registry->first = timp;", 2)
        replace("registry->last = Ps2_now_free;", "registry->last = timp;\n        timp->linked = 1;", 2)
        replace("timp->admin.addr = p->texinfo.texsurface.pSurface = Ps2_now_free;",
            "p->texinfo.texsurface.pSurface = timp;\n        timp->admin.addr = timp->data + 32u;", 2)
        replace("Ps2_render_p = Ps2_now_free;",
            "if (!registry_render_texture_publish_required(registry, timp)) return -1;", 1)
        replace("Ps2MemCopy4(Ps2_now_free, p->texinfo.texaddr, size >> 2);",
            "if (!registry_surface_copy_words(registry, timp, input, size >> 2)) return -1;", 1)
        replace("p->tspparambuffer = Ps2CheckTextureAlpha(Ps2_now_free);",
            "if (!registry_surface_alpha(timp, &p->tspparambuffer)) return -1;", 1)
        replace("Ps2_free_texmemsize -= size;",
            "registry->backing_free_bytes -= size;\n        timp->budget_charged = 1;", 2)
        replace("Ps2_now_free = (void*)((char*)Ps2_now_free + size);", "registry->arena_cursor += size;", 1)
        replace("Ps2_now_free = (void*)((int)Ps2_now_free + size);", "registry->arena_cursor += size;", 1)
    elif name == "Ps2TextureFree":
        replace("int Ps2TextureFree(NJS_TEXMEMLIST* p)",
            "static int source_Ps2TextureFree(RecvxTextureRegistry *registry, RegistryEntry* p)", 1)
        replace("TIM2_PICTUREHEADER_EX*", "RegistrySurface*")
        replace("unsigned int* temp;", "RegistrySurface* temp;", 1)
        replace("Ps2_current_texbreak", "registry->texbreak", 1)
        replace("ring_check();", "if (!registry_ring_check(registry)) return 0;", 2)
        replace("timp = (RegistrySurface*)temp;",
            "timp = temp;\n    if (!timp || !registry_surface_known(registry, timp)) return 0;", 1)
        replace("        before = timp->admin.before;",
            "        if (!timp->linked || !timp->budget_charged || p->texinfo.texsurface.TextureSize != timp->admin.size) return 0;\n        before = timp->before;", 1)
        replace("after = timp->admin.after;", "after = timp->after;", 1)
        replace("before->admin.after = after;",
            "if (before) before->after = after; else registry->first = after;", 1)
        replace("after->admin.before = before;",
            "if (after) after->before = before; else registry->last = before;", 1)
        replace("timp->admin.before = NULL;", "timp->before = NULL;", 1)
        replace("timp->admin.after = NULL;", "timp->after = NULL;\n        timp->linked = 0;", 1)
        replace("Ps2_free_texmemsize", "registry->backing_free_bytes", 1)
        replace("registry->backing_free_bytes += size;", "registry->backing_free_bytes += size;\n        timp->budget_charged = 0;", 1)
    elif name == "bhCopyTexmem2MainmemSub":
        replace("char* bhCopyTexmem2MainmemSub(NJS_TEXLIST* tlp, char* adr)",
            "static size_t source_bhCopyTexmem2MainmemSub(RecvxTextureRegistry *registry, RecvxTextureRegistrySave *saved, size_t adr)", 1)
        replace("NJS_TEXMEMLIST*", "RegistryEntry*", 2)
        replace("Ps2_tex_save->num", "saved->num", 1)
        replace("tlp->nbTexture", "saved->count", 1)
        replace("njSetTexture(tlp);", "if (!registry_save_select(registry, saved)) return SIZE_MAX;", 1)
        replace("tmp = (RegistryEntry*)tlp->textures[i].texaddr;",
            "tmp = registry_save_entry(registry, saved, i);\n        if (!tmp) return SIZE_MAX;", 1)
        replace("Ps2_tex_save->tmem[i]", "saved->slots[i].entry", 1)
        replace("Ps2_tex_save->addr[i]", "saved->slots[i].byte_offset", 1)
        replace("Ps2MemCopy4(adr, tmp->texinfo.texsurface.pSurface, tmp->texinfo.texsurface.TextureSize / 4);",
            "if (!registry_save_copy_words(registry, saved, i, adr, tmp, tmp->texinfo.texsurface.TextureSize / 4)) return SIZE_MAX;", 1)
    elif name == "bhCopyMainmem2Texmem":
        replace("void bhCopyMainmem2Texmem(NJS_TEXLIST* tlp)",
            "static int source_bhCopyMainmem2Texmem(RecvxTextureRegistry *registry, RegistryName *names, unsigned list_count, RecvxTextureRegistrySave *saved)", 1)
        replace("NJS_TEXMEMLIST*", "RegistryEntry*")
        replace("Ps2_tex_info", "registry->entries", 1)
        replace("Ps2_tex_save->num", "saved->num", 2)
        replace("tlp->nbTexture", "list_count", 1)
        replace("Ps2_tex_save->tmem[i]", "saved->slots[i].entry")
        replace("SearchNumber(", "source_SearchNumber(registry, ", 1)
        replace("SearchNullNumber()", "source_SearchNullNumber(registry)", 1)
        replace("((TIM2_PICTUREHEADER_EX*)addr[no].texinfo.texsurface.pSurface)->admin.count++;",
            "if (!registry_surface_count(registry, addr[no].texinfo.texsurface.pSurface, +1)) return 0;", 1)
        replace("tlp->textures[i].texaddr = (unsigned int)&addr[no];",
            "names[i].texaddr = (uintptr_t)&addr[no];", 2)
        replace("Ps2_tex_save->addr[i]", "&saved->slots[i].input", 1)
        replace("Ps2TextureMalloc(&addr[no])", "source_Ps2TextureMalloc(registry, &addr[no])", 1)
        replace("exit(0);", "return 0;", 2)
        replace("    saved->num = 0; ", "    saved->num = 0;\n    return 1; ", 1)
    elif name not in ("Ps2TextureFree", "Ps2TextureMalloc", "Ps2GetTim2Size", "bhCopyTexmem2MainmemSub"):
        replace(*signatures[name], expected=1)
    if name in ("SearchNumber", "SearchNullNumber", "njLoadTexture"):
        replace("NJS_TEXMEMLIST* addr;", "RegistryEntry* addr;", 1)
        replace("Ps2_tex_info", "registry->entries", 1)
    if name in ("SearchNumber", "SearchNullNumber"):
        replace("Ps2_texmemlist_num", "256u", 1)
        replace("return i;", "return (int)i;", 1)
        if name == "SearchNumber":
            replace("n = i = -1;", "n = i = UINT32_MAX;", 1)
            replace("bank == -1", "bank == UINT32_MAX", 1)
    if name == "njLoadTexture":
        replace("no = Ps2_texcontinue_no;", "no = (int)registry->continue_no;", 1)
        replace("tex_num = texlist->nbTexture;", "tex_num = list_count;", 1)
        replace("texlist->textures", "names")
        replace("j < tex_num", "(unsigned int)j < tex_num", 1)
        replace("g_index = -1;", "g_index = UINT32_MAX;", 1)
        replace("g_index = names[j].texaddr;", "g_index = (unsigned int)names[j].texaddr;", 2)
        replace("bank = names[j].texaddr >> 26;", "bank = (unsigned int)(names[j].texaddr >> 26);", 1)
        replace("cont_no = names[j].texaddr >> 26;", "cont_no = (int)(names[j].texaddr >> 26);", 1)
        replace("SearchNullNumber()", "source_SearchNullNumber(registry)", 2)
        replace("SearchNumber(g_index, cont_no)", "source_SearchNumber(registry, g_index, (unsigned int)cont_no)", 1)
        replace("(unsigned int)&addr[", "(uintptr_t)&addr[", 3)
        replace("NJS_TEXINFO*", "RegistryInfo*", 4)
        replace(
            "addr[cont_no] = *(NJS_TEXMEMLIST*)names[j - 1].texaddr;",
            "{\n                        RegistryEntry *previous = registry_predecessor(registry,\n"
            "                            (const RegistryName *)((uintptr_t)&names[j] - sizeof(*names)));\n"
            "                        if (!previous) return 0;\n"
            "                        addr[cont_no] = *previous;\n                    }", 1)
        replace(
            "((TIM2_PICTUREHEADER_EX*)addr[no].texinfo.texsurface.pSurface)->admin.count++;",
            "if (!registry_surface_count(registry, addr[no].texinfo.texsurface.pSurface, +1)) return 0;", 2)
        replace("addr[no].bank = cont_no;", "addr[no].bank = (unsigned int)cont_no;", 1)
        replace("Ps2TextureMalloc(&addr[no])", "source_Ps2TextureMalloc(registry, &addr[no])", 1)
        replace("exit(0);", "return 0;", 4)
        replace("ring_check();", "if (!registry_ring_check(registry)) return 0;", 2)
    if name == "njReleaseTexture":
        replace("NJS_TEXMEMLIST* p;", "RegistryEntry* p;", 1)
        replace("Ps2_current_texbreak = 1;", "registry->texbreak = 1;", 1)
        replace("tex_num = texlist->nbTexture;", "tex_num = list_count;", 1)
        replace("i < tex_num", "(unsigned int)i < tex_num", 1)
        replace(
            "p = (NJS_TEXMEMLIST*)texlist->textures[i].texaddr;",
            "p = registry_entry_checked(registry, names[i].texaddr);\n        if (!p) return 0;", 1)
        replace("p->globalIndex != -1", "p->globalIndex != UINT32_MAX", 1)
        replace("p->globalIndex = -1;", "p->globalIndex = UINT32_MAX;", 1)
        replace("p->bank = -1;", "p->bank = UINT32_MAX;", 1)
        replace(
            "((TIM2_PICTUREHEADER_EX*)p->texinfo.texsurface.pSurface)->admin.count--;",
            "if (!registry_surface_count(registry, p->texinfo.texsurface.pSurface, -1)) return 0;", 1)
        replace("Ps2TextureFree(p);", "if (!source_Ps2TextureFree(registry, p)) return 0;", 1)
        replace("ring_check();", "if (!registry_ring_check(registry)) return 0;", 1)
        replace("    // no return \n}", "    return 1;\n}", 1)
    inverse = body
    for offset, before, after in reversed(operations):
        if inverse[offset:offset + len(after)] != after:
            raise ValueError(f"{name} inverse replacement drift: {after!r}")
        inverse = inverse[:offset] + before + inverse[offset + len(after):]
    if inverse != original:
        raise ValueError(f"{name} complete-body inverse differs")
    return body, replacements, operations


def reviewed_texture_body(name, body):
    """Map only the reviewed fork's pointer ABI back to PS2 notation for comparison."""
    if name == "njReleaseTexture":
        # This optional PC recovery skips an absent slot. Native retirement
        # keeps its own checked failure and partial writes.
        block = re.findall(r"#ifdef TARGET_PC\n.*?#endif", body, re.S)
        if len(block) != 1 or hashlib.sha256(block[0].encode()).hexdigest() != (
                "496f0df4d8f67ff1d0e6366b541a4a5354937d4c779e4bd1d0018c141927d2ec"):
            raise ValueError("Review enhanced missing-slot retirement")
        body = body.replace(block[0], "", 1)
    if name in ("njInitTexture", "Ps2TextureMalloc", "Ps2TextureFree"):
        body = re.sub(r"ADM\(([\w.>_-]+)\)", r"\1", body)
        body = re.sub(r"ADM_SET\(([\w.>_-]+), ([^;\n]+)\);", r"\1 = \2;", body)
    if name in ("Ps2TextureMalloc", "Ps2CheckTextureAlpha"):
        body = body.replace("(uintptr_t)", "(unsigned int)").replace("(intptr_t)", "(int)")
    if name in ("njLoadTexture", "njReleaseTexture", "bhCopyTexmem2MainmemSub", "bhCopyMainmem2Texmem"):
        slot = r"PC_SLOT\(NJS_TEXMEMLIST\*, &((?:texlist|tlp)->textures\[[ij](?: - 1)?\]\.texaddr), 0\)"
        body = re.sub(slot + r" = &addr\[", r"\1 = (unsigned int)&addr[", body)
        body = re.sub(slot, r"(NJS_TEXMEMLIST*)\1", body)
    return body


def main():
    if source_pin() != PIN:
        raise ValueError("Review texture registry before changing PS2 pin")
    original_file = source(SOURCE_FILE)
    nested_file = enhanced_source(SOURCE_FILE)
    texture_file = "src/ps2/veronica/prog/ps2_texture.c"
    restore_file = source(texture_file)
    nested_restore = enhanced_source(texture_file)
    license_text = (UP / "LICENSE").read_text(encoding="utf-8")
    notice = f"/* Generated from AshfordFamily/recvx-decomp {PIN}.\n{license_text}*/\n"
    alpha = extract(source("src/ps2/veronica/prog/ps2_dummy.c"), "Ps2CheckTextureAlpha")
    clamp = alpha[alpha.index("    temp = temp2->Gindex & 0xFFFFF;"):
        alpha.index("    Ps2PxlconvCheck(pp);")].rstrip()
    scalar = clamp.replace("temp2->Gindex", "global_index").replace("temp2->ClampFlag", "clamp")
    clamp_helper = ("static uint32_t source_texture_clamp(uint32_t global_index)\n{\n"
        "    unsigned int temp;\n    uint32_t clamp;\n" + scalar + "\n    return clamp;\n}")
    bodies, rows, patches = [clamp_helper], [], []
    for name in ("isVQ", "Ps2AlphaIs000", "Ps2AlphaIsHalf", "Ps2Alpha4to8", "Ps2CheckTextureAlpha", "SearchNumber", "SearchNullNumber", "Ps2GetTim2Size", "Ps2TextureMalloc", "njLoadTexture", "Ps2TextureFree", "njReleaseTexture", "bhCopyTexmem2MainmemSub", "bhCopyMainmem2Texmem", "Init_PS2_SAVE_TEX", "njInitTexture"):
        function_file = "src/ps2/veronica/prog/ps2_dummy.c" if name.startswith("Ps2Alpha") or name == "Ps2CheckTextureAlpha" else texture_file if name in ("isVQ", "bhCopyTexmem2MainmemSub", "bhCopyMainmem2Texmem", "Init_PS2_SAVE_TEX") else SOURCE_FILE
        old = extract(source(function_file), name)
        nested = extract(enhanced_source(function_file), name)
        reviewed_nested = reviewed_texture_body(name, nested)
        if name == "njInitTexture":
            # Optional enhanced PC heap enlargement is not PS2 behavior.
            heap_branch = "#ifdef TARGET_PC\n    Ps2_free_texmemsize = PC_TEX_HEAP_SIZE;\n#else\n    Ps2_free_texmemsize = 10485760;             \n#endif"
            if reviewed_nested.count(heap_branch) != 1:
                raise ValueError("Review enhanced njInitTexture heap branch drift")
            reviewed_nested = reviewed_nested.replace(heap_branch, "    Ps2_free_texmemsize = 10485760;             ")
        if tokens(old) != tokens(reviewed_nested):
            raise ValueError(f"Review nested texture control difference: {name}")
        new, replacements, operations = adapt(old, name)
        bodies.append(new)
        rows.append({
            "function": name, "source_file": function_file, "complete": True,
            "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
            "generated_symbol": "source_" + name,
            "replacements": [[a, b] for a, b, _ in replacements],
            "replacement_counts": [n for _, _, n in replacements],
            "replacement_operations": operations,
            "exact_inverse": True,
            "nested_source_sha256": hashlib.sha256(nested.encode()).hexdigest(),
            "nested_exact_body": old == nested, "nested_same_tokens": tokens(old) == tokens(nested),
            "nested_reviewed_same_tokens": True,
            "fork_adaptation": "pointer widths, ADM and PC_SLOT comparison only, optional heap and null-slot recovery excluded",
            "nested_diff": "".join(difflib.unified_diff(old.splitlines(True), nested.splitlines(True))),
            "caller": "live SYSTEM/room effect descriptor registration and checked retirement through typed registry owner",
            "owner": "one 256-entry registry, distinct source TEXNAME slots and stable separately owned surfaces",
            "scope": "complete original control; typed pointer-width, checked ring/surface/allocator and failure returns replace raw PS2 services",
            "remaining": "raw32 TIM2 metadata, allocator/GC hardware behavior and unadmitted model/rendertex lanes are separate host boundaries",
        })
        if name in ("Init_PS2_SAVE_TEX", "njInitTexture"):
            rows[-1].update({
                "complete": False, "classification": "partial-source-production-wired",
                "caller": "cold registry create and title Options AdvEasyReleaseAllTexture -> same-instance checked reset",
                "owner": "same embedded 256-entry registry, NULL ring, stable surfaces and registry-lifetime dynamic snapshots",
                "scope": "original entry/counter order with explicit typed ring and arena mappings; no complete raw PS2 reset claim",
                "failure": "checked reset requires retired host/GPU borrowers and no live lists, contexts, prepared prefix, linked/charged surfaces or spent backing; no reset writes before gate",
                "remaining": "fixed two-slot save representation, raw sentinel/cache/device semantics, ExitGame and checkpoint remain separate",
            })
            if name == "Init_PS2_SAVE_TEX":
                rows[-1]["portability_mapping"] = "two fixed PS2 save nums become registry-lifetime dynamic snapshots; clear num and borrowed list, common validity gate rejects invalid snapshots"
            else:
                excluded = []
                a = old.index("    Ps2_1st_tmlist.texinfo")
                for label, text in (("unconsumed TEXMEMLIST sentinels", old[a:old.index("    Ps2_now_free =", a)].rstrip()),
                                    ("unconsumed current global index", "Ps2_current_gindex = 0;")):
                    excluded.append({"scope": label, "source_text": text,
                        "source_sha256": hashlib.sha256(text.encode()).hexdigest(),
                        "reason": "declaration/write-only in pinned PS2 source inventory; no native consumer is fabricated"})
                rows[-1]["excluded_source_ranges"] = excluded
                rows[-1]["portability_mapping"] = "ADMIN sentinels -> NULL first/last; embedded entries bind addr/n; raw arena/free-last -> cursor/fixed10MiB admission; detached allocated identities retained"
        if name in ("Ps2TextureMalloc", "Ps2GetTim2Size"):
            rows[-1].update({
                "caller":"source_njLoadTexture and source_bhCopyMainmem2Texmem -> complete source_Ps2TextureMalloc -> source_Ps2GetTim2Size",
                "owner":"same actual RegistryEntry/RegistrySurface ADMIN/native ring, source budget and bump cursor; checked immutable input is a synchronous operand",
                "scope":"complete original allocation control and size arithmetic; checked raw size/native backing, NULL endpoint mapping, exact floor-word copy and complete source alpha on copied mutable TIM2",
                "failure":"capacity refusal precedes backing and ADMIN; reached native/copy/alpha failure retains all prior source writes and allocation identity; uncharged linked prefix refuses source release/collection/replay",
                "remaining":"Type11 capture/publish required; native row-major sampling replaces GS upload rearrangement; source reset/ExitGame/checkpoint and device timing separate"})
        if name in ("isVQ", "Ps2AlphaIs000", "Ps2AlphaIsHalf", "Ps2Alpha4to8", "Ps2CheckTextureAlpha"):
            rows[-1].update({
                "caller":"live texture parser before CLUT copy/registration; ADV append; source allocator after actual copy; isolated staging uses private temporary ownership",
                "owner":"actual mutable prepared TIM2 CLUT/ClutChange/ClampFlag bytes; source allocator and save/restore copy those credentials; palbuf/device consumers read derived views",
                "scope":"complete source alpha control/helpers; pointer-width CLUT address and fixed-width0xD0 disk header; unused helper returns void; undefined type default explicitly required",
                "failure":"prepared identity retained on production refusal; no implicit rollback of CLUT/header writes; converted guard prevents double mutation after source allocation/save/restore",
                "remaining":"GS transfer swizzle replaced by checked native row-major sampling representation; ClampFlag renderer addressing and continuous device palette refresh separate"})
        if name == "bhCopyMainmem2Texmem":
            rows[-1].update({
                "caller":"task17 computer exit -> sp_exit -> recvx_texture_registry_restore",
                "owner":"mode7 room-list metadata/surface save, shared 256-entry registry and same model TEXNAME array",
                "scope":"complete original restore control; native-width names, saved typed inputs and checked allocator/count services",
                "failure":"one restore attempt; all written entry/count/name prefixes retained; failed list refuses unknown release replay",
                "remaining":"complete save source shares the same typed slots; suspend/native raw arena and atomic room texture/palette device restore remain separate"})
        if name == "bhCopyTexmem2MainmemSub":
            rows[-1].update({
                "caller":"recvx_texture_registry_save -> Options push, Monitor inventory mode5 and computer mode7; same source restore consumes copied inputs",
                "owner":"actual selected model TEXLIST, registry-lifetime saved entries/typed input buffers and checked source byte offsets",
                "scope":"complete original num/select/entry/address/word-copy/byte-cursor control; native per-slot backing preserves source TextureSize payload plus separate32-byte parser container",
                "failure":"one source save attempt; entry/address/copied-byte prefixes retained; failed save refuses suspend/restore; non-word tail remains unsupported after floor-word copy",
                "remaining":"source raw arena addresses, MAP/movie callers, device texture bytes and complete Monitor initialization/ExitGame remain separate"})
        if name == "Ps2TextureFree":
            rows[-1].update({
                "caller":"source_njReleaseTexture -> room/SYSTEM/Options/inventory/computer shared source-list retirement",
                "owner":"same typed RegistryEntry and RegistrySurface ADMIN/count/doubly-linked live ring; retained allocation identity until cold destruction",
                "scope":"complete original free control; native NULL endpoints replace PS2 sentinel links, checked ring/known surface before dereference; no copied retirement controller",
                "failure":"source texbreak and upstream list count/decrement prefix retained on refusal; detached zero-count unlink refuses replay; source free-byte tail returns actual native backing bytes and is consumed by collection accounting; source debit follows alpha; uncharged partial allocation refuses zero-count unlink",
                "remaining":"GPU borrower retirement stays at callers; raw PS2 arena relocation/IOP/device timing and global ExitGame/reset are separate"})
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile=function_file + ":" + name, tofile="texture_registry.inc:source_" + name, n=100000))
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "texture_registry.inc").write_text(notice + "\n\n".join(bodies) + "\n", encoding="utf-8", newline="\n")
    (out / "texture_registry.json").write_text(json.dumps({"upstream": PIN, "functions": rows,
        "shared_clamp_range": {"source_file": "src/ps2/veronica/prog/ps2_dummy.c",
            "source_function": "Ps2CheckTextureAlpha", "source_sha256": hashlib.sha256(clamp.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(clamp_helper.encode()).hexdigest(),
            "scope": "same existing complete source identity; scalar range shared with direct model consumers, no new body count"},
        "license_preserved": True, "abi": "native typed owner, not PS2 binary overlay",
        "failure": "accepted source entry/list prefixes retained; invalid borrowed service returns explicit failure",
        "alias": "literal addr[no] ADMIN count is distinct from newly copied alias entry; no normalized shared refcount"}, indent=2) + "\n", encoding="utf-8", newline="\n")
    (out / "texture_registry.patch").write_text("".join(patches), encoding="utf-8", newline="\n")
    complete = sum(row["complete"] for row in rows)
    print(f"Generated texture registry: {complete} complete + {len(rows)-complete} partial bodies, exact inverse; pinned nested reviewed token-equal")


if __name__ == "__main__":
    main()
