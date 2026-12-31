/* transform.h - push, pop, translate, rotate and scale for Math Engine.
   Angles are in radians. */
#ifndef TRANSFORM_H
#define TRANSFORM_H
#include "engine_d3d11.h"

/* A coordinate system: where its origin is, and where its three axes point. */
typedef struct { MEVec3 x, y, z, origin; } Frame;

void   push(void);
void   pop(void);
MEVec3 apply(MEVec3 p);              /* local point -> world point */
void   translate(float x, float y, float z);
void   scale(float x, float y, float z);
void   rotateX(float a);
void   rotateY(float a);
void   rotateZ(float a);
void   sphere(MEWindow *w, float radius, MEColor col);       /* wireframe */
void   solidSphere(MEWindow *w, float radius, MEColor col);
void   box(MEWindow *w, float width, float height, float depth, MEColor col);
void   plane(MEWindow *w, float width, float height, MEColor col);

/* camera: drag to orbit, scroll to zoom. Call once per frame. */
void   orbitControl(MEWindow *w, MECamera *cam);

/* numbers */
float  map(float v, float a, float b, float c, float d);    /* a..b -> c..d */
float  constrain(float v, float lo, float hi);
float  lerp(float a, float b, float t);
float  noise(float x, float y);                             /* smooth, 0..1 */

/* time: call tick(w) once at the start of every frame */
void   tick(MEWindow *w);
float  millis(void);
int    frameCount(void);

#endif