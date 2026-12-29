#include <math.h>
#include "engine_d3d11.h"


void drawBlade(MEWindow *w, MEVec3 root, float lean) {
    int pieces = 4;
    float tall = 0.4f;                  // height of a blade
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
        float lean = sinf(time_s * 2.0f) * 0.12f;

        for (int i = 0; i < 20; i++) {          // 20 along x
            for (int j = 0; j < 20; j++) {      // 20 along z
                MEVec3 root = { -1.425f + i * 0.15f, 0.0f, -1.425f + j * 0.15f };
                drawBlade(w, root, lean);
            }
        }

        meEndMode3D(w);
        meEndDrawing(w);
    }
    meCloseWindow(w);
    return 0;
}