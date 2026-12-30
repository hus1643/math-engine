#include <math.h>
#include "engine_d3d11.h"

#define BLADES 5000
#define GRAVITY 1.62f
typedef struct {
    MEVec3 root;    // where it grows
    float tall;     // its height
    float facing;   // which way the flat side points
} Blade;
MEColor fog(MEColor c, float x, float z, MEVec3 ball) {
    float dx = x - ball.x, dz = z - ball.z;
    float t = (sqrtf(dx * dx + dz * dz) - 1.2f) / 0.8f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    MEColor out = { c.r + (0.05f - c.r) * t,
                    c.g + (0.05f - c.g) * t,
                    c.b + (0.08f - c.b) * t };
    return out;
}
void drawBlade(MEWindow *w, MEVec3 root, float tall, float facing,
               float leanX, float leanZ, MEVec3 ball) {
    int pieces = 4;
    float sx = cosf(facing), sz = sinf(facing);   // sideways direction

    MEVec3 below = root;
    float belowHalf = 0.02f;                      // half the width at the root
    MEColor belowCol = fog((MEColor){ 0.05f, 0.3f, 0.05f }, root.x, root.z, ball); 

    for (int i = 1; i <= pieces; i++) {
        float h = (float)i / pieces;
        MEVec3 above = { root.x + leanX * h * h, root.y + h * tall, root.z + leanZ * h * h };
        float aboveHalf = 0.02f * (1.0f - h);     // narrows to a point
        MEColor aboveCol = fog((MEColor){ 0.05f + 0.45f * h, 0.3f + 0.6f * h, 0.05f + 0.15f * h }, root.x, root.z, ball);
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
void groundVertex(MEWindow *w, float x, float z, MEVec3 ball) {
    float y = ground(x, z);
    MEColor col = { 0.1f, 0.2f + 0.5f * y, 0.05f };
    meVertex(w, (MEVec3){ x, y, z }, fog(col, x, z, ball));
}

void drawTerrain(MEWindow *w, MEVec3 ball) {
    float s = 0.1f;
    float startX = floorf(ball.x / s) * s - 2.0f;
    float startZ = floorf(ball.z / s) * s - 2.0f;
    for (int i = 0; i < 40; i++) {
        for (int j = 0; j < 40; j++) {
            float x = startX + i * s, z = startZ + j * s;
            groundVertex(w, x, z, ball);
            groundVertex(w, x + s, z, ball);
            groundVertex(w, x + s, z + s, ball);
            groundVertex(w, x, z, ball);
            groundVertex(w, x + s, z + s, ball);
            groundVertex(w, x, z + s, ball);
        }
    }
}

int main(void) {
    MEWindow *w = meInitWindow(1000, 700, "Grass");
    if (!w) return 1;
    Blade blades[BLADES];
    for (int i = 0; i < BLADES; i++) {
        blades[i].root = (MEVec3){ meRandom_f(-2.0f, 2.0f), 0.0f, meRandom_f(-2.0f, 2.0f) };
        blades[i].tall = meRandom_f(0.2f, 0.5f);
        blades[i].facing = meRandom_f(0.0f, 3.14f);
        blades[i].root.y = ground(blades[i].root.x, blades[i].root.z);
    }
    float camAngle = 0.0f;    // camera: which side we look from
    float time_s = 0.0f;   // our clock
    MEVec3 ball = { 0.0f, 0.2f, 0.0f };
    float velX = 0.0f, velZ = 0.0f;
    float velY = 0.0f;
    while (!meWindowShouldClose(w)) {
        meBeginDrawing(w);
        meClearBackground(w, (MEColor){ 0.05f, 0.05f, 0.08f });

        time_s += meGetFrameTime(w);

        // drag with the mouse to look around
        if (meIsMouseDown(w))
            camAngle -= meGetMouseDelta(w).x * 0.005f;

        MECamera cam = {
            { ball.x + 3.0f * sinf(camAngle), ball.y + 1.6f, ball.z + 3.0f * cosf(camAngle) }, // retaltice to the ball
            { ball.x, ball.y, ball.z },                         // follows the ball
            { 0.0f, 1.0f, 0.0f },                              // which way is up
            60.0f                                              // how wide we see
        };

        meBeginMode3D(w, cam);
        //meDrawGrid(w, 4, 0.5f, (MEColor){ 0.25f, 0.25f, 0.25f });
        drawTerrain(w, ball);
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
        
        // gravity and jumping
        float floorY = ground(ball.x, ball.z) + 0.2f;
        velY -= GRAVITY * dt;
        ball.y += velY * dt;
        if (ball.y <= floorY) {
            ball.y = floorY;
            velY = 0.0f;
        }
        if (ball.y <= floorY + 0.05f && meIsKeyDown(w, ME_KEY_SPACE))
            velY = 2.0f;

        meDrawSphere(w, ball, 0.2f, (MEColor){ 0.9f, 0.5f, 0.2f });
        float reach = 0.4f;                       // how near counts as close

        for (int i = 0; i < BLADES; i++) {
            // recycle grass
            MEVec3 *r = &blades[i].root;
            if (r->x - ball.x >  2.0f) r->x -= 4.0f;
            if (r->x - ball.x < -2.0f) r->x += 4.0f;
            if (r->z - ball.z >  2.0f) r->z -= 4.0f;
            if (r->z - ball.z < -2.0f) r->z += 4.0f;
            r->y = ground(r->x, r->z);
            float leanX = sinf(time_s * 2.0f - blades[i].root.x * 2.0f) * 0.12f;
            float leanZ = 0.0f;

            float dx = blades[i].root.x - ball.x; // arrow from ball to blade
            float dz = blades[i].root.z - ball.z;
            float d = sqrtf(dx * dx + dz * dz);   // its length

            float ballBottom = ball.y - 0.2f;
            float bladeTop = r->y + blades[i].tall;

            if (d < reach && d > 0.0f && ballBottom < bladeTop) {
                float push = (reach - d) / reach; // 1 = right on top, 0 = at the edge
                leanX += dx / d * push * 0.4f;
                leanZ += dz / d * push * 0.4f;
            }

            drawBlade(w, blades[i].root, blades[i].tall, blades[i].facing, leanX, leanZ, ball);
        }

        meEndMode3D(w);
        meEndDrawing(w);
    }
    meCloseWindow(w);
    return 0;
}