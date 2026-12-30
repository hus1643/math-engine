#include <math.h>
#include "engine_d3d11.h"
#include <time.h>
/*
ref: Modeling Trees with a Space Colonization Algorithm
Adam Runions, Brendan Lane, and Przemyslaw Prusinkiewicz
Department of Computer Science, University of Calgary, Canada
*/
#define MAX_POINTS 1000

typedef struct { MEVec3 pos; int alive; } Attractor;
static Attractor points[MAX_POINTS];
#define MAX_NODES 10000
#define SEGMENT_LEN 0.25f   /* D: length of each new branch segment */
#define INFLUENCE_D 2.5f    /* d_i: how far a node can "see" an attractor */
#define KILL_D      0.6f    /* d_k: how close before an attractor is consumed */

typedef struct {
    MEVec3 pos;
    int parent;
    MEVec3 dir;
    int count;
} Node;

static Node nodes[MAX_NODES];
static int nodeCount = 0;

static void scatterPoints(MEVec3 centre, float radius)
{
    for (int i = 0; i < MAX_POINTS; i++) {
        MEVec3 p;
        // make sure each attatction point is isndie the three shape
        do{
            p.x = meRandom_f(-radius,radius);
            p.y = meRandom_f(-radius,radius);
            p.z = meRandom_f(-radius,radius);
        }while(meMag3(p) > radius);

        points[i].pos = meAdd3(centre, p);
        points[i].alive = 1;
    }
}
static bool growStep(void)
{
    int oldCount = nodeCount;

    /* 1. Reset pull directions for all existing nodes */
    for (int i = 0; i < oldCount; i++) {
        nodes[i].dir = (MEVec3){ 0, 0, 0 };
        nodes[i].count = 0;
    }

    /* 2. Match each alive attractor to its closest node */
    for (int i = 0; i < MAX_POINTS; i++) {
        if (!points[i].alive) continue;

        int closest = -1;
        float closestDist = INFLUENCE_D;

        for (int j = 0; j < oldCount; j++) {
            float d = meDist3(nodes[j].pos, points[i].pos);
            if (d < KILL_D) {
                points[i].alive = 0;   /* reached! consume it */
                closest = -1;
                break;
            }
            if (d < closestDist) {
                closestDist = d;
                closest = j;
            }
        }

        if (closest != -1) {
            MEVec3 pull = meNorm3(meSub3(points[i].pos, nodes[closest].pos));
            nodes[closest].dir = meAdd3(nodes[closest].dir, pull);
            nodes[closest].count++;
        }
    }

    /* 3. Spawn new child nodes */
    bool grew = false;
    for (int i = 0; i < oldCount; i++) {
        if (nodes[i].count > 0 && nodeCount < MAX_NODES) {
            MEVec3 avgDir = meNorm3(nodes[i].dir);
            MEVec3 nextPos = meAdd3(nodes[i].pos, meScale3(avgDir, SEGMENT_LEN));
            nodes[nodeCount++] = (Node){ nextPos, i, { 0, 0, 0 }, 0 };
            grew = true;
        }
    }
    return grew;
}
static void growTrunk(void)
{
    /* start with the root node */
    nodes[nodeCount++] = (Node){ { 0, 0, 0 }, -1, { 0, 0, 0 }, 0 };

    while (nodeCount < MAX_NODES) {
        Node *tip = &nodes[nodeCount - 1];
        bool found = false;

        for (int i = 0; i < MAX_POINTS; i++) {
            if (points[i].alive && meDist3(tip->pos, points[i].pos) < INFLUENCE_D) {
                found = true;
                break;
            }
        }
        if (found) break;
        int parentIdx = nodeCount - 1;
        MEVec3 nextPos = meAdd3(tip->pos, (MEVec3){ 0, SEGMENT_LEN, 0 });
        nodes[nodeCount++] = (Node){ nextPos, parentIdx, { 0, 0, 0 }, 0 };
    }
}
int main(void)
{
    MEWindow *w = meInitWindow(1280, 720, "Space Colonization");
    if (!w) return 1;
    float yaw = 0.8f, pitch = 0.3f, dist = 20.0f;
    scatterPoints((MEVec3){ 0, 7, 0 }, 4.0f);
    growTrunk();

    while (!meWindowShouldClose(w)) {
        if (meIsMouseDown(w)) {
            MEVec2 d = meGetMouseDelta(w);
            yaw   += d.x * 0.005f;
            pitch += d.y * 0.005f;
        }
        if (pitch >  1.5f) pitch =  1.5f;   /* don't flip over the top */
        if (pitch < -1.5f) pitch = -1.5f;

        dist -= meGetMouseWheel(w);
        if (dist < 3.0f) dist = 3.0f;

        MEVec3 target = { 0, 5, 0 };
        MEVec3 offset = {
            dist * cosf(pitch) * sinf(yaw),
            dist * sinf(pitch),
            dist * cosf(pitch) * cosf(yaw)
        };
        MECamera cam = { meAdd3(target, offset), target, { 0, 1, 0 }, 45.0f };
        static float timer = 0.0f;
        timer += meGetFrameTime(w);
        if (timer > 0.05f) {   /* grow one step every 50ms */
            growStep();
            timer = 0.0f;
        }
        meBeginDrawing(w);
        meClearBackground(w, (MEColor){ 0.08f, 0.09f, 0.12f });

        meBeginMode3D(w, cam);
        meDrawGrid(w, 10, 1.0f, DARKGRAY);
        meDrawCube(w, (MEVec3){ 0, 0.1f, 0 }, (MEVec3){ 0.2f, 0.2f, 0.2f }, BROWN);  /* root */
        for (int i = 0; i < MAX_POINTS; i++){
            if (points[i].alive)
                meDrawCube(w, points[i].pos, (MEVec3){ 0.05f, 0.05f, 0.05f }, GREEN);
        }
        for (int i = 1; i < nodeCount; i++) {
            
            meDrawLine3D(w, nodes[nodes[i].parent].pos, nodes[i].pos, BROWN);
        }
        meEndMode3D(w);

        meEndDrawing(w);
    }

    meCloseWindow(w);
    return 0;
}