#include <math.h>
#include "engine_d3d11.h"

#define BLADES 5000

typedef struct {
    MEVec3 root;    // where it grows
    float tall;     // its height
    float facing;   // which way the flat side points
} Blade;

void drawBlade(MEWindow *w, MEVec3 root, float tall, float facing,
               float leanX, float leanZ) {
    int pieces = 4;
    float sx = cosf(facing), sz = sinf(facing);   // sideways direction

    MEVec3 below = root;
    float belowHalf = 0.02f;                      // half the width at the root
    MEColor belowCol = { 0.05f, 0.3f, 0.05f };    // dark at the bottom

    for (int i = 1; i <= pieces; i++) {
        float h = (float)i / pieces;
        MEVec3 above = { root.x + leanX * h * h, root.y + h * tall, root.z + leanZ * h * h };
        float aboveHalf = 0.02f * (1.0f - h);     // narrows to a point
        MEColor aboveCol = { 0.05f + 0.45f * h, 0.3f + 0.6f * h, 0.05f + 0.15f * h };

        // the four corners of this piece
        MEVec3 a = { below.x - sx * belowHalf, below.y, below.z - sz * belowHalf };
        MEVec3 b = { below.x + sx * belowHalf, below.y, below.z + sz * belowHalf };
        MEVec3 c = { above.x + sx * aboveHalf, above.y, above.z + sz * aboveHalf };
        MEVec3 d = { above.x - sx * aboveHalf, above.y, above.z - sz * aboveHalf };

        meVertex(w, a, belowCol);  meVertex(w, b, belowCol);  meVertex(w, c, aboveCol);
        meVertex(w, a, belowCol);  meVertex(w, c, aboveCol);  meVertex(w, d, aboveCol);

        below = above;
        belowHalf = aboveHalf;
        belowCol = aboveCol;
    }
}
float ground(float x, float z) {
    return 0.2f * sinf(x * 2.0f) * cosf(z * 2.0f);
}
void drawTerrain(MEWindow *w) {
    int n = 30;
    float s = 3.0f / n;
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            float x = -1.5f + i * s, z = -1.5f + j * s;
            MEVec3 a = { x,     ground(x, z),         z };
            MEVec3 b = { x + s, ground(x + s, z),     z };
            MEVec3 c = { x + s, ground(x + s, z + s), z + s };
            MEVec3 d = { x,     ground(x, z + s),     z + s };
            float g = 0.2f + 0.5f * a.y;   // higher is lighter
            MEColor col = { 0.1f, g, 0.05f };
            meVertex(w, a, col); meVertex(w, b, col); meVertex(w, c, col);
            meVertex(w, a, col); meVertex(w, c, col); meVertex(w, d, col);
        }
    }
}

int main(void) {
    MEWindow *w = meInitWindow(1000, 700, "Grass");
    if (!w) return 1;
    Blade blades[BLADES];
    for (int i = 0; i < BLADES; i++) {
        blades[i].root = (MEVec3){ meRandom_f(-1.5f, 1.5f), 0.0f, meRandom_f(-1.5f, 1.5f) };
        blades[i].tall = meRandom_f(0.2f, 0.5f);
        blades[i].facing = meRandom_f(0.0f, 3.14f);
        blades[i].root.y = ground(blades[i].root.x, blades[i].root.z);
    }
    float camAngle = 0.0f;    // camera: which side we look from
    float time_s = 0.0f;   // our clock
    MEVec3 ball = { 0.0f, 0.2f, 0.0f };
    float velX = 0.0f, velZ = 0.0f;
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
        //meDrawGrid(w, 4, 0.5f, (MEColor){ 0.25f, 0.25f, 0.25f });
        drawTerrain(w);
        // move the ball with W A S D
        float dt = meGetFrameTime(w);

        // 1. keys change velocity
        if (meIsKeyDown(w, 'W')) velZ -= 2.0f * dt;
        if (meIsKeyDown(w, 'S')) velZ += 2.0f * dt;
        if (meIsKeyDown(w, 'A')) velX -= 2.0f * dt;
        if (meIsKeyDown(w, 'D')) velX += 2.0f * dt;

        // 2. slope changes velocity
        float h = 0.01f;
        float slopeX = (ground(ball.x + h, ball.z) - ground(ball.x - h, ball.z)) / (2 * h);
        float slopeZ = (ground(ball.x, ball.z + h) - ground(ball.x, ball.z - h)) / (2 * h);
        // slopeX change velX?
        velX -= slopeX * 3.0f * dt;
        velZ -= slopeZ * 3.0f * dt;
        // 3. friction
        velX -= velX * 1.0f * dt;
        velZ -= velZ * 1.0f * dt;

        // 4. velocity changes position
        ball.x += velX * dt;
        ball.z += velZ * dt;
        ball.y = ground(ball.x, ball.z) + 0.2f;
        meDrawSphere(w, ball, 0.2f, (MEColor){ 0.9f, 0.5f, 0.2f });

        float reach = 0.4f;                       // how near counts as close

        for (int i = 0; i < BLADES; i++) {
            float leanX = sinf(time_s * 2.0f - blades[i].root.x * 2.0f) * 0.12f;
            float leanZ = 0.0f;

            float dx = blades[i].root.x - ball.x; // arrow from ball to blade
            float dz = blades[i].root.z - ball.z;
            float d = sqrtf(dx * dx + dz * dz);   // its length

            if (d < reach && d > 0.0f) {
                float push = (reach - d) / reach; // 1 = right on top, 0 = at the edge
                leanX += dx / d * push * 0.4f;
                leanZ += dz / d * push * 0.4f;
            }

            drawBlade(w, blades[i].root, blades[i].tall, blades[i].facing, leanX, leanZ);
        }

        meEndMode3D(w);
        meEndDrawing(w);
    }
    meCloseWindow(w);
    return 0;
}