#include <math.h>
#include "engine_d3d11.h"
#include <time.h>
#include <stdlib.h>
#include <stdio.h>
#include<string.h>

#define CELL 0.04f
#define NX 125
#define NY 100
#define NZ 125
#define NCELLS (NX * NY * NZ)
#define MAX_BALLS 100000

static int head[NCELLS];
static int next[MAX_BALLS];

const float GRAVITY = 9.81f;
typedef struct { 
    MEVec3 pos, vel,accel; 
    float radius; 
    MEColor color; 
    float bounciness;
} Body;
static Body balls[MAX_BALLS];




static int cell_coord(float pos, float low, int count) {
    int c = (int)((pos - low) / CELL);   // how many cells from the edge
    if (c < 0) c = 0;
    if (c >= count) c = count - 1;
    return c;
}

static void axis_bounce(float *p, float *v, float lo, float hi) {
    if (*p < lo) { 
        *p = lo; 
        *v =  fabsf(*v); 
    }
    if (*p > hi) { 
        *p = hi; 
        *v = -fabsf(*v); 
    }
}

void colisionCheck(Body *A,Body *B){
    MEVec3 displacement = meSub3(B->pos, A->pos);
    float dist_sq = meDot3(displacement, displacement);   // x² + y² + z²
    float min_distance = A->radius + B->radius;

    if (dist_sq < min_distance * min_distance && dist_sq > 0.0f) {
        float distance = sqrtf(dist_sq); 
        // Unit vector from A towards B
        MEVec3 normal = meScale3(displacement, 1.0f / distance);
        // Separate the spheres to remove positional overlap
        float overlap = min_distance - distance;
        MEVec3 correction = meScale3(normal, overlap * 0.5f);
        A->pos = meSub3(A->pos, correction);
        B->pos = meAdd3(B->pos, correction);
        // Relative velocity and its component along the normal
        MEVec3 relative_velocity = meSub3(B->vel, A->vel);
        float vn = meDot3(relative_velocity, normal);
        // Only respond if the spheres are approaching
        if (vn < 0.0f) {
            float e = fminf(A->bounciness, B->bounciness);
            MEVec3 impulse = meScale3(normal, (1.0f + e) * 0.5f * vn);
            A->vel = meAdd3(A->vel, impulse);
            B->vel = meSub3(B->vel, impulse);
        }
    }
}

float t = 0.0f;  
long total = 0;
int count = 0;
int main(void) {
    MEWindow *w = meInitWindow(1000, 700, "Math Engine");
    if (!w) return 1;
    srand((unsigned)time(NULL));   // Initialization, should only be called once.
    rand();

    for (int i = 0; i < MAX_BALLS; i++){
       balls[i] = (Body){
            .pos   = { meRandom_f(-2.0f, 2.0f), meRandom_f(0.2f, 3.8f), meRandom_f(-2.0f, 2.0f) },
            .vel   = { meRandom_f(-1.0f, 1.0f), meRandom_f(-1.0f, 1.0f), meRandom_f(-1.0f, 1.0f) },
            .accel = { 0.0f,-GRAVITY, 0.0f },
            .radius = 0.01f,
            .bounciness = meRandom_f(0.8f, 1.0f),
            .color = { meRandom_f(0.1f, 1.0f), meRandom_f(0.7f, 1.0f), meRandom_f(0.3f, 1.0f) }
        };
    }
    static Body sorted[MAX_BALLS];
    int frame = 0;
    long move_ms = 0, grid_ms = 0, hit_ms = 0;
    int frames = 0;
    float angle = 0.8f;
    float height = 5.0f; 
    float dist = 9.0f;
    printf("Renderer: %s\n", meGetGPUName(w));
    bool paused = false;
    while (!meWindowShouldClose(w)) {
        meBeginDrawing(w);
        meClearBackground(w, BLACK);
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
        clock_t ta = clock();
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
        }
        clock_t tb = clock();
        if (++frame % 30 == 0) {
            int n = 0;
            for (int c = 0; c < NCELLS; c++)                  // walk the cells in order
                for (int i = head[c]; i != -1; i = next[i])
                    sorted[n++] = balls[i];
            memcpy(balls, sorted, sizeof balls);              // copy back
        }
        // 1. put every ball into its cell
        for (int c = 0; c < NCELLS; c++) head[c] = -1;
        for (int i = 0; i < MAX_BALLS; i++) {
            int cx = cell_coord(balls[i].pos.x, -2.5f, NX);
            int cy = cell_coord(balls[i].pos.y,  0.0f, NY);
            int cz = cell_coord(balls[i].pos.z, -2.5f, NZ);
            int c = cx + NX * (cy + NY * cz);
            next[i] = head[c];
            head[c] = i;
        }
        clock_t tc = clock();
        // 2. check each ball against its neighbours
        for (int i = 0; i < MAX_BALLS; i++) {
            int cx = cell_coord(balls[i].pos.x, -2.5f, NX);
            int cy = cell_coord(balls[i].pos.y,  0.0f, NY);
            int cz = cell_coord(balls[i].pos.z, -2.5f, NZ);
            // how far across its cell is the ball? below 0.5 means the lower half
            float fx = (balls[i].pos.x + 2.5f) / CELL - cx;
            float fy =  balls[i].pos.y         / CELL - cy;
            float fz = (balls[i].pos.z + 2.5f) / CELL - cz;

            int x0 = (fx < 0.5f) ? cx - 1 : cx;
            int y0 = (fy < 0.5f) ? cy - 1 : cy;
            int z0 = (fz < 0.5f) ? cz - 1 : cz;
            for (int x = x0; x <= x0 + 1; x++)
            for (int y = y0; y <= y0 + 1; y++)
            for (int z = z0; z <= z0 + 1; z++) {
                if (x < 0 || x >= NX || y < 0 || y >= NY || z < 0 || z >= NZ)
                    continue;
                for (int j = head[x + NX * (y + NY * z)]; j != -1; j = next[j]) {
                    if (j > i)
                        colisionCheck(&balls[i], &balls[j]);
                }
            }
        }
    // 3. draw, on its own
    clock_t td = clock();
    static MECubeInstance cubes[MAX_BALLS];
    for (int i = 0; i < MAX_BALLS; i++)
        cubes[i] = (MECubeInstance){ balls[i].pos, balls[i].radius * 2.0f, balls[i].color };
    meDrawCubes(w, cubes, MAX_BALLS);
    //clock_t t2 = clock();
    move_ms += (long)(tb - ta);
    grid_ms += (long)(tc - tb);
    hit_ms  += (long)(td - tc);

    if (++frames == 300) {
        printf("move %.1f  grid %.1f  collide %.1f ms\n",
            move_ms / 300.0, grid_ms / 300.0, hit_ms / 300.0);
        move_ms = grid_ms = hit_ms = 0;
        frames = 0;
    }
    meEndMode3D(w);
    meEndDrawing(w);
    }
    meCloseWindow(w);
    return 0;
}
