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

    // Sky Dome: pass exact unit direction so GTA 6 sunset gradient & clouds render cleanly
    if (matType == 12) {
        fragWorldNormal = vec3(0.0, 1.0, 0.0);
        fragWorldPos = inPos;
        fragTexCoord = inTexCoord;
        gl_Position = pc.mvp * vec4(localPos, 1.0);
        return;
    }

    // Real-time GPU Procedural Limb Walk/Run & Idle Animation for Lucia (SkinFabric4K = 9)
    if (matType == 9) {
        float speed = clamp(extra, 0.0, 1.0);
        float phase = elapsedTime * (7.2 + speed * 3.6);
        float stride = sin(phase);
        float sideSign = (localPos.x < 0.0) ? -1.0 : 1.0;

        // Relax stiff A-pose arms naturally downward toward sides even when standing still
        float armMask = smoothstep(0.12, 0.24, abs(localPos.x)) * smoothstep(-0.12, 0.18, localPos.y) * smoothstep(0.68, 0.45, localPos.y);
        localPos.y -= armMask * 0.06;
        localPos.x -= sideSign * armMask * 0.045;

        if (speed > 0.03) {
            // Alternating left/right leg stride + knee lift
            float legMask = smoothstep(0.02, -0.20, localPos.y);
            float legSwing = stride * sideSign * 0.28 * speed * legMask;
            float kneeLift = max(0.0, stride * sideSign) * 0.09 * speed * smoothstep(-0.08, -0.55, localPos.y);
            localPos.z += legSwing;
            localPos.y += kneeLift;

            // Opposite arm swing
            float armSwing = -stride * sideSign * 0.24 * speed * armMask;
            localPos.z += armSwing;

            // Natural hip sway + slight athletic forward lean
            localPos.x += cos(phase) * 0.028 * speed * smoothstep(-0.35, 0.25, localPos.y);
            localPos.z += max(0.0, localPos.y) * 0.07 * speed;
        } else {
            // Subtle lifelike idle breathing
            float breath = sin(elapsedTime * 2.2) * 0.008;
            localPos.y += breath * smoothstep(0.0, 0.5, localPos.y);
            localPos.z += breath * smoothstep(0.0, 0.45, localPos.y);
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
