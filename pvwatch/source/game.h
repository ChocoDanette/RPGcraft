// PVwatch - regles de la capture de point, personnages, tirs
#ifndef GAME_H
#define GAME_H

#include "common.h"

#define TEAM_SIZE 6
#define NUM_ACTORS (2 * TEAM_SIZE) // 0 = joueur, 1-5 = allies, 6-11 = ennemis
#define TEAM_OF(i) ((i) >= TEAM_SIZE)

typedef enum { R_TANK, R_DPS, R_HEAL } Role;

typedef struct {
    V3 p;             // pieds
    int32_t vy;
    int yaw, hp, maxhp, cool, anim;
    Role role;
    int dead;         // images avant la reapparition (0 = en vie)
    int flash;        // vient d'etre touche
    int target;       // ennemi en vue, ou -1
    int patient;      // allie soigne, ou -1
    int shield, shield_wait; // tank : points du bouclier, attente s'il est brise
    int32_t gx, gz;   // place visee pres du point
    int think;
    int blocked, steer, steer_yaw; // pour se degager d'un obstacle
} Actor;

typedef struct { V3 p, d; int32_t speed; int life, dmg, owner; uint8_t color; } Shot;
typedef struct { V3 p, v; int life; uint8_t color; } Bit;
typedef struct { V3 p; int wait; } Pack; // trousse de soin
#define MAX_SHOTS 64
#define MAX_BITS 64
#define NUM_PACKS 2

#define CAPTURE_MAX 960      // 8 s seul sur le point, 4 s a trois ou plus
#define SCORE_MAX (70 * 60)  // tenir le point 70 s en tout
#define UNLOCK_TIME (15 * 60)
#define RESPAWN_TIME (4 * 60)
#define RESPAWN_HOLDER (12 * 60) // pour l'equipe qui tient le point
#define SHIELD_MAX 250
#define DASH_COOL (4 * 60)
#define GRENADE_COOL (7 * 60)

typedef struct {
    Actor act[NUM_ACTORS];
    Shot shot[MAX_SHOTS];
    Bit bits[MAX_BITS];
    Pack pack[NUM_PACKS];
    struct { V3 p, v; int life; } grenade;
    int level;         // 0 facile, 1 normal, 2 difficile
    bool human;        // le joueur est aux commandes (sinon demonstration)
    int frame;
    int locked;        // images avant l'ouverture du point
    int owner;         // equipe qui tient le point, ou -1
    int cap_team, cap; // capture en cours
    bool contested, overtime;
    int score[2];
    int winner;        // -1 = partie en cours
    // joueur
    int kills, deaths, hit, hurt; // hit, hurt : retours visuels
    int dash, dash_cool, grenade_cool;
    V3 dash_dir;
} Game;
extern Game g;

// Commandes du joueur pour une image
typedef struct {
    int yaw, pitch;
    int fwd, side; // -1, 0, 1
    bool fire, jump, dash, grenade;
} Input;

void Game_Start(int level, bool human);
void Game_Update(const Input *in);

#endif
