#include <math.h>
#include "engine_d3d11.h"

#define BLADES 5000

typedef struct {
    MEVec3 root;    // where it grows
    float tall;     // its height
} Blade;

void drawBlade(MEWindow *w, MEVec3 root, float tall, float lean) {
    int pieces = 4;

    MEVec3 below = root;

    for (int i = 1; i <= pieces; i++) {
        float h = (float)i / pieces;
        MEVec3 above = { root.x + lean * h * h, h * tall, root.z };

        meDrawLine3D(w, below, above, (MEColor){ 0.2f, 0.8f, 0.2f });
        below = above;
    }
}

int main(void) {
    MEWindow *w = meInitWindow(1000, 700, "Grass");
    if (!w) return 1;
    Blade blades[BLADES];
    for (int i = 0; i < BLADES; i++) {
        blades[i].root = (MEVec3){ meRandom_f(-1.5f, 1.5f), 0.0f, meRandom_f(-1.5f, 1.5f) };
        blades[i].tall = meRandom_f(0.2f, 0.5f);
    }
    float camAngle = 0.0f;    // camera: which side we look from
    float time_s = 0.0f;   // our clock

    while (!meWindowShouldClose(w)) {
        meBeginDrawing(w);
        meClearBackground(w, (MEColor){ 0.05f, 0.05f, 0.08f });

        time_s += meGetFrameTime(w);

        // drag with the mouse to look around
        if (meIsMouseDown(w))
            camAngle -= meGetMouseDelta(w).x * 0.005f;

        MECamera cam = {
            { 3.0f * sinf(camAngle), 1.5f, 3.0f * cosf(camAngle) },  // where we are
            { 0.0f, 0.5f, 0.0f },                              // what we look at
            { 0.0f, 1.0f, 0.0f },                              // which way is up
            60.0f                                              // how wide we see
        };

        meBeginMode3D(w, cam);
        meDrawGrid(w, 4, 0.5f, (MEColor){ 0.25f, 0.25f, 0.25f });

        // blades of grass
        for (int i = 0; i < BLADES; i++) {
            float delay = blades[i].root.x * 2.0f;          // further along = later
            float lean = sinf(time_s * 2.0f - delay) * 0.12f;

            drawBlade(w, blades[i].root, blades[i].tall, lean);
        }

        meEndMode3D(w);
        meEndDrawing(w);
    }
    meCloseWindow(w);
    return 0;
}