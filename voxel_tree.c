#include "engine_d3d11.h"
#include <math.h>
#include <time.h>
#define MAX_TREE_CUBES 100000
static MECubeInstance treeCubes[MAX_TREE_CUBES];
static int treeCubeCount = 0;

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
    float radius;
} Node;

static Node nodes[MAX_NODES];
static int nodeCount = 0;

static void pushCube(MEVec3 pos, float size, MEColor col)
{
    if (treeCubeCount < MAX_TREE_CUBES) {
        treeCubes[treeCubeCount++] = (MECubeInstance){ pos, size, col };
    }
}

static void buildVoxelTree(void)
{
    treeCubeCount = 0;

    /* 1. Mark which nodes have children so we know the tips */
    static bool hasChild[MAX_NODES];
    for (int i = 0; i < nodeCount; i++) hasChild[i] = false;
    for (int i = 1; i < nodeCount; i++) {
        if (nodes[i].parent >= 0)
            hasChild[nodes[i].parent] = true;
    }

    /* 2. Voxelize trunk and branches along each segment */
    for (int i = 1; i < nodeCount && treeCubeCount < MAX_TREE_CUBES; i++) {
        int p = nodes[i].parent;
        MEVec3 a = nodes[p].pos;
        MEVec3 b = nodes[i].pos;
        float rA = nodes[p].radius;
        float rB = nodes[i].radius;

        MEVec3 seg = meSub3(b, a);
        float len = meMag3(seg);
        if (len < 1e-5f) continue;

        /* step tightly enough that cubes overlap into a solid branch */
        float voxelSize = 0.09f;
        int steps = (int)ceilf(len / (voxelSize * 0.5f));
        if (steps < 1) steps = 1;

        for (int s = 0; s <= steps; s++) {
            float t = (float)s / (float)steps;
            MEVec3 center = meAdd3(a, meScale3(seg, t));
            float r = rA + (rB - rA) * t;

            /* tiny twigs get 1 cube; thicker trunk gets a jittered ring */
            int ringCount = (int)(r / 0.04f);
            if (ringCount < 1) ringCount = 1;
            if (ringCount > 12) ringCount = 12;

            for (int k = 0; k < ringCount; k++) {
                MEVec3 jitter = (ringCount == 1) ? (MEVec3){ 0, 0, 0 } : (MEVec3){
                    meRandom_f(-r, r),
                    meRandom_f(-0.04f, 0.04f),
                    meRandom_f(-r, r)
                };
                float shade = meRandom_f(0.8f, 1.15f);
                MEColor bark = { 0.42f * shade, 0.26f * shade, 0.14f * shade };
                pushCube(meAdd3(center, jitter), voxelSize, bark);
            }
        }
    }

    /* 3. Fill the remaining budget with leaf cubes around the tips */
    int tipCount = 0;
    for (int i = 0; i < nodeCount; i++)
        if (!hasChild[i]) tipCount++;

    if (tipCount > 0) {
        int remaining = MAX_TREE_CUBES - treeCubeCount;
        int leavesPerTip = remaining / tipCount;
        if (leavesPerTip < 1) leavesPerTip = 1;

        for (int i = 0; i < nodeCount && treeCubeCount < MAX_TREE_CUBES; i++) {
            if (hasChild[i]) continue;

            for (int k = 0; k < leavesPerTip && treeCubeCount < MAX_TREE_CUBES; k++) {
                /* spherical cluster around each tip */
                MEVec3 off;
                do {
                    off = (MEVec3){
                        meRandom_f(-0.6f, 0.6f),
                        meRandom_f(-0.45f, 0.55f),
                        meRandom_f(-0.6f, 0.6f)
                    };
                } while (meMag3(off) > 0.6f);

                /* slightly warmer/brighter cubes near the top of the cluster */
                float top = (off.y + 0.45f);
                MEColor leaf = {
                    meRandom_f(0.12f, 0.28f) + 0.12f * top,
                    meRandom_f(0.45f, 0.78f) + 0.15f * top,
                    meRandom_f(0.08f, 0.20f)
                };
                pushCube(meAdd3(nodes[i].pos, off), meRandom_f(0.045f, 0.085f), leaf);
            }
        }
    }
}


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
            nodes[nodeCount++] = (Node){ nextPos, i, { 0, 0, 0 }, 0, 0.0f };
            grew = true;
        }
    }
    return grew;
}
static void computeRadii(void)
{
    /* reset everyone to a minimum twig cross-section */
    for (int i = 0; i < nodeCount; i++) {
        nodes[i].radius = 0.015f;
    }

    /* walk backwards from tips to root */
    for (int i = nodeCount - 1; i > 0; i--) {
        int p = nodes[i].parent;
        if (p >= 0) {
            float r = nodes[i].radius;
            float pr = nodes[p].radius;
            /* pipe model: parent cross-sectional area = sum of children */
            nodes[p].radius = sqrtf(pr * pr + r * r);
        }
    }

    /* optional: clamp trunk if it gets too chonky */
    for (int i = 0; i < nodeCount; i++) {
        if (nodes[i].radius > 0.35f) nodes[i].radius = 0.35f;
    }
}
static void growTrunk(void)
{
    /* start with the root node */
    nodes[nodeCount++] = (Node){ { 0, 0, 0 }, -1, { 0, 0, 0 }, 0, 0.0f };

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
        nodes[nodeCount++] = (Node){ nextPos, parentIdx, { 0, 0, 0 }, 0, 0.0f };
    }
}

int main(void)
{
    MEWindow *w = meInitWindow(1280, 720, "Voxel Space Colonization");
    if (!w) return 1;

    float yaw = 0.8f, pitch = 0.3f, dist = 20.0f;

    /* Grow the whole tree once up front and bake all 100k cubes */
    scatterPoints((MEVec3){ 0, 7, 0 }, 4.0f);
    growTrunk();
    while (growStep()) { /* colonize the whole sphere */ }
    computeRadii();
    buildVoxelTree();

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

        meBeginDrawing(w);
        meClearBackground(w, (MEColor){ 0.08f, 0.09f, 0.12f });

        meBeginMode3D(w, cam);
        meDrawGrid(w, 10, 1.0f, DARKGRAY);
        meDrawCubes(w, treeCubes, treeCubeCount); // draw all the cubes
        meEndMode3D(w);

        meEndDrawing(w);
    }

    meCloseWindow(w);
    return 0;
}