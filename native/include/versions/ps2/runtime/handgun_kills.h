#ifndef RECVX_PS2_HANDGUN_KILLS_H
#define RECVX_PS2_HANDGUN_KILLS_H

/* Source enemy IDs, followed by the three-hit test flag. A clear flag uses
 * one accepted hit. Source immunity and scripted deaths remain authoritative.
 * Registration does not bypass an unported enemy controller. */
#define RECVX_HANDGUN_ENEMIES(X) \
    X(zombie, 1, 0) \
    X(gulp_worm, 2, 1) \
    X(black_widow, 3, 0) \
    X(cerberus, 4, 0) \
    X(hunter, 5, 0) \
    X(moth, 6, 0) \
    X(bat, 7, 0) \
    X(bandersnatch, 9, 0) \
    X(ant_a, 10, 0) \
    X(spotter, 11, 0) \
    X(alexia_1, 12, 1) \
    X(alexia_2, 13, 1) \
    X(alexia_3, 14, 1) \
    X(nosferatu, 15, 1) \
    X(monster_steve, 17, 1) \
    X(alexia_tentacle, 18, 0) \
    X(tyrant, 19, 1) \
    X(ant_b, 20, 0) \
    X(albinoid_infant, 21, 0) \
    X(albinoid_adult, 22, 0) \
    X(giant_black_widow, 23, 1) \
    X(baby_black_widow, 24, 0) \
    X(anatomist_zombie, 26, 0) \
    X(tentacle, 29, 0) \
    X(alexia_baby, 30, 0)

#define RECVX_HANDGUN_MASK(name, id, three_hits) | (1u << id)
#define RECVX_HANDGUN_ENEMY_MASK (0u RECVX_HANDGUN_ENEMIES(RECVX_HANDGUN_MASK))
#endif
