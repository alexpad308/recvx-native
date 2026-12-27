"""Pinned ID19 Tyrant body family, using the existing live actor owner."""
import re
from actor_diff import actor_opcodes
from make_pad_source import source
from make_title_state import extract


def append_tyrant(parts, layouts, record, receipts):
    text=source('src/ps2/veronica/prog/en19.c')
    header=source('include/ps2/veronica/prog/en19.h')
    effect=source('include/ps2/veronica/prog/effsub3.h')
    # Native pointer-bearing typed work, never the PS2 0x204 byte image.
    for name in ('TY_OBJ_MODE','TY_DMG_MODE','TY_ARM_NO','TY_BR_MODE0','TY_BR_MODE1','TY_BR_MODE2','TY_PRG_MODE0'):
        decl=re.search(r'typedef enum '+name+r'\s*\{.*?\}\s*'+name+r';',header,re.S)[0]
        layouts.append(re.sub(r'//[^\n]*','',decl))
    for name in ('PMA_WORK','R0A_WORK'):
        decl=re.search(r'typedef struct '+name+r'\s*\{.*?\}\s*'+name+r';',effect,re.S)[0]
        layouts.append(re.sub(r'//[^\n]*','',decl))
    # Model geometry is borrowed by disk node, not through a PS2 pointer.
    for name in ('PRM_WRK','R0_WK'):
        decl=re.search(r'typedef struct '+name+r'\s*\{.*?\}\s*'+name+r';',effect,re.S)[0]
        decl=decl.replace('NJS_MODEL* mdlP;', 'NJS_CNK_OBJECT* object;').replace('char mtx_buf[64];','NJS_MATRIX mtx_buf;')
        layouts.append(re.sub(r'//[^\n]*','',decl))
    layouts.append('typedef struct FW_WORK FW_WORK;')
    for name in ('en19_freework','ACT_TBL_WORK','PAW_WORK','FW_WORK','EA_WORK','EB_WORK','PF_WORK','EO_WORK','DD_WORK'):
        tag='_en19_freework' if name=='en19_freework' else name
        decl=re.search(r'typedef struct '+tag+r'\s*\{.*?\}\s*'+name+r';',header,re.S)[0]
        decl=decl.replace('en19_freework*','FW_WORK*')
        if name=='EA_WORK':decl=decl.replace('void* prgP;', 'void (*prgP)(BH_PWORK*, FW_WORK*, int);')
        if name=='ACT_TBL_WORK':decl=decl.replace('void* prgP;', 'void (*prgP)(BH_PWORK*, FW_WORK*);')
        if name=='PAW_WORK':decl=decl.replace('void (*p_prgP)(BH_PWORK*, void*);','void (*p_prgP)(BH_PWORK*, FW_WORK*);')
        layouts.append(re.sub(r'//[^\n]*','',decl))

    for name in ('ANM_WORK','DSP_WRK','PRM_WORK','Eff305PRM_WORK','Eff306PRM_WORK','EFFPRM_WORK','R07_WORK','Eff308PRM_WORK','PMB_WORK','R08_WORK'):
        decl=re.search(r'typedef struct '+name+r'\s*\{.*?\}\s*'+name+r';',effect,re.S)[0]
        layouts.append(re.sub(r'//[^\n]*','',decl))
    layouts.append("""
typedef struct RecvxTyrantRapWork {
    uint64_t effect_epoch, room_generation, parent_generation;
    unsigned parent_slot;
    R0A_WORK camera;
    EB_WORK blood;
    void (*process)(EB_WORK *);
    ANM_WORK animation;
    DSP_WRK display;
    R07_WORK trail;
    R08_WORK spark;
    unsigned trail_model, trail_node, trail_claw;
    uint64_t trail_claw_epoch;
    R0_WK claw;
    unsigned claw_model, claw_node;
} RecvxTyrantRapWork;
""")
    # Typed storage is embedded in the same room source state and generation.
    parts.append('''
static void tyrant_raw_bhEne19_Move(BH_PWORK *);
static void tyrant_raw_bhEne19_Event(BH_PWORK *);
static void tyrant_raw_bhEne19_Init(BH_PWORK *);
static void tyrant_raw_bhEne19_Die(BH_PWORK *);
static void tyrant_raw_bhEne19_Damage(BH_PWORK *);
static void tyrant_raw_bhEne19(BH_PWORK *);
void CallPlayerVoice(int);
static FW_WORK *tyrant_work(BH_PWORK *actor,int allocate) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || actor<s->actors || actor>=s->actors+128 || actor->id!=19)
        recvx_actor_source_invalid("tyrant.work.actor-owner");
    const unsigned slot=(unsigned)(actor-s->actors);
    if(allocate) {
        if(actor->exp0 && (actor->exp0!=(unsigned char *)&s->tyrant[slot] ||
            s->tyrant_generation[slot]!=s->slot_generation[slot]))
            recvx_actor_source_require("tyrant.work.reinitialize-owner");
        memset(&s->tyrant[slot],0,sizeof(s->tyrant[slot]));
        s->tyrant_generation[slot]=s->slot_generation[slot];
        return &s->tyrant[slot];
    }
    if(actor->exp0!=(unsigned char *)&s->tyrant[slot] ||
        s->tyrant_generation[slot]!=s->slot_generation[slot])
        recvx_actor_source_require("tyrant.work.slot-generation");
    return &s->tyrant[slot];
}
static void tyrant_model(ML_WORK *model,int first,int last) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!model || first<0 || last<first || (unsigned)last>=model->obj_num || !s->model_object)
        recvx_actor_source_require("tyrant.model.node-span");
    for(int node=first;node<=last;++node) {
        if(!s->model_object(s->service_context,model,(unsigned)node))
            recvx_actor_source_require("tyrant.model.object-owner");
        (void)recvx_actor_model_joint_matrix(model,node);
    }
}
static void tyrant_copy_actions(FW_WORK *f) {
    /* Source copies eight PS2 words status..act_cnt, not eight host words. */
    f->b_status=f->status; f->b_act_flg=f->act_flg; f->b_prgP=f->prgP;
    f->b_act_frm=f->act_frm;f->b_act_now=f->act_now;f->b_mtn_rte=f->mtn_rte;
    f->b_chg_rte=f->chg_rte;f->b_act_cnt=f->act_cnt;
}

static void tyrant_raw_bhEne19_TyBloodSet(EB_WORK *);
static RecvxTyrantRapWork *tyrant_rap_work(O_WRK *effect,int create) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    unsigned slot=0;
    if(!s)recvx_actor_source_require("tyrant.rap.room-owner");
    for(;slot<512u;++slot)if(effect==&s->effects[slot])break;
    if(slot==512u)recvx_actor_source_invalid("tyrant.rap.slot");
    RecvxTyrantRapWork *w=&s->tyrant_rap[slot];
    if(create) {
        memset(w,0,sizeof(*w));w->effect_epoch=s->effect_epoch[slot];
        w->room_generation=s->room_generation;
    }
    if(w->effect_epoch!=s->effect_epoch[slot] || w->room_generation!=s->room_generation)
        recvx_actor_source_require("tyrant.rap.effect-generation");
    return w;
}
static O_WRK *tyrant_rap_allocate(unsigned id) {
    O_WRK *effect=AllocOworkOne();
    if(!effect)recvx_actor_source_require("tyrant.rap.required-allocation");
    effect->flg=1u;effect->id=(unsigned short)id;
    (void)tyrant_rap_work(effect,1);
    return effect;
}
static R0A_WORK *tyrant_camera_request(const PMA_WORK *parameter) {
    if(!parameter)recvx_actor_source_require("tyrant.rap.camera-parameter");
    O_WRK *effect=tyrant_rap_allocate(310u);
    RecvxTyrantRapWork *w=tyrant_rap_work(effect,0);
    w->camera.prm_a=*parameter;
    return &w->camera;
}
static void tyrant_blood_request(BH_PWORK *parent,FW_WORK *work) {
    /* Original allocation precedes callback and parent/time field writes. */
    O_WRK *effect=tyrant_rap_allocate(349u);
    RecvxTyrantRapWork *w=tyrant_rap_work(effect,0);
    RecvxActorSourceState *s=recvx_actor_source_active;
    unsigned slot=0;for(;slot<128u;++slot)if(parent==&s->actors[slot])break;
    if(slot==128u || work!=&s->tyrant[slot] ||
       s->tyrant_generation[slot]!=s->slot_generation[slot])
        recvx_actor_source_require("tyrant.rap.blood-parent");
    w->parent_slot=slot;w->parent_generation=s->slot_generation[slot];
    w->process=tyrant_raw_bhEne19_TyBloodSet;
    w->blood.ewP=parent;w->blood.fwP=work;w->blood.time=0;
}
static void tyrant_blood_validate(EB_WORK *blood) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    unsigned slot=0;
    for(;slot<512u;++slot)if(blood==&s->tyrant_rap[slot].blood)break;
    if(slot==512u)recvx_actor_source_require("tyrant.rap.blood-work");
    RecvxTyrantRapWork *w=tyrant_rap_work(&s->effects[slot],0);
    if(w->parent_slot>=128u || w->parent_generation!=s->slot_generation[w->parent_slot] ||
       blood->ewP!=&s->actors[w->parent_slot] || blood->fwP!=&s->tyrant[w->parent_slot] ||
       s->tyrant_generation[w->parent_slot]!=w->parent_generation)
        recvx_actor_source_require("tyrant.rap.blood-parent-generation");

}
static float *tyrant_camera_offset(void) {
    if(!recvx_actor_source_active->worm_camera_offset)
        recvx_actor_source_require("tyrant.rap.camera-offset-owner");
    return recvx_actor_source_active->worm_camera_offset;
}
static ANM_WORK *tyrant_blood_animation(O_WRK *effect) {
    if(effect->mode0==0u)(void)tyrant_rap_work(effect,1);
    return &tyrant_rap_work(effect,0)->animation;
}
static DSP_WRK *tyrant_blood_display(O_WRK *effect) {
    return &tyrant_rap_work(effect,0)->display;
}
static int tyrant_low32_add(int a,int b) {
    uint32_t bits=(uint32_t)a+(uint32_t)b;int value;memcpy(&value,&bits,sizeof(value));return value;
}
static int tyrant_low32_sub(int a,int b) {
    uint32_t bits=(uint32_t)a-(uint32_t)b;int value;memcpy(&value,&bits,sizeof(value));return value;
}
static unsigned tyrant_sprite_type(unsigned type,unsigned count) {
    if(type>=count)recvx_actor_source_invalid("tyrant.sprite.type");
    return type;
}
/* Read the same live SYS wind as weather and gun sparks, only at the
 * original bhEff305 operands. The room Effect caller revokes this borrow. */
static float tyrant_wind_strength(void) {
    const RecvxWindState *wind=recvx_actor_source_active->effect_wind;
    if(!wind)recvx_actor_source_require("tyrant.wind.owner-required");
    if(!isfinite(wind->strength))recvx_actor_source_invalid("tyrant.wind.strength-nonfinite");
    return wind->strength;
}
static int tyrant_wind_angle(void) {
    const RecvxWindState *wind=recvx_actor_source_active->effect_wind;
    if(!wind)recvx_actor_source_require("tyrant.wind.owner-required");
    return wind->angle;
}
static int tyrant_floor_integer(float value) {
    if(!isfinite(value) || value<0.0f || (double)value>=2147483648.0)
        recvx_actor_source_invalid("tyrant.blood.timer-conversion");
    return (int)value;
}

static R0_WK *tyrant_claw_request(BH_PWORK *parent, const PRM_WRK *prm, unsigned node) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    O_WRK *effect=tyrant_rap_allocate(312u);
    RecvxTyrantRapWork *w=tyrant_rap_work(effect,0);
    const int slot=(int)(effect-s->effects);
    recvx_actor_effect_link_actor(slot,parent);
    recvx_actor_effect_texture_actor(slot,parent);
    w->parent_slot=s->effect_parent[slot].slot;
    w->parent_generation=s->slot_generation[w->parent_slot];
    w->claw_model=s->effect_texture_model[slot];
    w->claw_node=node;
    w->claw.prm=*prm;
    return &w->claw;
}
static R0_WK *tyrant_claw_work(O_WRK *effect) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxTyrantRapWork *w=tyrant_rap_work(effect,0);
    const unsigned slot=(unsigned)(effect-s->effects);
    BH_PWORK *parent=recvx_actor_source_resolve(s,s->effect_parent[slot]);
    if(!parent || parent->id!=19u || w->parent_slot>=128u || parent!=&s->actors[w->parent_slot] ||
       w->parent_generation!=s->slot_generation[w->parent_slot] || w->claw_model>=16u ||
       parent->mlwP!=&parent->mdl[w->claw_model] || w->claw_node<TY_OBJ_CLAW0 ||
       w->claw_node>TY_OBJ_CLAW2 || effect->id!=312u || !(effect->flg&1u))
        recvx_actor_source_require("tyrant.claw.parent-generation");
    ML_WORK *model=parent->mlwP;
    tyrant_model(model,TY_OBJ_ARM_L2,TY_OBJ_ARM_L2);
    tyrant_model(model,(int)w->claw_node,(int)w->claw_node);
    if(w->claw.prm.mtxP!=&model->owP[TY_OBJ_ARM_L2].mtx ||
       w->claw.prm.object!=&model->objP[w->claw_node] || w->claw.prm.texP!=model->texP ||
       (w->claw.mode && (w->claw.mode!=1 || w->claw.mtxP!=&w->claw.mtx_buf)))
        recvx_actor_source_require("tyrant.claw.model-generation");
    return &w->claw;
}
static NJS_MATRIX *tyrant_claw_matrix(BH_PWORK *parent,R0_WK *claw,unsigned node) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    for(unsigned slot=0;slot<512u;++slot)if(claw==&s->tyrant_rap[slot].claw) {
        const RecvxTyrantRapWork *w=&s->tyrant_rap[slot];
        if(w->parent_slot==(unsigned)(parent-s->actors) && w->claw_node==node &&
           tyrant_claw_work(&s->effects[slot])->mode==1)return claw->mtxP;
        break;
    }
    recvx_actor_source_require("tyrant.claw.attack-matrix");
}

static O_WRK *tyrant_trail_request(BH_PWORK *parent,const EFFPRM_WORK *parameter) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    O_WRK *effect=tyrant_rap_allocate(307u);
    RecvxTyrantRapWork *w=tyrant_rap_work(effect,0);
    w->trail.eff_prm=*parameter;
    recvx_actor_effect_link_actor((int)(effect-s->effects),parent);
    recvx_actor_effect_texture_actor((int)(effect-s->effects),parent);
    w->parent_slot=(unsigned)(parent-s->actors);
    w->parent_generation=s->slot_generation[w->parent_slot];
    for(unsigned model=0;model<16u;++model)if(parent->mlwP==&parent->mdl[model]) {
        w->trail_model=model;
        for(unsigned node=0;node<parent->mlwP->obj_num;++node)
            if(parameter->mtxP==&parent->mlwP->owP[node].mtx) {
                w->trail_node=node;return effect;
            }
        for(unsigned k=0;k<512u;++k) {
            RecvxTyrantRapWork *blade=&s->tyrant_rap[k];
            if(parameter->mtxP!=&blade->claw.mtx_buf)continue;
            if(blade->parent_slot!=w->parent_slot || blade->claw_model!=model ||
               tyrant_claw_work(&s->effects[k])->mode!=1)
                recvx_actor_source_require("tyrant.trail.claw-owner");
            w->trail_claw=k+1u;w->trail_claw_epoch=s->effect_epoch[k];
            return effect;
        }
    }
    recvx_actor_source_require("tyrant.trail.matrix-owner");
}
static R07_WORK *tyrant_trail_work(O_WRK *effect) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxTyrantRapWork *w=tyrant_rap_work(effect,0);
    BH_PWORK *parent=recvx_actor_source_resolve(s,s->effect_parent[effect-s->effects]);
    if(!parent || w->parent_slot>=128u || parent!=&s->actors[w->parent_slot] ||
       w->parent_generation!=s->slot_generation[w->parent_slot] || w->trail_model>=16u)
        recvx_actor_source_require("tyrant.trail.parent-generation");
    ML_WORK *model=&parent->mdl[w->trail_model];
    NJS_MATRIX *matrix;
    if(w->trail_claw) {
        const unsigned k=w->trail_claw-1u;
        if(k>=512u || s->effect_epoch[k]!=w->trail_claw_epoch ||
           s->tyrant_rap[k].parent_slot!=w->parent_slot || s->tyrant_rap[k].claw_model!=w->trail_model)
            recvx_actor_source_require("tyrant.trail.claw-generation");
        matrix=tyrant_claw_work(&s->effects[k])->mtxP;
    } else matrix=recvx_actor_model_joint_matrix(model,(int)w->trail_node);
    if(!matrix || w->trail.eff_prm.mtxP!=matrix || w->trail.eff_prm.texP!=model->texP)
        recvx_actor_source_require("tyrant.trail.matrix-generation");
    R07_WORK *trail=&w->trail;
    if(trail->mode0<0 || trail->mode0>2 || trail->vtx_num<0 || trail->vtx_num>17 ||
       trail->vtx_top!=0 || trail->eff_prm.tim< -64 ||
       (!trail->mode0 && trail->eff_prm.tim<=0) ||
       !isfinite(trail->eff_prm.frm_inc) || trail->eff_prm.frm_inc<=0.0f ||
       trail->eff_prm.frm_inc>1.0f)
        recvx_actor_source_invalid("tyrant.trail.control-range");
    return trail;
}
static int tyrant_color_multiply(int a,int b) {
    const unsigned value=(unsigned)a*(unsigned)b;int result;
    memcpy(&result,&value,sizeof(result));return result;
}
static int tyrant_color_shift(int value,unsigned bits) {
    unsigned raw;memcpy(&raw,&value,sizeof(raw));
    raw=(raw>>bits)|((raw&0x80000000u)?(~0u<<(32u-bits)):0u);
    memcpy(&value,&raw,sizeof(value));return value;
}

static void tyrant_spark_request(NJS_POINT3 *,NJS_POINT3 *,unsigned,unsigned,int);
static O_WRK *tyrant_spark_allocate(const Eff308PRM_WORK *parameter) {
    O_WRK *effect=AllocOworkOne();
    if(!effect)return NULL; /* Original bhSetEffSpark accepts exhaustion. */
    effect->flg=1u;effect->id=308u;
    RecvxTyrantRapWork *work=tyrant_rap_work(effect,1);
    work->spark.prm_a=*parameter;
    return effect;
}
static R08_WORK *tyrant_spark_work(O_WRK *effect) {
    R08_WORK *work=&tyrant_rap_work(effect,0)->spark;
    if(work->prm_a.vtx_num<1 || work->prm_a.vtx_num>16 ||
       work->prm_a.time<1 || work->prm_a.time>64 || work->prm_a.tim_rand<0 ||
       work->prm_a.tim_rand>64 || work->mode<0 || work->mode>1)
        recvx_actor_source_invalid("tyrant.spark.control-range");
    return work;
}

static void tyrant_scale(NJS_MATRIX *m,NJS_VECTOR *v) {
    if(!m)m=&recvx_actor_source_active->current_matrix;
    for(unsigned i=0;i<4;++i){(*m)[i]*=v->x;(*m)[4+i]*=v->y;(*m)[8+i]*=v->z;}
}
static void tyrant_transpose(NJS_MATRIX *dst) {
    /* Original VU transposes rotation xyz only, zeroes row w, retains translation. */
    NJS_MATRIX tmp;memcpy(tmp,*dst,sizeof(tmp));
    for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)tmp[i*4+j]=(*dst)[j*4+i];tmp[i*4+3]=0;}
    memcpy(*dst,tmp,sizeof(tmp));
}
static void tyrant_shadow(BH_PWORK *,int,int,int,float,float);
#define PEXP0_F(o) (*(float *)(plp->exp0+(o)))
#define lcmat (&recvx_actor_source_active->tyrant_matrix)
''')
    # All three authored Tyrant variants share the same action family.
    names=re.findall(r'^(?:static )?(?:void|int|float|TY_DMG_MODE|EA_WORK\*|R0_WK\*)\s+(\w+)\([^;\n]*\)',text,re.M)
    names=[n for n in names if n.startswith(('bhEne19','bhEne_PlyAction','bhEne_CalcComb'))]
    def rename(body):
        for n in names:body=re.sub(r'\b'+n+r'\b','tyrant_raw_'+n,body)
        for n in ('En19ActTbl','En19CombWepTbl','En19CombJointTbl','En19PlyActTbl','FlpTbl','Ene19CapColTbl','En19OvlTbl','En19HpTbl','En19AtkRng','Eff30aPrm1','Eff30aPrm2','Eff30aTbl','bhEne19_Mode0','bhEne19_BrainType','bhEne19_CheckDmgLvl'):
            body=re.sub(r'\b'+n+r'\b','tyrant_'+n,body)
        return body
    for n in names:
        old=extract(text,n);proto=old.split('{',1)[0].split('//',1)[0].strip()
        if n=='bhEne19_Damage':proto=proto.replace('()', '(BH_PWORK *unused)')
        if n=='bhEne19_SetLeftClaw':proto=proto.replace('ML_WORK* mlwP','BH_PWORK *parent, ML_WORK* mlwP')
        parts.append(rename(proto)+';')
    prefix=text[text.index('static void (*bhEne19_Mode0'):text.index('// 100% matching!\nvoid bhEne19(')]
    # Function-pointer declarations already use the typed native signatures.
    parts.append(rename(prefix))
    parts.append('''
int recvx_tyrant_motion_remap(const void *table,const char **bytes,size_t *size) {
    if(table!=tyrant_FlpTbl)return -1;
    *bytes=tyrant_FlpTbl;*size=sizeof(tyrant_FlpTbl);return 0;
}
int recvx_tyrant_damage_tables(COMBWEP_WORK **w,size_t *wn,COMBJOINT_WORK **j,size_t *jn) {
    *w=tyrant_En19CombWepTbl;*wn=21;*j=tyrant_En19CombJointTbl;*jn=26;return 0;
}
''')
    for n in names:
        old=extract(text,n);new=rename(old)
        if n=='bhEne19_Damage':new=new.replace('()', '(BH_PWORK *unused)',1).replace('{','{\n    (void)unused;',1)
        if n=='bhEne19':
            a=new.index('            if ((sts & 0x20000000))');z=new.index('            if ((sts & 0x80000000))',a)
            new=new[:a]+'            if ((sts & 0x20000000)) {\n                fwP->cam_clrP=tyrant_camera_request(fwP->e0aP);\n            }\n            if ((sts & 0x10000000)) {\n                tyrant_blood_request(ewP,fwP);\n            }\n'+new[z:].replace('tyrant_raw_bhEne19_SetLeftClaw(mlwP,','tyrant_raw_bhEne19_SetLeftClaw(ewP,mlwP,')
            new=new.replace('    R49_WORK* r49P;', '    /* Optional RAP variant dependencies remain explicit. */')
            new=new.replace('    EB_WORK* ebP;', '')
        if n=='bhEne19_TyBloodSet':
            new=new.replace('    ewP = ebP->ewP;', '    tyrant_blood_validate(ebP);\n    ewP = ebP->ewP;')
            new=new.replace('ebP->time = *prmP++ + rnd;', 'ebP->time = tyrant_floor_integer(*prmP++ + rnd);')
            new=new.replace('*(NJS_POINT3*)&sys->ef.px = *(NJS_POINT3*)&ewP->mlwP->owP[18].mtx[12];', 'tyrant_model(ewP->mlwP,18,18);\n            *(NJS_POINT3*)&sys->ef.px = *(NJS_POINT3*)&ewP->mlwP->owP[18].mtx[12];')
            new=new.replace('sys->ef.type = (rnd & 0x3) + 4;', 'sys->ef.type = (unsigned short)((rnd & 0x3) + 4);')
        if n=='bhEne19_Init':
            new=new.replace('bhEne_CallocWork(sizeof(FW_WORK), 32)','(unsigned char *)tyrant_work(ewP,1)')
            new=new.replace('npSetMemory(ewP->exp0, sizeof(FW_WORK), 0);','(void)tyrant_work(ewP,1);')
            new=new.replace('rySetShadow(', 'tyrant_shadow(')
            new=new.replace('    posP = fwP->ClwPos;', '    tyrant_model(ewP->mlwP,0,25);\n    posP = fwP->ClwPos;')
            new=new.replace('tyrant_raw_bhEne19_ActionChange(ewP, fwP, 0);','(void)tyrant_raw_bhEne19_ActionChange(ewP, fwP, 0);')
            new=new.replace('tyrant_En19PlyActTbl, 17','(ACT_TBL_WORK *)tyrant_En19PlyActTbl, 17')
        if n=='bhEne19_ActionSearch':
            new=new.replace('        val = tyrant_En19ActTbl[middle].label;', '        if(middle<0 || middle>=50)recvx_actor_source_invalid("tyrant.action.search-range");\n        val = tyrant_En19ActTbl[middle].label;')
        if n=='bhEne19_ActionChange':
            new=new.replace('njMemCopy4(&fwP->b_status, &fwP->status, 8);','tyrant_copy_actions(fwP);')
        if n=='bhEne19_ActionMain':
            new=new.replace('s16P[1] += bhSetMotion(ewP, ewP->mtn_add, ewP->mtn_md, ewP->mtn_tp);','s16P[1] += recvx_actor_source_set_motion(ewP, ewP->mtn_add, ewP->mtn_md, ewP->mtn_tp);')
            new=new.replace('    fwP->mtn_rte =','    if(!ewP->mnwP || ewP->mnwP[ewP->mtn_no].frm_num<=1)recvx_actor_source_invalid("tyrant.action.motion-divisor");\n    fwP->mtn_rte =')
        if n=='bhEne19_Event':new=new.replace('    ewP->mlwP->owP[4].flg', '    tyrant_model(ewP->mlwP,4,5);\n    ewP->mlwP->owP[4].flg',1)
        if n=='bhEne19_PositonFix':
            # Function-local FixDat rows are invisible to the shared fix-tree
            # resolver; the call site itself owns their exact spans.
            operand='bhCalcFixOffset(ewP, *tblP, NULL, vaP);'
            if new.count(operand)!=1:raise ValueError('Tyrant PositonFix FixOffset operand drift')
            new=new.replace(operand,'''{
            const char *fix_tree = *tblP;
            const size_t fix_bytes = (fix_tree == FixDatLL || fix_tree == FixDatLR) ?
                sizeof(FixDatLL) : sizeof(FixDatAL);
            recvx_raw_bhCalcFixOffset(ewP, (char *)fix_tree, NULL, vaP, fix_tree, fix_bytes);
        }''',1)
        if n=='bhEne19_CalcEnemy':new=new.replace('    owP = &ewP->mlwP->owP[fwP->watr_top];','    tyrant_model(ewP->mlwP,fwP->watr_top,23);\n    owP = &ewP->mlwP->owP[fwP->watr_top];')
        new=new.replace('bhSetMotion(ewP,','recvx_actor_source_set_motion(ewP,')
        new=new.replace('rand()', 'recvx_actor_source_rand()').replace('RequestEnemySe(', 'recvx_actor_request_enemy_sound(').replace('StartVibrationEx(', 'recvx_actor_enemy_vibration(')
        new=new.replace('bhSetEffParticleMk2(', 'recvx_raw_bhSetEffParticleMk2(')
        new=new.replace('rySetEffBlood2(', 'recvx_rap_blood_set2(').replace('rySetEffBlood(', 'recvx_rap_blood_set(').replace('bhSetEffSpark(', 'tyrant_spark_request(')
        new=new.replace('tyrant_spark_request(&pos, &dir, -1,', 'tyrant_spark_request(&pos, &dir, UINT32_MAX,')
        new=new.replace('njScaleV(', 'tyrant_scale(').replace('njTransposeMatrix(', 'tyrant_transpose(')
        new=new.replace('(NJS_POINT3*)&lcmat;', '(NJS_POINT3*)lcmat;')
        new=new.replace('(en19_freework*)fwP','fwP').replace('(void*)fwP','fwP')
        new=new.replace('bhSetRapEff(310, &fwP->e0aP[1], 8);', '(void)tyrant_camera_request(&fwP->e0aP[1]);').replace('bhSetRapEff(310, &fwP->e0aP[2], 8);', '(void)tyrant_camera_request(&fwP->e0aP[2]);')
        if n=='bhEne19_SetClawPlane':
            new=new.replace('bhSetRapEff(307, &Dat307, 12);', '(void)tyrant_trail_request(ewP, &Dat307);')
        if n=='bhEne19_SetLeftClaw':
            new=new.replace('ML_WORK* mlwP','BH_PWORK *parent, ML_WORK* mlwP')
            new=new.replace('    objP = &mlwP->objP[tgt_obj];','    tyrant_model(mlwP,tgt_bas,tgt_bas);\n    tyrant_model(mlwP,tgt_obj,tgt_obj);\n    objP = &mlwP->objP[tgt_obj];')
            new=new.replace('prm.mdlP = (NJS_MODEL*)objP->model;', 'prm.object = objP;')
            new=new.replace('(R0_WK*)((bhSetRapEff(312, &prm, 9))->free4)', 'tyrant_claw_request(parent,&prm,(unsigned)tgt_obj)')
        if 'bhSetRapEff(' in new:raise ValueError('Tyrant RAP request drift: '+n)
        if n in ('bhEne19_Mv13','bhEne19_Mv14'):
            for blade in ('0','2'):
                operand='fwP->clw'+blade+'P->mtxP'
                if new.count(operand)!=1:raise ValueError('Tyrant claw matrix drift: '+n)
                new=new.replace(operand,'tyrant_claw_matrix(ewP,fwP->clw'+blade+'P,TY_OBJ_CLAW'+blade+')')
        # SetClawPlane keeps the original request and caller order.
        new=new.replace('pdGetPeripheral(0);','/* Original polled peripheral result is unused; shared host already sampled input. */')
        if n=='bhEne19_DmgCheck':
            # No source default exists when combo flags lack bits 0x10..0x40.
            # Track that undefined selection explicitly, rejecting only when
            # the original path actually indexes the effect table.
            if new.count('int dst;')!=1:raise ValueError('Tyrant damage dst declaration drift')
            new=new.replace('int dst;', 'int dst = -1;', 1)
            check = 'ddP = (DD_WORK*)&DmgDat[ewP->comb_wep];'
            selector = 'eff_typ = ddP->eff_nml[dst];'
            combo = 'ddP->eff_nml[dst + 3]'
            if new.count(check) != 1 or new.count(selector) != 1 or new.count(combo) != 2:
                raise ValueError('Tyrant damage selector operand drift')
            new = new.replace(check,
                'if ((unsigned)ewP->comb_wep >= sizeof(DmgDat) / sizeof(*DmgDat))\n'
                '            recvx_actor_source_invalid("tyrant.damage.weapon");\n        ' + check)
            new = new.replace(selector,
                'if (dst < 0) recvx_actor_source_invalid("tyrant.damage.effect-selector");\n                ' + selector)
            # DD_WORK stores two consecutive int[3] arrays. PS2 offset 3
            # denotes the first combo element, beyond the normal subarray.
            new = new.replace(combo, 'ddP->eff_cmb[dst]')
        if n=='bhEne19_MtnAttrbuteGet':
            new=new.replace('    atrP =', '''    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=(unsigned)(ewP-s->actors);
    if(slot>=128u || !ewP->mnwP || ewP->mtn_no>=s->motion_count[slot] || ewP->frm_no<0)
        recvx_actor_source_require("tyrant.motion.attribute-owner");
    const MN_WORK *motion=&ewP->mnwP[ewP->mtn_no];
    if(motion->atrP && (unsigned)(ewP->frm_no/65536)>=motion->frm_num)
        recvx_actor_source_invalid("tyrant.motion.attribute-frame");
    atrP =''',1)
        record(n,old,new)
        spans=[]
        ol,nl=old.splitlines(True),new.splitlines(True)
        oo=[0];nn=[0]
        for line in ol:oo.append(oo[-1]+len(line))
        for line in nl:nn.append(nn[-1]+len(line))
        for tag,a,z,c,d in actor_opcodes(ol, nl):
            if tag!='equal':spans.append(dict(source_start=oo[a],source_end=oo[z],generated_start=nn[c],generated_end=nn[d],source=old[oo[a]:oo[z]],generated=new[nn[c]:nn[d]]))
        inverse=new
        for s in reversed(spans):inverse=inverse[:s['generated_start']]+s['source']+inverse[s['generated_end']:]
        if inverse!=old:raise ValueError('Tyrant inverse drift: '+n)
        receipts[-1].update(source_file='src/ps2/veronica/prog/en19.c',complete=n not in ('bhEne19','bhEne19_Mv13','bhEne19_Mv14') and 'tyrant_spark_request' not in new,adaptation_spans=spans,inverse_matches_source=True,
            caller='bhControlEnemy ID19 type0..2 / original Event and action family',owner='same BH_PWORK and native typed FW_WORK, room and slot generation',remaining='natural validation pending; type2 claw mesh drawn in actor pass')
    parts.append('''
#undef PEXP0_F
#undef lcmat
void bhEne19(BH_PWORK *actor) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(actor->id!=19 || actor->type>2 || s->system.gm_mode>3 || actor->mode0>5 || actor->mode0==4)
        recvx_actor_source_invalid("tyrant.dispatch.domain");
    if(actor->mode0)(void)tyrant_work(actor,0);
    tyrant_raw_bhEne19(actor);
}
''')
    particle=source('src/ps2/veronica/prog/effsub3.c')

    parts.append('#define lcmat (&recvx_actor_source_active->tyrant_matrix)')
    # Type1's real first-frame RAP310/349 dependencies and blood consumers.
    table=re.search(r'static const UV_WORK Tex5uv\[9\].*?\n};',particle,re.S)[0]
    parts.append(table.replace('Tex5uv','tyrant_Tex5uv'))
    parts.append('static const UV_WORK *recvx_effect_tex5_uv(int index) { if(index<0 || index>=9)recvx_actor_source_invalid("effect.tex5.uv-index"); return &tyrant_Tex5uv[index]; }')
    for symbol in ('ryRapTexAnm','ryRapDspSet','ryRapAnmColSet','bhEff303','bhEff305','bhEff306','bhEff30a','bhEff30c','bhEff349','ryLinerColor','bhEff307','bhEff307Drw','bhSetEffSpark','bhEff308','bhEff308Drw'):
        old=extract(particle,symbol);new=old
        for name in ('ryRapTexAnm','ryRapDspSet','ryRapAnmColSet'):
            new=re.sub(r'\b'+name+r'\b','tyrant_'+name,new)
        if symbol=='bhSetEffSpark':
            new=new.replace('void bhSetEffSpark(', 'static void tyrant_spark_request(')
            new=new.replace('OR_WORK* orP;', 'O_WRK* orP;').replace('LGT_WORK* lP;', 'RecvxRoomLightView* lP;')
            new=new.replace('orP = bhSetRapEff(308, (void*)&Eff308Prm[typ_no], 9);', 'if(typ_no<0 || typ_no>=2)recvx_actor_source_invalid("tyrant.spark.parameter-index");\n    orP = tyrant_spark_allocate(&Eff308Prm[typ_no]);')
            new=new.replace('pmbP = (PMB_WORK*)orP->free4 + 1;', 'pmbP = &tyrant_spark_work(orP)->prm_b;')
            new=new.replace('lP = &rom->lgtp[2];', 'lP = recvx_actor_tyrant_spark_light(recvx_actor_source_active->service_context);\n        if(!lP)recvx_actor_source_require("tyrant.spark.room-light2-owner");')
            for old_field,new_field in [('flg','flags'),('lkono','link_object'),('aspd','aspect_speed'),('lkflg','link_flags'),('lsrc','source'),('nr','near_range'),('fr','far_range')]:
                new=re.sub(r'lP->'+old_field+r'\b','lP->'+new_field,new)
            new=new.replace('lP->link_object++;', 'if(lP->link_object==INT32_MAX)recvx_actor_source_invalid("tyrant.spark.light-counter-overflow");\n        lP->link_object++;')
        if symbol=='bhEff308':
            # Original nested initialization blocks redeclare i under /W4.
            new=new.replace('int i; // modified DWARF position ', 'int direction_index; // original direction loop',1)
            new=new.replace('for (i = r08P->prm_a.vtx_num; i > 0; i--, dirP++)', 'for (direction_index = r08P->prm_a.vtx_num; direction_index > 0; direction_index--, dirP++)',1)
            new=new.replace('OR_WORK* orP','O_WRK* orP').replace('r08P = (R08_WORK*)orP->free4;', 'r08P = tyrant_spark_work(orP);')
            new=new.replace('orP->func = (void*)bhEff308Drw;', '/* Original ef_fnc token has a dedicated native line consumer. */')
            new=new.replace('rand()', 'recvx_actor_source_rand()')
            new=new.replace('ax = 182.04445f * (r08P->prm_a.ang_rand * ((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f));', 'ax = (int)(182.04445f * (r08P->prm_a.ang_rand * ((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f)));')
            new=new.replace('ay = 182.04445f * (r08P->prm_a.ang_rand * ((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f));', 'ay = (int)(182.04445f * (r08P->prm_a.ang_rand * ((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f)));')
            new=new.replace('src = pmbP->col_src;', 'src = (int)pmbP->col_src;').replace('dst = pmbP->col_dst;', 'dst = (int)pmbP->col_dst;')
            new=new.replace('src >>= 16;', 'src = tyrant_color_shift(src,16u);').replace('dst >>= 16;', 'dst = tyrant_color_shift(dst,16u);')
            new=new.replace('(~tmp & 0xFF00) << 16', '(int)(((unsigned)~tmp & 0xFF00u) << 16)').replace('(tmp  & 0xFF00) << 16', '(int)(((unsigned)tmp & 0xFF00u) << 16)')
            new=new.replace('sys->winds', 'tyrant_wind_strength()').replace('sys->windr','tyrant_wind_angle()')
            new=new.replace('    case 1:', '    /* fall through */\n    case 1:',1)
            new=new.replace('sys->ef_fnc[sys->ef_fncn++] = (O_WRK*)orP;', 'if(sys->ef_fncn>=512u)recvx_actor_source_invalid("tyrant.spark.queue-capacity");\n            sys->ef_fnc[sys->ef_fncn++] = orP;')
            new=new.replace('colP[0] += r08P->ColAdd[i];', 'colP[0] += (unsigned)r08P->ColAdd[i];').replace('colP[0] -= r08P->ColSub[i];', 'colP[0] -= (unsigned)r08P->ColSub[i];')
        if symbol=='bhEff308Drw':
            new=new.replace('void bhEff308Drw(OR_WORK* orP)', 'void recvx_raw_tyrant_spark_draw(R08_WORK* r08P)')
            new=new.replace('    R08_WORK* r08P;', '').replace('    r08P = (R08_WORK*)orP->free4;', '')
            new=new.replace('njSetMatrix(NULL, cam.mtx);', '/* World endpoints are projected by the same native camera at submission. */')
            new=new.replace('njDrawLine3D(p3cP, p3cP->num, 0x40);', 'recvx_actor_emit_particle_line(p3cP, p3cP->num, 0x40);')
        if symbol=='ryLinerColor':
            new=new.replace('static int ryLinerColor(', 'static int tyrant_liner_color(')
            new=new.replace('rte = 256.0f * rate;', 'rte = (int)(256.0f * rate);')
            new=new.replace('col = (src_col  + ((rte * ((dst_col & 0xFF)     - (src_col & 0xFF)))     >> 8)) & 0xFF;', 'col = tyrant_low32_add(src_col,tyrant_color_shift(tyrant_color_multiply(rte,(dst_col & 0xFF)-(src_col & 0xFF)),8u)) & 0xFF;')
            new=new.replace('col |= (src_col + ((rte * ((dst_col & 0xFF00)   - (src_col & 0xFF00)))   >> 8)) & 0xFF00;', 'col |= tyrant_low32_add(src_col,tyrant_color_shift(tyrant_color_multiply(rte,(dst_col & 0xFF00)-(src_col & 0xFF00)),8u)) & 0xFF00;')
            new=new.replace('col |= (src_col + ((rte * ((dst_col & 0xFF0000) - (src_col & 0xFF0000))) >> 8)) & 0xFF0000;', 'col |= tyrant_low32_add(src_col,tyrant_color_shift(tyrant_color_multiply(rte,(dst_col & 0xFF0000)-(src_col & 0xFF0000)),8u)) & 0xFF0000;')
            new=new.replace('dst_col >>= 8;', 'dst_col = tyrant_color_shift(dst_col,8u);').replace('src_col >>= 8;', 'src_col = tyrant_color_shift(src_col,8u);')
            new=new.replace('col |= ((src_col + ((rte * (tmp - (src_col & 0xFF0000))) >> 8)) << 8) & 0xFF000000;', 'col |= (int)(((unsigned)tyrant_low32_add(src_col,tyrant_color_shift(tyrant_color_multiply(rte,tmp-(src_col & 0xFF0000)),8u)) << 8) & 0xFF000000u);')
        if symbol=='bhEff30c':
            new=new.replace('OR_WORK* orP','O_WRK* orP').replace('(R0_WK*)orP->free4','tyrant_claw_work(orP)')
            new=new.replace('orP->func = (void*)bhEff30cDrw;', '/* The actor renderer consumes this ef_fnc entry with the parent CNK and texture list. */')
            new=new.replace('(NJS_MATRIX*)r0cP->mtx_buf','&r0cP->mtx_buf').replace('*(int*)orP = 0;', 'orP->flg = 0;')
            new=new.replace('case 1:', '/* fall through */\n    case 1:',1)
            new=new.replace('sys->ef_fnc[sys->ef_fncn++] = (O_WRK*)orP;', 'if(sys->ef_fncn>=512u)recvx_actor_source_invalid("tyrant.claw.queue-capacity");\n            sys->ef_fnc[sys->ef_fncn++] = orP;')
        if symbol=='bhEff307':
            new=new.replace('OR_WORK* orP','O_WRK* orP')
            new=new.replace('r07P = (R07_WORK*)&orP->free4;', 'r07P = tyrant_trail_work(orP);')
            new=new.replace('orP->func = (void*)bhEff307Drw;', '/* Native publication consumes the same ef_fnc token. */')
            new=new.replace('sys->winds','tyrant_wind_strength()').replace('sys->windr','tyrant_wind_angle()')
            new=new.replace('case 1:', '/* fall through */\n    case 1:',1)
            new=new.replace('r07P->VtxAlp[vtx] = (unsigned int)r07P->eff_prm.col >> 24;', 'r07P->VtxAlp[vtx] = (int)((unsigned int)r07P->eff_prm.col >> 24);')
            new=new.replace('(*alpP << 24)', '(int)((unsigned)*alpP << 24)')
            new=new.replace('sys->ef_fnc[sys->ef_fncn++] = (O_WRK*)orP;', 'if(sys->ef_fncn>=512u)recvx_actor_source_invalid("tyrant.trail.queue-capacity");\n            sys->ef_fnc[sys->ef_fncn++] = orP;')
        if symbol=='bhEff307Drw':
            new=new.replace('void bhEff307Drw(OR_WORK* orP)', 'void recvx_raw_tyrant_trail_draw(R07_WORK* r07P)')
            new=new.replace('    R07_WORK* r07P;', '').replace('    r07P = (R07_WORK*)orP->free4;', '')
            for call in ('njTextureFilterMode(1);','njColorBlendingMode(0, 8);','njColorBlendingMode(1, 10);','njFogDisable();','njFogEnable();','njSetTexture(r07P->eff_prm.texP);','njSetTextureNum(r07P->eff_prm.tex_id);'):
                new=new.replace(call,'')
            # The four authored calls use a NULL attribute; spacing is not ABI.
            new,spline_calls=re.subn(r'\bnjOverhauserSpline\(([^\n]*?),[ \t]*NULL[ \t]*,',
                r'recvx_room_overhauser_spline(\1,',new)
            if spline_calls!=4 or 'njOverhauserSpline(' in new:
                raise ValueError('Tyrant trail spline NULL-attribute operand drift')
            new=new.replace('ryLinerColor(', 'tyrant_liner_color(')
            new=new.replace('r07P->poly[0].col = r07P->poly[1].col = col;', 'r07P->poly[0].col = r07P->poly[1].col = (unsigned)col;').replace('r07P->poly[2].col = r07P->poly[3].col = col;', 'r07P->poly[2].col = r07P->poly[3].col = (unsigned)col;')
            new=new.replace('njDrawTexture3DEx(r07P->poly, 4, 1);', 'recvx_actor_emit_tyrant_trail(r07P->poly,1);')
            new=new.replace('npDrawPlane((NJS_POINT3*)&r07P->poly[0].x, (NJS_POINT3*)&r07P->poly[1].x, (NJS_POINT3*)&r07P->poly[3].x, (NJS_POINT3*)&r07P->poly[2].x, col);', 'for(unsigned vertex=0;vertex<4u;++vertex)r07P->poly[vertex].col=col?(unsigned)col:0x80808080u;\n            recvx_actor_emit_tyrant_trail(r07P->poly,0);')
        if symbol in ('bhEff30a','bhEff349'):
            new=new.replace('OR_WORK* orP','O_WRK* orP')
            if symbol=='bhEff30a':
                new=new.replace('r0aP = (R0A_WORK*)orP->free4;', 'r0aP = &tyrant_rap_work(orP,0)->camera;')
                new=new.replace('cam.ofx = cam.ofy = cam.ofz = 0;', '{ float *offset=tyrant_camera_offset(); offset[0]=offset[1]=offset[2]=0; }')
                new=new.replace('cam.mtx','&recvx_actor_source_active->effect_camera.mtx')
                new=new.replace('(NJS_VECTOR*)&cam.ofx','(NJS_VECTOR*)tyrant_camera_offset()')
                new=new.replace('r0aP->ang_x += r0aP->prm_a.add_ax;', 'r0aP->ang_x = tyrant_low32_add(r0aP->ang_x,r0aP->prm_a.add_ax);')
                new=new.replace('r0aP->ang_y += r0aP->prm_a.add_ay;', 'r0aP->ang_y = tyrant_low32_add(r0aP->ang_y,r0aP->prm_a.add_ay);')
            else:
                # Authored TyBlood349 supplies process only. No invented draw.
                new=new.replace('R49_WORK* r49P;', 'RecvxTyrantRapWork* r49P;')
                new=new.replace('r49P = (R49_WORK*)orP->free4;', 'r49P = tyrant_rap_work(orP,0);')
                new=new.replace('r49P->fnc_prcP','r49P->process').replace('&r49P->free','&r49P->blood')
                start=new.index('    if (r49P->fnc_drwP != NULL)')
                new=new[:start]+new[new.index('\n}',start):]
        if symbol=='ryRapDspSet':
            start=new.index('    vbP = &dspP->VtxBuf->x;')
            new=new[:start]+'''    for(unsigned i=0;i<4u;++i) {
        dspP->VtxBuf[i].x=(i&2u)?tmp:-tmp;
        dspP->VtxBuf[i].y=(i&1u)?-tmp:tmp;
        dspP->VtxBuf[i].z=0.0f;
    }
}'''
            new=new.replace('    float* vbP;', '')
        if symbol=='bhEff303':
            new=new.replace('anmP = (ANM_WORK*)((char*)oP + 1028);','anmP = tyrant_blood_animation(oP);')
            new=new.replace('dspP =  (DSP_WRK*)((char*)oP + 1060);','dspP = tyrant_blood_display(oP);')
            new=new.replace('&PrmTbl[oP->type]', '&PrmTbl[tyrant_sprite_type(oP->type,8u)]')
            new=new.replace('Tex5uv','tyrant_Tex5uv')
            call='tyrant_ryRapTexAnm(anmP, dspP, FALSE)'
            if new.count(call)!=2:
                raise ValueError('RAP303 UV animation caller drift')
            new=new.replace(call,'tyrant_ryRapTexAnm(anmP, dspP, FALSE, sizeof(tyrant_Tex5uv) / sizeof(tyrant_Tex5uv[0]))')
            new=new.replace('prmP->color, prmP->color & 0xFFFFFF', '(int)prmP->color, (int)(prmP->color & 0xFFFFFFu)')
            new=new.replace('anmP->color += anmP->col_add;', 'anmP->color = tyrant_low32_add(anmP->color,anmP->col_add);')
            new=new.replace('anmP->color -= anmP->col_sub;', 'anmP->color = tyrant_low32_sub(anmP->color,anmP->col_sub);')
        if symbol=='ryRapTexAnm':
            # Re-express the exact original four vertex writes with typed
            # fields; no float*/int* aliasing or pointer-stride byte overlay.
            new=new.replace('DSP_WRK* dspP, int bol)', 'DSP_WRK* dspP, int bol, size_t uv_count)')
            start=new.index('        uvP = &anmP->uv_tabP[anm_no];')
            stop=new.index('        if (bol != FALSE)',start)
            new=new[:start]+'''        if ((size_t)anm_no >= uv_count)
            recvx_actor_source_invalid("rap-blood.uv-index");
        uvP = &anmP->uv_tabP[anm_no];
        for(unsigned i=0;i<4u;++i) {
            dspP->VtxBuf[i].u=uvP->u+((i&2u)?uvP->xs:0.0f);
            dspP->VtxBuf[i].v=uvP->v+((i&1u)?uvP->ys:0.0f);
            dspP->VtxBuf[i].col=col;
        }
'''+new[stop:]
            new=new.replace('    float* tvP;', '')
        if symbol=='ryRapTexAnm':
            new=new.replace('anmP->color += anmP->col_add;', 'anmP->color = tyrant_low32_add(anmP->color,anmP->col_add);')
            new=new.replace('anmP->color -= anmP->col_sub;', 'anmP->color = tyrant_low32_sub(anmP->color,anmP->col_sub);')
        if symbol=='ryRapAnmColSet':
            new=new.replace('    addP =', '    if(col_cnt<=0)recvx_actor_source_invalid(\"tyrant.blood.color-divisor\");\n    addP =',1)
            new=new.replace('(~tmp & 0xFF00) << 16', '((unsigned)~tmp & 0xFF00u) << 16').replace('(tmp & 0xFF00)  << 16', '((unsigned)tmp & 0xFF00u) << 16')
        if symbol=='bhEff306':
            new=new.replace('rand()', 'recvx_actor_source_rand()')
            new=new.replace('static const int ColTbl', 'static const unsigned ColTbl')
            new=new.replace('static UV_WORK* TexTab', 'static const UV_WORK* TexTab')
            new=new.replace('oP->type = (int)(255.0f * (-recvx_actor_source_rand() / -2.1474836E9f)) & 7;',
                            'oP->type = (unsigned short)((int)(255.0f * (-recvx_actor_source_rand() / -2.1474836E9f)) & 7);')
            new=new.replace('&Eff306Prm[oP->type]', '&Eff306Prm[tyrant_sprite_type(oP->type,8u)]')
            new=new.replace('cam.wpx','recvx_actor_source_active->tyrant_camera_position[0]')
            new=new.replace('oP->ct0 = oP->mtn_no = prmP->time0;', 'oP->ct0 = prmP->time0; oP->mtn_no = (unsigned)prmP->time0;')
            new=new.replace('oP->ct0 = oP->mtn_no;', 'oP->ct0 = (int)oP->mtn_no;')
            new=new.replace(' / prmP->time0;', ' / (float)prmP->time0;')
            new=new.replace('uvP = (UV_WORK*)oP->exp0 + oP->ct3;',
                            'if (oP->exp0 != (unsigned char*)Tex8uv) recvx_actor_source_invalid("effect306.uv-owner");\n        uvP = Tex8uv + tyrant_sprite_type((unsigned)oP->ct3,10u);')
            new=new.replace('((O_WRK*)oP->lkwkp)', '((BH_PWORK*)oP->lkwkp)')
        if symbol=='bhEff305':
            if new.count('sys->winds')!=1 or new.count('sys->windr')!=1:
                raise ValueError('Tyrant305 wind source operands drift')
            new=new.replace('sys->winds','tyrant_wind_strength()').replace('sys->windr','tyrant_wind_angle()')
            new=new.replace('&Eff305Prm[oP->type]', '&Eff305Prm[tyrant_sprite_type(oP->type,4u)]')
            new=new.replace('&Tex2uv[oP->ct3]', '&Tex2uv[tyrant_sprite_type((unsigned)oP->ct3,8u)]')
            new=new.replace('cam.wpx','recvx_actor_source_active->tyrant_camera_position[0]')
            new=new.replace('oP->ct1 = prmP->color;', 'oP->ct1 = (int)prmP->color;')
            new=new.replace('oP->ct2 = (prmP->color / oP->ct0) & 0xFF000000;', 'oP->ct2 = (int)((prmP->color / (unsigned)oP->ct0) & 0xFF000000u);')
            new=new.replace('oP->ct1 -= oP->ct2;', 'oP->ct1 = tyrant_low32_sub(oP->ct1,oP->ct2);')
        new=new.replace('sys->ef_trs[sys->ef_trsn++] = oP;', 'if(sys->ef_trsn>=512u)recvx_actor_source_invalid("tyrant.sprite.queue-capacity");\n        sys->ef_trs[sys->ef_trsn++] = oP;')
        # Explicit source conversions, no compiler-warning suppression.
        if symbol=='ryRapTexAnm':
            new=new.replace('col = anmP->color;', 'col = (unsigned)anmP->color;')
        if symbol=='bhEff305':
            new=new.replace('    NJS_TEXTURE_VTX* tvP;', '')
            new=new.replace('col = oP->ct1;', 'col = (unsigned)oP->ct1;')
        new=new.replace('FALSE', '0')
        record(symbol,old,new)
        spans=[dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d]) for tag,a,b,c,d in actor_opcodes(old, new) if tag!='equal']
        inverse=new
        for span in reversed(spans):
            a,b=span['generated_start'],span['generated_end'];inverse=inverse[:a]+span['source']+inverse[b:]
        if inverse!=old:raise ValueError('Tyrant RAP inverse drift: '+symbol)
        receipts[-1].update(adaptation_spans=spans,inverse_matches_source=True)
        receipts[-1].update(complete=symbol not in ('bhEff349','bhEff307Drw'),source_file='src/ps2/veronica/prog/effsub3.c',
            caller='bhEne19/29_SetDmgEffect -> ID306 linked sprite' if symbol=='bhEff306' else 'RM5840 ID19/type2 RAP312; RM5010 ID19/type1 RAP310/349 ->303; Mv10/13/14 ->SetClawPlane307 / bhSetEffSpark308; actual room light2',
            owner='same shared512 reservation/epoch, native typed RAP payload, same FW_WORK and live camera offset',
            remaining='349 process-only;307 draw actual textured claw path wired, untextured publication required;type2 claw uses parent CNK renderer; natural battle pending;308 spark uses original shared16-particle control and room light2')

    parts.append('#undef lcmat')

    old=extract(particle,'rySetShadow')
    new=old.replace('O_WRK* rySetShadow(', 'static O_WRK* tyrant_shadow_source(')
    new=new.replace('    owP = ewP->mlwP->owP;', '    owP = ewP->mlwP->owP;')
    for field,node in [('ct0','obj0'),('ct1','obj1'),('ct2','obj2')]:
        new=re.sub(r'oP->'+field+r' = \(int\)&owP\['+node+r'\]\.mtx\[12\];[^\n]*',
            'oP->'+field+' = '+node+'; /* native joint ordinal; parent generation owns storage */',new)
    new=new.replace('    O_WORK* owP;', '').replace('        owP = ewP->mlwP->owP;', '')
    record('rySetShadow',old,new)
    receipts[-1].update(complete=True,source_file='src/ps2/veronica/prog/effsub3.c',caller='ID19 original Init',owner='shared512 O_WRK; native joint ordinals and source parent generation')
    old=extract(particle,'bhEff304')
    new=old.replace('(NJS_POINT3*)oP->ct0','tyrant_shadow_point(oP,oP->ct0)').replace('(NJS_POINT3*)oP->ct1','tyrant_shadow_point(oP,oP->ct1)').replace('(NJS_POINT3*)oP->ct2','tyrant_shadow_point(oP,oP->ct2)')
    new=new.replace('sys->ef_mdf[sys->ef_mdfn++] = oP;', 'if(sys->ef_mdfn>=512u)recvx_actor_source_invalid("tyrant.shadow.queue-capacity");\n        sys->ef_mdf[sys->ef_mdfn++] = oP;')
    parts.append('''
static NJS_POINT3 *tyrant_shadow_point(O_WRK *effect,int node) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=(unsigned)(effect-s->effects);
    if(slot>=512u)recvx_actor_source_invalid("tyrant.shadow.slot");
    BH_PWORK *parent=recvx_actor_source_resolve(s,s->effect_parent[slot]);
    if(!parent || parent!=(BH_PWORK *)effect->lkwkp || (parent->id!=19 && parent->id!=29))
        recvx_actor_source_require("shadow.parent-generation");
    return (NJS_POINT3 *)&(*recvx_actor_model_joint_matrix(parent->mlwP,node))[12];
}
''')
    record('bhEff304',old,new)
    receipts[-1].update(complete=True,source_file='src/ps2/veronica/prog/effsub3.c',caller='shared512 ascending Effect',owner='same O_WRK and live parent joint matrices, original modifier queue')
    parts.append('''
static void tyrant_shadow(BH_PWORK *actor,int a,int b,int c,float x,float z) {
    tyrant_model(actor->mlwP,0,a>b?(a>c?a:c):(b>c?b:c));
    O_WRK *op=tyrant_shadow_source(actor,a,b,c,x,z);
    if(op)recvx_actor_particle_link_record(op,actor);
}
''')
