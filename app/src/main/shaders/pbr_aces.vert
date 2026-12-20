#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexCoord;

// Strictly 128 bytes (Vulkan 1.1 Android GPU guaranteed minimum)
layout(push_constant) uniform PushConstants {
    mat4 mvp;
    vec4 worldPosYaw;                 // pos.x, pos.y, pos.z, yawRad
    vec4 albedoRoughness;             // rgb + roughness
    vec4 metallicEmissiveWindTime;    // metallic, emissive, windStrength / carDamage / walkSpeed, elapsedTime
    vec4 camXZSunMat;                 // camX, camZ, sunIntensity, packed(matType + clearcoat*0.5)
} pc;

layout(location = 0) out mediump vec3 fragWorldNormal;
layout(location = 1) out vec3 fragWorldPos;
layout(location = 2) out mediump vec2 fragTexCoord;
layout(location = 3) out mediump float fragDamage;

void main() {
    vec3 localPos = inPos;
    mediump float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    mediump float extra = pc.metallicEmissiveWindTime.z;
    float elapsedTime = pc.metallicEmissiveWindTime.w;
    fragDamage = 0.0;

    // Sky Dome: exact unit direction for GTA 6 Vice City sunset gradient & clouds
    if (matType == 12) {
        fragWorldNormal = vec3(0.0, 1.0, 0.0);
        fragWorldPos = inPos;
        fragTexCoord = inTexCoord;
        gl_Position = pc.mvp * vec4(localPos, 1.0);
        return;
    }

    // Real-time GPU Procedural Walking Style + HTML Spring-Damper Jiggle Physics for Lucia (SkinFabric4K = 9)
    if (matType == 9) {
        float speed = clamp(extra, 0.0, 1.0);
        float stepPhase = elapsedTime * (7.6 + speed * 3.8);
        float stride = sin(stepPhase);
        float doubleStep = cos(stepPhase * 2.0);
        float sideSign = (localPos.x < 0.0) ? -1.0 : 1.0;

        // 1. Natural relaxed arms (pulls stiff A-pose arms down toward sides cleanly)
        float armMask = smoothstep(0.11, 0.22, abs(localPos.x))
                      * smoothstep(-0.14, 0.16, localPos.y)
                      * smoothstep(0.66, 0.44, localPos.y);
        localPos.y -= armMask * 0.07;
        localPos.x -= sideSign * armMask * 0.055;

        // 2. HTML-faithful Spring-Damper Jiggle Physics (Chest + Hips)
        float jiggleAmp = 0.22 + speed * 0.78;
        float chestMask = smoothstep(0.16, 0.34, localPos.y)
                        * smoothstep(0.56, 0.40, localPos.y)
                        * smoothstep(-0.02, 0.12, localPos.z)
                        * (1.0 - armMask);
        float hipMask = smoothstep(-0.24, -0.06, localPos.y)
                      * smoothstep(0.12, -0.02, localPos.y);
        float springBounce = (doubleStep * 0.022 + sin(stepPhase * 2.0 - 0.5) * 0.012) * jiggleAmp;
        localPos.y += chestMask * springBounce;
        localPos.z += chestMask * sin(stepPhase * 2.0) * 0.014 * jiggleAmp;
        localPos.y -= hipMask * springBounce * 0.85;
        localPos.x += hipMask * stride * 0.028 * speed;

        if (speed > 0.03) {
            // 3. Proper 3D Walking/Running Stride (hip pivot + thigh swing + shin/knee bend)
            float thighMask = smoothstep(0.02, -0.18, localPos.y);
            float shinMask  = smoothstep(-0.34, -0.58, localPos.y);
            float legPhase = stride * sideSign;
            float hipSwing = legPhase * 0.30 * speed * thighMask;
            float kneeLift = max(0.0, legPhase) * 0.11 * speed * shinMask;
            float shinLag  = -max(0.0, legPhase) * 0.12 * speed * shinMask;
            localPos.z += hipSwing + shinLag;
            localPos.y += kneeLift;

            // Opposite arm swing from shoulder
            localPos.z += -legPhase * 0.26 * speed * armMask;

            // Subtle torso counter-twist & athletic forward lean
            float upperMask = smoothstep(0.0, 0.55, localPos.y);
            localPos.x += cos(stepPhase) * 0.022 * speed * upperMask;
            localPos.z += upperMask * 0.075 * speed;
        } else {
            // Natural lifelike idle breathing
            float breath = sin(elapsedTime * 2.3) * 0.009;
            localPos.y += breath * smoothstep(0.0, 0.48, localPos.y);
            localPos.z += breath * smoothstep(0.0, 0.42, localPos.y);
        }
    } else if (matType == 2 && extra > 0.01) {
        // Real-time Car Crash Deformation (bent/crumpled bumper, hood & fenders)
        fragDamage = clamp(extra, 0.0, 1.0);
        float frontMask = smoothstep(0.55, 2.1, abs(localPos.z));
        float upperMask = smoothstep(0.15, 1.15, localPos.y);
        float ripple = sin(localPos.x * 7.5 + localPos.y * 5.2 + localPos.z * 3.1);
        float dent = fragDamage * frontMask * upperMask;
        localPos.z *= (1.0 - dent * 0.14);
        localPos.y -= dent * abs(ripple) * 0.10;
        localPos.x += dent * ripple * 0.06;
    } else if (matType != 8 && extra > 0.001 && localPos.y > 0.0) {
        // 4K Waving Forest grass & foliage wind displacement
        float sway = sin(elapsedTime * 2.6 + pc.worldPosYaw.x * 0.16 + pc.worldPosYaw.z * 0.16);
        localPos.x += sway * extra * 0.20;
        localPos.z += cos(elapsedTime * 2.1 + pc.worldPosYaw.z * 0.14) * extra * 0.14;
    }

    float cy = cos(pc.worldPosYaw.w);
    float sy = sin(pc.worldPosYaw.w);
    vec3 rotNormal = vec3(
        inNormal.x * cy + inNormal.z * sy,
        inNormal.y,
        -inNormal.x * sy + inNormal.z * cy
    );
    vec3 rotOffset = vec3(
        localPos.x * cy + localPos.z * sy,
        localPos.y,
        -localPos.x * sy + localPos.z * cy
    );

    fragWorldNormal = normalize(rotNormal);
    fragWorldPos = pc.worldPosYaw.xyz + rotOffset;
    fragTexCoord = inTexCoord;
    gl_Position = pc.mvp * vec4(localPos, 1.0);
}
