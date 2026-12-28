#include <math.h>
#include "engine_d3d11.h"
#include <time.h>
#include <stdlib.h>
#include <stdio.h>
#define RED ((MEColor){ 1, 0, 0 })
#define GREEN ((MEColor){ 0, 1, 0 })
#define BLUE ((MEColor){ 0, 0, 1 })
#define WHITE ((MEColor){ 1, 1, 1 })
const float GRAVITY = 9.81f;
typedef struct { 
    MEVec3 pos, vel,accel; 
    float radius; 
    MEColor color; 
    float bounciness;
} Body;

static void axis_bounce(float *p, float *v, float lo, float hi) {
    if (*p < lo) { 
        *p = lo; *v =  fabsf(*v); 
    }
    if (*p > hi) { 
        *p = hi; *v = -fabsf(*v); 
    }
}
float t = 0.0f;  
int main(void) {
    MEWindow *w = meInitWindow(1000, 700, "Math Engine");
    if (!w) return 1;
    srand((unsigned)time(NULL));   // Initialization, should only be called once.
    rand();
    int MAX_BALLS= 2;
    Body balls[MAX_BALLS];
    for (int i = 0; i < MAX_BALLS; i++){
        balls[i] = (Body){
            .pos = { meRandom_f(-2.5f, 2.5f), 2.5f, 0.0f },
            .vel = { 0.0f, 0.0f, 0.0f },
            .accel = { 0.0f, -GRAVITY, 0.0f },
            .radius = 0.3f,
            .bounciness = (i == 0) ? 0.9f : 0.5f,
            .color = { meRandom_f(0.3f, 0.9f), meRandom_f(0.3f, 0.9f), meRandom_f(0.3f, 0.9f) } 
        };
    }
    float angle = 0.8f, height = 5.0f, dist = 9.0f;
    printf("Renderer: %s\n", meGetGPUName(w));
    bool paused = false;
    while (!meWindowShouldClose(w)) {
        meBeginDrawing(w);
        meClearBackground(w, WHITE);
        float dt = fminf(meGetFrameTime(w), 0.05f);
        if (meIsKeyPressed(w, ME_KEY_SPACE)) 
            paused = !paused;
        float step = paused ? 0.0f : dt;
        /* arrow keys orbit the camera */
        if (meIsKeyDown(w, ME_KEY_LEFT))  angle  -= 1.5f * dt;
        if (meIsKeyDown(w, ME_KEY_RIGHT)) angle  += 1.5f * dt;
        if (meIsKeyDown(w, ME_KEY_UP))    height += 4.0f * dt;
        if (meIsKeyDown(w, ME_KEY_DOWN))  height -= 4.0f * dt;
        // mouse
        if (meIsMouseDown(w)) {
            MEVec2 d = meGetMouseDelta(w);
            angle  -= d.x * 0.005f;
            height += d.y * 0.03f;
        }
        dist *= powf(0.9f, meGetMouseWheel(w));    // scroll down to zoom out
        dist = fmaxf(2.0f, fminf(dist, 40.0f));

        MECamera cam = { 
            { dist * sinf(angle), height, dist * cosf(angle) },
            { 0, 0.5f, 0 }, { 0, 1, 0 }, 60.0f 
        };

        meBeginMode3D(w, cam);
        meDrawGrid(w, 20, 0.5f, (MEColor){ 0.25f, 0.25f, 0.25f });
        meDrawCubeWires(w, (MEVec3){ 0, 2, 0 }, (MEVec3){ 5, 4, 5 }, (MEColor){ 0.6f, 0.6f, 0.6f });
        for (int i = 0; i < MAX_BALLS; i++) {
            Body *b = &balls[i];
            b->vel = meAdd3(b->vel, (MEVec3){ b->accel.x * step, b->accel.y * step, b->accel.z * step });
            b->pos = meAdd3(b->pos, (MEVec3){ b->vel.x * step, b->vel.y * step, b->vel.z * step });
            float r = b->radius;
            axis_bounce(&b->pos.x, &b->vel.x, -2.5f + r, 2.5f - r);
            float before = b->vel.y;
            axis_bounce(&b->pos.y, &b->vel.y, r, 4.0f - r);
            if (before < 0.0f && b->vel.y > 0.0f)   // it just hit the floor
                b->vel.y *= b->bounciness; 
            axis_bounce(&b->pos.z, &b->vel.z, -2.5f + r, 2.5f - r);
            meDrawSphere(w, b->pos, r, b->color);
        }
        meEndMode3D(w);
        meEndDrawing(w);
    }
    meCloseWindow(w);
    return 0;
}
