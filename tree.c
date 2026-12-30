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

int main(void)
{
    MEWindow *w = meInitWindow(1280, 720, "Space Colonization");
    if (!w) return 1;
    float yaw = 0.8f, pitch = 0.3f, dist = 20.0f;
    scatterPoints((MEVec3){ 0, 7, 0 }, 4.0f);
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
        meDrawCube(w, (MEVec3){ 0, 0.1f, 0 }, (MEVec3){ 0.2f, 0.2f, 0.2f }, BROWN);  /* root */
        for (int i = 0; i < MAX_POINTS; i++)
            if (points[i].alive)
                meDrawCube(w, points[i].pos, (MEVec3){ 0.05f, 0.05f, 0.05f }, GREEN);
        meEndMode3D(w);

        meEndDrawing(w);
    }

    meCloseWindow(w);
    return 0;
}