#ifndef MATHENGINE_H
#define MATHENGINE_H
/* Math Engine: Direct3D 11 drawing library for Windows.
   Call all me* functions from one thread (normally main).
   The Win32 window runs on its own internal thread. */
#include <stdbool.h>

#define ME_CIRCLE_SEGMENTS 30

typedef struct { float x, y; }    MEVec2;
typedef struct { float x, y, z; } MEVec3;
typedef struct { float r, g, b; } MEColor;
typedef struct MEWindow MEWindow;
typedef struct { MEVec3 position, target, up; float fovy; } MECamera; /* fovy in degrees */

/* Keys are Win32 virtual key codes: 'A'..'Z', '0'..'9', or these */
enum { ME_KEY_ESCAPE = 0x1B, ME_KEY_SPACE = 0x20, ME_KEY_LEFT = 0x25,
       ME_KEY_UP = 0x26, ME_KEY_RIGHT = 0x27, ME_KEY_DOWN = 0x28 };
bool   meIsMouseDown(const MEWindow *w);     /* left button */
MEVec2 meGetMouseDelta(const MEWindow *w);   /* pixels since last frame */
float  meGetMouseWheel(const MEWindow *w);   /* scroll notches */
MEWindow *meInitWindow(int width, int height, const char *title); /* NULL on failure */
void meCloseWindow(MEWindow *w);
bool meWindowShouldClose(MEWindow *w);   /* close button or Escape */

void meBeginDrawing(MEWindow *w);
void meClearBackground(MEWindow *w, MEColor c);
void meEndDrawing(MEWindow *w);          /* presents with vsync, updates input */

int meGetScreenWidth(const MEWindow *w);
int meGetScreenHeight(const MEWindow *w);
float meGetAspect(const MEWindow *w);
float meGetFrameTime(const MEWindow *w); /* seconds */
const char *meGetGPUName(const MEWindow *w);

bool meIsKeyDown(const MEWindow *w, int key);
bool meIsKeyPressed(const MEWindow *w, int key);

/* 2D (outside Mode3D): y in [-1, 1], x in [-aspect, aspect], drawn in call order */
void meDrawLine2D(MEWindow *w, MEVec2 a, MEVec2 b, float thickness, MEColor c);
void meDrawShape2D(MEWindow *w, MEVec2 centre, float radius, int segments, float thickness, MEColor c);
void meDrawShapeFilled2D(MEWindow *w, MEVec2 centre, float radius, int segments, MEColor c);
void meDrawAxis2D(MEWindow *w, MEColor c);

/* 3D (between these two): right-handed world, y up, depth tested */
void meBeginMode3D(MEWindow *w, MECamera cam);
void meEndMode3D(MEWindow *w);
void meDrawTriangle3D(MEWindow *w, MEVec3 a, MEVec3 b, MEVec3 c, MEColor col);
void meVertex(MEWindow *w, MEVec3 p, MEColor c);
void meDrawLine3D(MEWindow *w, MEVec3 a, MEVec3 b, MEColor c);   /* 1 pixel wide */
void meDrawCube(MEWindow *w, MEVec3 centre, MEVec3 size, MEColor c);
void meDrawCubeWires(MEWindow *w, MEVec3 centre, MEVec3 size, MEColor c);
void meDrawSphere(MEWindow *w, MEVec3 centre, float radius, MEColor c);
void meDrawGrid(MEWindow *w, int half_lines, float spacing, MEColor c);
typedef struct { MEVec3 pos; float size; MEColor color; } MECubeInstance;
void meDrawCubes(MEWindow *w, const MECubeInstance *cubes, int count);
/* Where a 3D point lands in 2D coordinates. False if behind the camera. */
bool meWorldTo2D(const MEWindow *w, MECamera cam, MEVec3 p, MEVec2 *out);

MEVec3 meAdd3(MEVec3 a, MEVec3 b);
MEVec3 meSub3(MEVec3 a, MEVec3 b);
float meDot3(MEVec3 a,MEVec3 b);
float meMag3(MEVec3 p);
MEVec3 meScale3(MEVec3 a,float b);
float  meDist3(MEVec3 a, MEVec3 b);
MEVec3 meNorm3(MEVec3 a);
MEVec3 meCross3(MEVec3 a, MEVec3 b);
MEVec3 meRotateY(MEVec3 centre, MEVec3 p, float angle);
float  meRandom_f(float min, float max);
// 2d vectors
MEVec2 meAdd2(MEVec2 a, MEVec2 b);
MEVec2 meSub2(MEVec2 a, MEVec2 b);
float  meDot2(MEVec2 a, MEVec2 b);
float  meMag2(MEVec2 p);
MEVec2 meScale2(MEVec2 a, float b);
float  meDist2(MEVec2 a, MEVec2 b);
MEVec2 meNorm2(MEVec2 a);
float  meCross2(MEVec2 a, MEVec2 b);
MEVec2 meRotate2(MEVec2 centre, MEVec2 p, float angle);
// colours
#define RED ((MEColor){ 1, 0, 0 })
#define GREEN ((MEColor){ 0, 1, 0 })
#define BLUE ((MEColor){ 0, 0, 1 })
#define WHITE ((MEColor){ 1, 1, 1 })
#define BLACK ((MEColor){ 0, 0, 0 })
#define YELLOW   ((MEColor){ 1.0f, 1.0f, 0.0f })
#define CYAN     ((MEColor){ 0.0f, 1.0f, 1.0f })
#define MAGENTA  ((MEColor){ 1.0f, 0.0f, 1.0f })
#define ORANGE   ((MEColor){ 1.0f, 0.5f, 0.0f })
#define PINK     ((MEColor){ 1.0f, 0.4f, 0.7f })
#define PURPLE   ((MEColor){ 0.5f, 0.2f, 0.8f })
#define LIME     ((MEColor){ 0.6f, 1.0f, 0.2f })
#define SKYBLUE  ((MEColor){ 0.4f, 0.7f, 1.0f })
#define BROWN    ((MEColor){ 0.6f, 0.35f, 0.15f })
#define GRAY     ((MEColor){ 0.5f, 0.5f, 0.5f })
#define DARKGRAY ((MEColor){ 0.25f, 0.25f, 0.25f })
#endif
