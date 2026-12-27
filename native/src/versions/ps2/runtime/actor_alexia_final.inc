/* Included by make_alexia_final_source.py after its private declarations.
 * No pointer is stored in any of the three 32-bit exp0 layouts. */
#define FINAL_WORK (recvx_actor_source_active->alexia_final)

static RecvxActorSourceRef final_ref(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    for (unsigned i = 0; i < s->system.ewk_n && i < 128; ++i)
        if (actor == &s->actors[i] && (actor->flg & 1u) && s->slot_generation[i])
            return (RecvxActorSourceRef){ s->room_generation, s->slot_generation[i], i };
    recvx_actor_source_require("alexia.final.actor-generation");
}

static BH_PWORK *final_link(unsigned index)
{
    RecvxAlexiaFinalWork *w = &FINAL_WORK;
    if (!index || index >= 25u || !w->links[index] ||
        recvx_actor_source_resolve(recvx_actor_source_active, w->refs[index]) != w->links[index])
        recvx_actor_source_require("alexia.final.child-generation");
    return w->links[index];
}

static void final_bind(BH_PWORK *parent, unsigned index, BH_PWORK *child)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    RecvxAlexiaFinalWork *w = &FINAL_WORK;
    if (!index || index >= 25u || !child ||
        child->id != (index <= 10u ? 18u : index <= 22u ? 30u : index == 23u ? 14u : 31u) ||
        parent != recvx_actor_source_resolve(s, w->owner))
        recvx_actor_source_require("alexia.final.child-owner");
    w->refs[index] = final_ref(child);
    w->links[index] = child;
    s->linked_parent[w->refs[index].slot] = w->owner;
}

static void final_spawn(BH_PWORK *parent, unsigned index, ETTY_WORK *entry)
{
    BH_PWORK *child = bhSetEnemy(entry, rom->ene_n);
    if (!child) recvx_actor_source_require("alexia.final.child-allocation");
    final_bind(parent, index, child);
}

static unsigned char *final_allocate(BH_PWORK *actor)
{
    RecvxAlexiaFinalWork *w = &FINAL_WORK;
    if (w->owner.room_generation && recvx_actor_source_resolve(recvx_actor_source_active, w->owner))
        recvx_actor_source_require("alexia.final.duplicate-owner");
    memset(w, 0, sizeof(*w));
    w->owner = final_ref(actor);
    return w->body.raw;
}

static void final_parent(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    static const unsigned counts[14] = {23,3,3,3,3,3,3,3,3,3,14,14,14,20};
    if (actor->mode0 >= 6u || (actor->mode0 == 1u && (actor->mode2 >= 4u || actor->type > 1u)) ||
        (actor->mode0 == 3u && actor->mode2))
        recvx_actor_source_invalid("alexia.final.dispatch");
    if (actor->mlwP != actor->mdl || !actor->mnwP || !actor->mnwPb ||
        s->system.ewk_n > 128u || !s->room_generation)
        recvx_actor_source_require("alexia.final.model-owner");
    for (unsigned i = 0; i < 14u; ++i)
        if (actor->mdl[i].obj_num != counts[i] || !actor->mdl[i].objP || !actor->mdl[i].owP)
            recvx_actor_source_require("alexia.final.model-shape");
    if (!actor->exp0 && !actor->mode0) return;
    if (actor->exp0 != FINAL_WORK.body.raw || recvx_actor_source_resolve(s, FINAL_WORK.owner) != actor)
        recvx_actor_source_require("alexia.final.expansion-owner");
    if (actor->mode0 && actor->mode0 != 5u) {
        int count = *(int *)(actor->exp0 + 108);
        if (count < 0 || count > 12) recvx_actor_source_invalid("alexia.final.baby-count");
        for (int i = 0; i < count; ++i) (void)final_link(11u + (unsigned)i);
    }
}

static void final_child(BH_PWORK *actor, int arm)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    BH_PWORK *parent = recvx_actor_source_resolve(s, FINAL_WORK.owner);
    static const unsigned model[10] = {10,1,4,7,10,10,10,10,10,10};
    if (actor->mode0 >= 6u || actor->type >= (arm ? 6u : 10u) ||
        (actor->mode0 == 1u && actor->mode2 >= (arm ? 2u : 6u)))
        recvx_actor_source_invalid("alexia.final.child-dispatch");
    if (!parent || parent->id != 13u || actor->lkwkp != (unsigned char *)parent ||
        actor != final_link(arm ? 24u : 1u + actor->type) ||
        actor->mlwP != &parent->mdl[arm ? 13u : model[actor->type]] ||
        (arm && (actor->mnwP != parent->mnwP || s->source_controllers[31] != bhEne13B)))
        recvx_actor_source_require("alexia.final.model-donor");
    if ((actor->mode0 || actor->exp0) &&
        actor->exp0 != (arm ? FINAL_WORK.arm.raw : FINAL_WORK.tentacles[actor->type].raw))
        recvx_actor_source_require("alexia.final.child-work");
}

