#version 450

layout(location = 0) in float inDisp;
layout(location = 1) in float inTimeDil;
layout(location = 0) out vec4 outColor;

void main() {
    float d = abs(inDisp);
    float td = inTimeDil;

    // Color gradient: blue (shallow) -> cyan -> yellow -> red (deep)
    vec3 shallow = vec3(0.0, 0.3, 0.6);
    vec3 deep    = vec3(1.0, 0.2, 0.1);
    vec3 col = mix(shallow, deep, clamp(d * 2.0, 0.0, 1.0));

    // Time dilation overlay: red tint where time slows
    if (td > 1.05) {
        float t = clamp((td - 1.0) * 5.0, 0.0, 1.0);
        col = mix(col, vec3(1.0, 0.0, 0.0), t * 0.4);
    }

    float alpha = clamp(0.3 + d * 0.5, 0.1, 0.8);
    outColor = vec4(col, alpha);
}
