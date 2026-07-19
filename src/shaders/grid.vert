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
    float camZ;
    float camZoom;
} push;

layout(location = 0) out float outDisp;
layout(location = 1) out float outTimeDil;

#define SHELLS 8
#define SEGS 32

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
    
    // Total vertices: SHELLS shells * (SEGS*SEGS*6 quads * 2 tris * 3 verts) = SHELLS * SEGS * SEGS * 36
    // Actually: each shell has SEGS latitudinal lines * SEGS longitudinal lines * 2 triangles * 3 vertices
    uint vertsPerShell = uint(SEGS) * uint(SEGS) * 6u;
    uint totalVerts = uint(SHELLS) * vertsPerShell;
    
    if (idx >= totalVerts) { gl_Position = vec4(0,0,0,1); return; }
    
    uint shellIdx = idx / vertsPerShell;
    uint localIdx = idx % vertsPerShell;
    
    uint triIdx = localIdx / 3u;
    uint vertInTri = localIdx % 3u;
    
    uint quadIdx = triIdx / 2u;
    uint triInQuad = triIdx % 2u;
    
    uint segs = uint(SEGS);
    uint latIdx = quadIdx / segs;
    uint lonIdx = quadIdx % segs;
    
    float shellRadius = push.gridSize * (float(shellIdx + 1) / float(SHELLS));
    
    float lat0 = (float(latIdx) / float(segs)) * 3.14159;
    float lat1 = (float(latIdx + 1) / float(segs)) * 3.14159;
    float lon0 = (float(lonIdx) / float(segs)) * 6.28318;
    float lon1 = (float(lonIdx + 1) / float(segs)) * 6.28318;
    
    // Quad vertices (spherical coordinates)
    vec3 v0 = vec3(sin(lat0) * cos(lon0), cos(lat0), sin(lat0) * sin(lon0));
    vec3 v1 = vec3(sin(lat1) * cos(lon0), cos(lat1), sin(lat1) * sin(lon0));
    vec3 v2 = vec3(sin(lat1) * cos(lon1), cos(lat1), sin(lat1) * sin(lon1));
    vec3 v3 = vec3(sin(lat0) * cos(lon1), cos(lat0), sin(lat0) * sin(lon1));
    
    vec3 wp;
    if (triInQuad == 0u) {
        // Triangle 0: v0, v1, v2
        if (vertInTri == 0u) wp = v0 * shellRadius;
        else if (vertInTri == 1u) wp = v1 * shellRadius;
        else wp = v2 * shellRadius;
    } else {
        // Triangle 1: v0, v2, v3
        if (vertInTri == 0u) wp = v0 * shellRadius;
        else if (vertInTri == 1u) wp = v2 * shellRadius;
        else wp = v3 * shellRadius;
    }
    
// Offset by camera target
    wp.x += push.camX;
    wp.y += push.camY;
    wp.z += push.camZ;
    
    float pot = computePotential(wp);
    float disp = pot * push.strength;
    
    bool gwVis = (push.flags & 1u) != 0u;
    if (gwVis) {
        vec3 center = vec3(push.camX, push.camY, push.camZ);
        float d = length(wp - center);
        float wave = sin(d * 0.5 - push.time * 2.0) * 0.3 * exp(-d * 0.008);
        disp += wave;
    }
    
    float td = 1.0 / sqrt(max(1.0 - min(pot * 0.0005, 0.99), 0.01));
    
    // Apply displacement along radial direction
    vec3 center = vec3(push.camX, push.camY, push.camZ);
    vec3 wpDisp = wp + normalize(wp - center) * disp;
    
    gl_Position = push.viewProj * vec4(wpDisp, 1.0);
    outDisp = disp;
    outTimeDil = td;
}