static ATR_WORK *final_wall(unsigned index)
{
    if (index >= 30u || !FINAL_WORK.walls[index] || sys->mwalp != recvx_actor_source_active->dynamic_wall_storage ||
        sys->mwal_n < 1 || sys->mwal_n > 64 ||
        FINAL_WORK.walls[index] < sys->mwalp || FINAL_WORK.walls[index] >= sys->mwalp + sys->mwal_n)
        recvx_actor_source_require("alexia.final.wall-owner");
    return FINAL_WORK.walls[index];
}

static unsigned final_vertex_count(NJS_CNK_MODEL *model)
{
    if (!model || !model->vlist || model->vlist_size < sizeof(RecvxFinalHeader))
        recvx_actor_source_require("alexia.final.vertex-stream");
    const RecvxFinalHeader *h = (const RecvxFinalHeader *)model->vlist;
    if (h->ucType != 0x33u || h->usIndexOfs || h->usSize != 15u + 8u * h->usIndexMax ||
        h->usIndexMax > (model->vlist_size - sizeof(*h)) / 32u)
        recvx_actor_source_require("alexia.final.vertex-format");
    return h->usIndexMax;
}

static NJS_VECTOR *final_backup(int no, unsigned count)
{
    RecvxAlexiaFinalWork *w = &FINAL_WORK;
    if ((unsigned)no >= 50u || w->cursor > 1277u || count > 1277u - w->cursor)
        recvx_actor_source_require("alexia.final.vertex-capacity");
    NJS_VECTOR *address = (NJS_VECTOR *)&w->saved[w->cursor * 2u];
    w->cursor += count;
    w->vertex_count[no] = count;
    return address;
}

static void final_flying(BH_PWORK *actor)
{
    if (actor->mode0 >= 6u || actor->type >= 2u ||
        (actor->mode0 == 1u && actor->mode2 >= 12u) ||
        (actor->mode0 == 2u && actor->mode2) || (actor->mode0 == 3u && actor->mode2 >= 2u))
        recvx_actor_source_invalid("alexia.final.flying-dispatch");
    if (actor != final_link(23) || (!actor->type &&
        recvx_actor_source_link_parent(recvx_actor_source_active,actor) == NULL) ||
        !actor->mlwP || !actor->mlwP->owP || !actor->mlwP->objP || actor->mlwP->obj_num != 22u ||
        !actor->mnwP || !actor->mnwPb || !plp->mlwP || !plp->mlwP->owP || plp->mlwP->obj_num < 6u ||
        sys->enow >= 128u || ((actor->mode0 || actor->exp0) && actor->exp0 != FINAL_WORK.flying.raw))
        recvx_actor_source_require("alexia.final.flying-owner");
}

static unsigned char *final_baby_work(BH_PWORK *actor)
{
    for (unsigned i=0; i<12u; ++i)
        if (FINAL_WORK.links[11u+i] == actor && final_link(11u+i) == actor)
            return FINAL_WORK.babies[i].raw;
    recvx_actor_source_require("alexia.final.baby-slot");
}

static void final_baby(BH_PWORK *actor)
{
    if (actor->mode0 >= 6u || actor->type ||
        (actor->mode0 == 1u && actor->mode2 >= 8u) ||
        ((actor->mode0 == 3u || actor->mode0 == 4u) && actor->mode2 >= 2u))
        recvx_actor_source_invalid("alexia.final.baby-dispatch");
    if (!recvx_actor_source_link_parent(recvx_actor_source_active,actor) ||
        !actor->mnwP || !actor->mnwPb ||
        ((actor->mode0 || actor->exp0) && actor->exp0 != final_baby_work(actor)))
        recvx_actor_source_require("alexia.final.baby-owner");
    for (unsigned i=0; i<2u; ++i)
        if (!actor->mdl[i].owP || !actor->mdl[i].objP || actor->mdl[i].obj_num!=17u)
            recvx_actor_source_require("alexia.final.baby-model");
}

/* EN14 +0x244 is an optional dodge target. MV04 and MV11 run before
 * bhEne14 scans the pool again, so a retired shot may already be replaced. */
static O_WRK *final_rocket(void)
{
    const unsigned slot = FINAL_WORK.rocket_slot;
    const uint64_t epoch = FINAL_WORK.rocket_epoch;
    if (!epoch) return NULL;
    if (slot >= 512u || recvx_actor_source_active->effect_epoch[slot] < epoch)
        recvx_actor_source_require("alexia.final.launcher-generation");
    if (recvx_actor_source_active->effect_epoch[slot] != epoch) return NULL;

    O_WRK *rocket = &eff[slot];
    if (!(rocket->flg & 1u) || (rocket->stflg & 0x1000000u) ||
        rocket->id != 130u || rocket->type != 4u)
        return NULL;
    return rocket;
}
