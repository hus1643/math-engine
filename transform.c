#include <math.h>
#include "transform.h"

#define STACK_MAX 32
static Frame frame = { {1,0,0}, {0,1,0}, {0,0,1}, {0,0,0} };
static Frame stack[STACK_MAX];
static int   depth = 0;

void push(void) { if (depth < STACK_MAX) stack[depth++] = frame; }
void pop(void)  { if (depth > 0) frame = stack[--depth]; }

/* Turn a local point into a world point. */
MEVec3 apply(MEVec3 p)
{
    MEVec3 r = frame.origin;
    r = meAdd3(r, meScale3(frame.x, p.x));
    r = meAdd3(r, meScale3(frame.y, p.y));
    r = meAdd3(r, meScale3(frame.z, p.z));
    return r;
}

void translate(float x, float y, float z)
{
    MEVec3 t = { x, y, z };
    frame.origin = apply(t);
}

void scale(float x, float y, float z)
{
    frame.x = meScale3(frame.x, x);
    frame.y = meScale3(frame.y, y);
    frame.z = meScale3(frame.z, z);
}

/* Turn axis a towards axis b. */
static void turn(MEVec3 *a, MEVec3 *b, float angle)
{
    float c = cosf(angle), s = sinf(angle);
    MEVec3 old_a = *a, old_b = *b;
    *a = meAdd3(meScale3(old_a, c), meScale3(old_b, s));
    *b = meSub3(meScale3(old_b, c), meScale3(old_a, s));
}

void rotateX(float a) { turn(&frame.y, &frame.z, a); }
void rotateY(float a) { turn(&frame.z, &frame.x, a); }
void rotateZ(float a) { turn(&frame.x, &frame.y, a); }

/* A wireframe sphere that obeys the current transform. */
void sphere(MEWindow *w, float radius, MEColor col)
{
    const int rings = 16, sides = 24;
    for (int i = 0; i < rings; i++) {
        for (int j = 0; j < sides; j++) {
            MEVec3 p[3];
            int di[3] = { 0, 1, 0 }, dj[3] = { 0, 0, 1 };
            for (int k = 0; k < 3; k++) {
                float lat = 3.14159265f * (i + di[k]) / rings;
                float lon = 6.28318531f * (j + dj[k]) / sides;
                MEVec3 local = { radius * sinf(lat) * cosf(lon),
                                 radius * cosf(lat),
                                 radius * sinf(lat) * sinf(lon) };
                p[k] = apply(local);
            }
            meDrawLine3D(w, p[0], p[1], col);
            meDrawLine3D(w, p[0], p[2], col);
        }
    }
}

/* One triangle in local coordinates, shaded by a fixed light. */
static void face(MEWindow *w, MEVec3 a, MEVec3 b, MEVec3 c, MEColor col)
{
    MEVec3 p = apply(a), q = apply(b), r = apply(c);
    MEVec3 n = meNorm3(meCross3(meSub3(q, p), meSub3(r, p)));
    MEVec3 light = { 0.37f, 0.74f, 0.56f };
    float k = 0.35f + 0.65f * fabsf(meDot3(n, light));
    MEColor shade = { col.r * k, col.g * k, col.b * k };
    meDrawTriangle3D(w, p, q, r, shade);
}

static void quad(MEWindow *w, MEVec3 a, MEVec3 b, MEVec3 c, MEVec3 d, MEColor col)
{
    face(w, a, b, c, col);
    face(w, a, c, d, col);
}

static MEVec3 on_sphere(float radius, float lat, float lon)
{
    MEVec3 p = { radius * sinf(lat) * cosf(lon),
                 radius * cosf(lat),
                 radius * sinf(lat) * sinf(lon) };
    return p;
}

void solidSphere(MEWindow *w, float radius, MEColor col)
{
    const int rings = 16, sides = 24;
    for (int i = 0; i < rings; i++) {
        float a0 = 3.14159265f * i / rings, a1 = 3.14159265f * (i + 1) / rings;
        for (int j = 0; j < sides; j++) {
            float b0 = 6.28318531f * j / sides, b1 = 6.28318531f * (j + 1) / sides;
            quad(w, on_sphere(radius, a0, b0), on_sphere(radius, a0, b1),
                    on_sphere(radius, a1, b1), on_sphere(radius, a1, b0), col);
        }
    }
}

void box(MEWindow *w, float width, float height, float depth_, MEColor col)
{
    MEVec3 v[8];
    for (int i = 0; i < 8; i++) {
        v[i].x = (i & 1) ? width / 2 : -width / 2;
        v[i].y = (i & 2) ? height / 2 : -height / 2;
        v[i].z = (i & 4) ? depth_ / 2 : -depth_ / 2;
    }
    static const int f[6][4] = { {4,5,7,6}, {1,0,2,3}, {5,1,3,7},
                                 {0,4,6,2}, {6,7,3,2}, {0,1,5,4} };
    for (int i = 0; i < 6; i++)
        quad(w, v[f[i][0]], v[f[i][1]], v[f[i][2]], v[f[i][3]], col);
}

void plane(MEWindow *w, float width, float height, MEColor col)
{
    float x = width / 2, y = height / 2;
    MEVec3 a = { -x, -y, 0 }, b = { x, -y, 0 }, c = { x, y, 0 }, d = { -x, y, 0 };
    quad(w, a, b, c, d, col);
}

float map(float v, float a, float b, float c, float d)
{
    return c + (v - a) / (b - a) * (d - c);
}

float constrain(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
float lerp(float a, float b, float t) { return a + (b - a) * t; }

/* A fixed random value from 0 to 1 for each grid point. */
static float grid_value(int x, int y)
{
    unsigned int n = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0f;
}

/* Value noise: blend the four grid values around the point. */
float noise(float x, float y)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    float top    = lerp(grid_value(ix, iy),     grid_value(ix + 1, iy),     sx);
    float bottom = lerp(grid_value(ix, iy + 1), grid_value(ix + 1, iy + 1), sx);
    return lerp(top, bottom, sy);
}

static double seconds = 0;
static int    frames = 0;

void tick(MEWindow *w)
{
    seconds += meGetFrameTime(w);
    frames++;
}

float millis(void) { return (float)(seconds * 1000.0); }
int frameCount(void) { return frames; }

void orbitControl(MEWindow *w, MECamera *cam)
{
    /* where the camera is, seen from its target */
    MEVec3 d = meSub3(cam->position, cam->target);
    float dist = meMag3(d);
    if (dist < 0.0001f) return;
    float yaw   = atan2f(d.x, d.z);
    float pitch = asinf(constrain(d.y / dist, -1, 1));

    if (meIsMouseDown(w)) {
        MEVec2 m = meGetMouseDelta(w);
        yaw   -= m.x * 0.005f;
        pitch += m.y * 0.005f;
    }
    pitch = constrain(pitch, -1.5f, 1.5f);      /* stop before flipping over */
    dist  = constrain(dist * powf(0.9f, meGetMouseWheel(w)), 1.0f, 100.0f);

    MEVec3 offset = { dist * cosf(pitch) * sinf(yaw),
                      dist * sinf(pitch),
                      dist * cosf(pitch) * cosf(yaw) };
    cam->position = meAdd3(cam->target, offset);
}