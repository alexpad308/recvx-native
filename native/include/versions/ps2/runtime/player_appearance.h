#pragma once
#include <string.h>

typedef enum RecvxPlayerAppearance {
    RECVX_PLAYER_APPEARANCE_ORIGINAL = 0,
    RECVX_PLAYER_APPEARANCE_ALEXIA_FIRST_FORM,
    RECVX_PLAYER_APPEARANCE_RODRIGO,
    RECVX_PLAYER_APPEARANCE_ALFRED,
    RECVX_PLAYER_APPEARANCE_ALEXIA_DRESS,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_PRISONER,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_02,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_04,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_06,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_09,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_31,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_32,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_35,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_36,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_01,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_03,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_05,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_07,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_08,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_10,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_21,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_33,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_34,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_37,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_38,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_39,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_40,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_41,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_42,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_ANATOMIST,
    RECVX_PLAYER_APPEARANCE_ZOMBIE_SCRIPTED_PRISONER,
    RECVX_PLAYER_APPEARANCE_CLAIRE,
    RECVX_PLAYER_APPEARANCE_CLAIRE_RACING,
    RECVX_PLAYER_APPEARANCE_CHRIS,
    RECVX_PLAYER_APPEARANCE_STEVE,
    RECVX_PLAYER_APPEARANCE_WESKER,
    RECVX_PLAYER_APPEARANCE_COUNT
} RecvxPlayerAppearance;

/* Story doubles use the installed story identity, even during a control lock.
 * Only the humanoid first form shares the story rig during combat. */
typedef enum RecvxStoryNpc {
    RECVX_NPC_STEVE, RECVX_NPC_CLAIRE, RECVX_NPC_ALFRED, RECVX_NPC_ALEXIA,
    RECVX_NPC_RODRIGO, RECVX_NPC_WESKER,
    RECVX_NPC_CHRIS, RECVX_NPC_ALEXIA_FIRST_FORM, RECVX_NPC_COUNT
} RecvxStoryNpc;

static inline RecvxStoryNpc recvx_story_npc(unsigned id, unsigned story)
{
    if (story >= 4u) return RECVX_NPC_COUNT;
    switch (id) {
    case 43: case 93: return story == 2u ? RECVX_NPC_COUNT : RECVX_NPC_STEVE;
    case 42: case 92: return story == 1u ? RECVX_NPC_COUNT : RECVX_NPC_CHRIS;
    case 91: return story == 0u ? RECVX_NPC_COUNT : RECVX_NPC_CLAIRE;
    case 44: case 94: case 96: return RECVX_NPC_ALFRED;
    case 95: return RECVX_NPC_ALEXIA;
    case 12: return RECVX_NPC_ALEXIA_FIRST_FORM;
    case 98: return RECVX_NPC_RODRIGO;
    case 47: case 49: case 97: return story == 3u ? RECVX_NPC_COUNT : RECVX_NPC_WESKER;
    default: return RECVX_NPC_COUNT;
    }
}

/* Overrides select a SYSTEM.AFS body, movement set and player sound bank.
 * RDX skins always inherit the current story actor, even after an override. */
static inline int recvx_player_appearance_overlay(RecvxPlayerAppearance choice)
{
    return choice > RECVX_PLAYER_APPEARANCE_ORIGINAL && choice < RECVX_PLAYER_APPEARANCE_CLAIRE;
}

static inline unsigned recvx_player_appearance_profile(RecvxPlayerAppearance choice, unsigned story)
{
    if (story >= 4u) return story;
    switch (choice) {
    case RECVX_PLAYER_APPEARANCE_CLAIRE:
    case RECVX_PLAYER_APPEARANCE_CLAIRE_RACING: return 0u;
    case RECVX_PLAYER_APPEARANCE_CHRIS: return 1u;
    case RECVX_PLAYER_APPEARANCE_STEVE: return 2u;
    case RECVX_PLAYER_APPEARANCE_WESKER: return 3u;
    default: return story;
    }
}

static inline int recvx_player_appearance_costume(RecvxPlayerAppearance choice, int story_costume)
{
    if (choice == RECVX_PLAYER_APPEARANCE_CLAIRE_RACING) return 1;
    if (choice >= RECVX_PLAYER_APPEARANCE_CLAIRE && choice < RECVX_PLAYER_APPEARANCE_COUNT) return 0;
    return story_costume;
}

/* Shared, serialized names in enum order for startup, INI and host console. */
static inline const char *recvx_player_appearance_name(RecvxPlayerAppearance appearance)
{
    static const char *const names[] = {
        "original",
        "alexia-first-form",
        "rodrigo",
        "alfred",
        "alexia-dress",
        "zombie-prisoner",
        "zombie-02",
        "zombie-04",
        "zombie-06",
        "zombie-09",
        "zombie-31",
        "zombie-32",
        "zombie-35",
        "zombie-36",
        "zombie-01",
        "zombie-03",
        "zombie-05",
        "zombie-07",
        "zombie-08",
        "zombie-10",
        "zombie-21",
        "zombie-33",
        "zombie-34",
        "zombie-37",
        "zombie-38",
        "zombie-39",
        "zombie-40",
        "zombie-41",
        "zombie-42",
        "zombie-anatomist",
        "zombie-scripted-prisoner",
        "claire",
        "claire-racing",
        "chris",
        "steve",
        "wesker",
    };
#ifdef __cplusplus
    static_assert(sizeof(names) / sizeof(names[0]) == RECVX_PLAYER_APPEARANCE_COUNT,
        "player appearance names match the enum");
#else
    _Static_assert(sizeof(names) / sizeof(names[0]) == RECVX_PLAYER_APPEARANCE_COUNT,
        "player appearance names match the enum");
#endif
    const unsigned index = (unsigned)appearance;
    return index < sizeof(names) / sizeof(names[0]) ? names[index] : 0;
}

static inline int recvx_player_appearance_parse(const char *name, RecvxPlayerAppearance *appearance)
{
    if (!name || !appearance) return 0;
    for (unsigned i = 0; i < RECVX_PLAYER_APPEARANCE_COUNT; ++i) {
        const RecvxPlayerAppearance choice = (RecvxPlayerAppearance)i;
        if (strcmp(name, recvx_player_appearance_name(choice)) == 0) {
            *appearance = choice;
            return 1;
        }
    }
    return 0;
}
