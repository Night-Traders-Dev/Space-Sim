#version 450
layout(location = 0) in float inMass;
layout(location = 1) in vec3 inVelocity;
layout(location = 2) in vec4 inData;
layout(location = 0) out vec4 outColor;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p, int octaves) {
    float value = 0.0;
    float amp = 0.5;
    float freq = 1.0;
    for (int i = 0; i < octaves; i++) {
        value += amp * noise(p * freq);
        freq *= 2.0;
        amp *= 0.5;
    }
    return value;
}

vec3 starColor(float temp) {
    vec3 c;
    if (temp < 4000.0) c = vec3(1.0, 0.4, 0.1);
    else if (temp < 6000.0) c = vec3(1.0, 0.8, 0.3);
    else if (temp < 10000.0) c = vec3(1.0, 0.9, 0.6);
    else if (temp < 20000.0) c = vec3(0.9, 0.9, 1.0);
    else c = vec3(0.7, 0.8, 1.0);
    return c;
}

void main() {
    vec2 coord = gl_PointCoord - vec2(0.5);
    float dist = length(coord) * 2.0;
    if (dist > 1.0) discard;

    float type = inData.x;
    float seed = inData.y;
    float radius = inData.z;
    float temperature = inData.w;

    vec3 finalColor = vec3(0.0);
    float alpha = 0.0;

    if (type == 5.0) {
        // Black hole
        float core = smoothstep(0.15, 0.0, dist);
        float glow = exp(-dist * dist * 8.0);
        float accretion = abs(noise(vec2(coord.y * 20.0 + seed * 100.0, seed)) * 0.5);
        vec3 glowColor = mix(vec3(0.4, 0.5, 1.0), vec3(1.0, 0.5, 0.2), accretion);
        finalColor = mix(vec3(0.0), glowColor, glow);
        finalColor = mix(finalColor, vec3(1.0), core * 0.9);
        alpha = max(glow, core);

    } else if (type == 0.0) {
        // Star
        float surface = 1.0 - fbm(coord * 8.0 + seed, 4);
        float core = exp(-dist * dist * 12.0);
        float glow = exp(-dist * dist * 3.0);
        float corona = smoothstep(0.5, 1.0, dist) * (0.3 + 0.7 * noise(vec2(coord.x * 30.0 + seed * 50.0, coord.y * 30.0 + seed * 30.0)));
        vec3 base = starColor(temperature);
        vec3 surfaceColor = mix(base * 0.7, base, 1.0 - surface * 0.3);
        vec3 coronaColor = vec3(1.0, 0.6, 0.2) * corona * 0.4;
        finalColor = surfaceColor * core + base * glow * 0.5 + coronaColor;
        alpha = max(core, glow + corona * 0.5);

    } else if (type == 1.0) {
        // Planet
        float angle = atan(coord.y, coord.x);
        float band = sin(coord.y * 30.0 + seed * 50.0 + fbm(vec2(coord.x * 5.0 + seed, coord.y * 3.0), 3) * 2.0);
        float surfaceNoise = fbm(coord * 15.0 + seed * 100.0, 5);
        float rim = 1.0 - smoothstep(0.0, 0.5, abs(dist - 0.85));
        float atmosphere = exp(-dist * dist * 20.0) * 0.3;

        vec3 planetColor;
        if (temperature > 200.0) {
            // Gas giant: banded
            vec3 band1 = vec3(0.8, 0.6, 0.3);
            vec3 band2 = vec3(0.9, 0.7, 0.4);
            vec3 band3 = vec3(0.6, 0.4, 0.2);
            float bands = smoothstep(-0.3, 0.3, band);
            planetColor = mix(band1, band2, bands);
            planetColor = mix(planetColor, band3, smoothstep(0.0, 0.5, abs(coord.y)) * 0.3);
            planetColor += surfaceNoise * 0.1;
        } else {
            // Rocky planet
            vec3 rock = mix(vec3(0.4, 0.3, 0.2), vec3(0.6, 0.5, 0.3), surfaceNoise);
            vec3 green = vec3(0.2, 0.4, 0.1);
            float veg = smoothstep(0.5, 0.8, surfaceNoise) * smoothstep(0.3, 0.0, abs(coord.y));
            planetColor = mix(rock, green, veg * 0.3);
        }

        float shadow = 1.0 - smoothstep(-0.3, 0.3, coord.x);
        planetColor *= (1.0 - shadow * 0.4);
        planetColor += vec3(0.5, 0.7, 1.0) * atmosphere;
        planetColor += vec3(0.8, 0.9, 1.0) * rim;

        float body = 1.0 - smoothstep(0.0, 1.0, dist);
        finalColor = planetColor * body + vec3(0.6, 0.8, 1.0) * atmosphere;
        alpha = body + atmosphere;

    } else if (type == 2.0) {
        // Moon
        float craterNoise = fbm(coord * 20.0 + seed * 100.0, 5);
        float crater = 0.0;
        for (int i = 0; i < 5; i++) {
            vec2 cp = vec2(hash(vec2(seed + float(i), 0.0)), hash(vec2(seed + float(i), 1.0))) - 0.5;
            float cd = length(coord - cp * 0.6) * 4.0;
            crater += (1.0 - smoothstep(0.2, 1.0, cd)) * 0.3;
        }
        float body = 1.0 - smoothstep(0.0, 1.0, dist);
        vec3 base = mix(vec3(0.5, 0.45, 0.4), vec3(0.6, 0.55, 0.5), craterNoise);
        base = mix(base, vec3(0.3, 0.25, 0.2), crater);
        float rim = pow(1.0 - dist, 4.0) * 0.3;
        finalColor = (base + rim) * body;
        alpha = body;

    } else if (type == 3.0) {
        // Asteroid
        float rockNoise = fbm(coord * 25.0 + seed * 100.0, 4);
        float body = 1.0 - smoothstep(0.0, 1.0, dist);
        vec3 color = mix(vec3(0.35, 0.3, 0.25), vec3(0.5, 0.45, 0.35), rockNoise);
        float speckle = smoothstep(0.6, 0.9, noise(coord * 40.0 + seed * 200.0));
        color = mix(color, vec3(0.2), speckle * 0.3);
        finalColor = color * body;
        alpha = body;

    } else if (type >= 6.0 && type <= 9.0) {
        // Gas particles (Hydrogen=6, Helium=7, Nitrogen=8, Oxygen=9)
        float densityNoise = fbm(coord * 8.0 + seed * 100.0, 3);
        float nebulaNoise = fbm(coord * 3.0 + seed * 50.0 + vec2(temperature * 0.001), 2);
        float glow = exp(-dist * dist * 4.0);
        float core = exp(-dist * dist * 12.0) * 0.5;

        vec3 gasColor;
        if (type == 6.0) gasColor = vec3(1.0, 0.2, 0.3);  // Hydrogen H-alpha red
        else if (type == 7.0) gasColor = vec3(0.9, 0.85, 0.3); // Helium pale yellow
        else if (type == 8.0) gasColor = vec3(0.4, 0.3, 0.9);  // Nitrogen blue-purple
        else gasColor = vec3(0.3, 0.7, 0.5);                    // Oxygen green-blue

        // Diffusion: add noise-based color variation
        gasColor = mix(gasColor, vec3(1.0), densityNoise * 0.3);
        gasColor = mix(gasColor, vec3(0.0), nebulaNoise * 0.2);

        float alphaGas = glow * 0.4 + core * 0.6;
        finalColor = gasColor * (glow * 0.3 + core);
        alpha = alphaGas;

    } else {
        // Comet
        float body = 1.0 - smoothstep(0.0, 1.0, dist);
        float iceNoise = fbm(coord * 15.0 + seed * 100.0, 3);
        vec3 ice = mix(vec3(0.7, 0.8, 1.0), vec3(0.9, 0.95, 1.0), iceNoise);
        float tailDir = atan(coord.y, coord.x) - atan(inVelocity.y, inVelocity.x);
        float tail = exp(-abs(tailDir) * 4.0) * exp(-(dist) * 3.0) * 0.6;
        vec3 tailColor = vec3(0.6, 0.8, 1.0) * tail;
        float glow = exp(-dist * dist * 5.0) * 0.5;
        finalColor = ice * body + tailColor + vec3(0.8, 0.9, 1.0) * glow;
        alpha = max(body, tail + glow);
    }

    // Velocity Doppler shift overlay
    float radialVel = inVelocity.z;
    float shift = clamp(radialVel * 0.05, -1.0, 1.0);
    vec3 shiftColor = mix(vec3(1.0, 0.1, 0.1), vec3(0.1, 0.3, 1.0), shift * 0.5 + 0.5);
    finalColor = mix(finalColor, shiftColor, 0.15);

    // Bloom
    float bloom = exp(-dist * dist * 2.0) * 0.3;
    finalColor += bloom;

    outColor = vec4(finalColor, min(alpha, 1.0));
}
