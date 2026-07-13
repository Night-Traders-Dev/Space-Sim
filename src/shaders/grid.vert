#version 450

struct Node { vec4 com; int children[8]; int parent; int particleCount; int particleIndex; int ready; };
layout(std430, binding = 1) readonly buffer Nodes { Node n[]; };
layout(std430, binding = 2) readonly buffer Counter { int nodeCount; };

layout(push_constant) uniform Constants {
    mat4 viewProj;
    float gridSize;
    float strength;
    float time;
    uint flags;
    float camX;
    float camY;
    float camZoom;
} push;

layout(location = 0) out float outDisp;
layout(location = 1) out float outTimeDil;

#define GRID_RES 48
#define SEGS (GRID_RES - 1)

float computePotential(vec3 wp) {
    float pot = 0.0;
    int lim = min(nodeCount, 500);
    for (int i = 1; i < lim; i++) {
        if (n[i].particleIndex == -1 || n[i].com.w <= 0.0) continue;
        vec3 d = n[i].com.xyz - wp;
        float dist = length(d) + 1.0;
        pot += n[i].com.w / dist;
    }
    return pot;
}

void main() {
    uint idx = gl_VertexIndex;
    uint segIdx = idx / 2u;
    uint vertInSeg = idx % 2u;
    uint segs = uint(SEGS);
    uint hLines = uint(GRID_RES) * segs;      // horizontal grid lines
    uint vLines = hLines;                      // vertical grid lines
    uint totalGrid = hLines + vLines;          // = 2 * hLines
    // Pillars: one per grid point = GRID_RES * GRID_RES, 2 verts each
    uint pillars = uint(GRID_RES) * uint(GRID_RES);
    uint totalVerts = (totalGrid + pillars) * 2u;

    if (idx >= totalVerts) { gl_Position = vec4(0,0,0,1); return; }

    float x, z, y = 0.0;
    bool isPillar = false;

    float cx = push.camX;
    float cz = push.camY; // API passes tgt.z as camY
    if (segIdx < hLines) {
        uint row = segIdx / segs;
        uint col = segIdx % segs;
        z = (float(row) / float(GRID_RES-1) - 0.5) * push.gridSize + cz;
        x = (float(col + vertInSeg) / float(segs) - 0.5) * push.gridSize + cx;
    } else if (segIdx < totalGrid) {
        uint vl = segIdx - hLines;
        uint col = vl / segs;
        uint row = vl % segs;
        x = (float(col) / float(GRID_RES-1) - 0.5) * push.gridSize + cx;
        z = (float(row + vertInSeg) / float(segs) - 0.5) * push.gridSize + cz;
    } else {
        isPillar = true;
        uint pi = segIdx - totalGrid;
        uint row = pi / uint(GRID_RES);
        uint col = pi % uint(GRID_RES);
        x = (float(col) / float(GRID_RES-1) - 0.5) * push.gridSize + cx;
        z = (float(row) / float(GRID_RES-1) - 0.5) * push.gridSize + cz;
    }

    vec3 wp = vec3(x, 0.0, z);
    float pot = computePotential(wp);
    float disp = pot * push.strength;

    bool gwVis = (push.flags & 1u) != 0u;
    if (gwVis) {
        float d = length(wp);
        float wave = sin(d * 0.5 - push.time * 2.0) * 0.3 * exp(-d * 0.008);
        disp += wave;
    }

    float td = 1.0 / sqrt(max(1.0 - min(pot * 0.0005, 0.99), 0.01));

    if (isPillar) {
        // Pillar bottom at ground level, top at displaced surface
        y = (vertInSeg == 0u) ? max(-disp * 0.5, -10.0) : disp;
    } else {
        y = disp;
    }

    wp.y = y;
    gl_Position = push.viewProj * vec4(wp, 1.0);
    outDisp = (isPillar && vertInSeg == 0u) ? 0.0 : disp;
    outTimeDil = td;
}
