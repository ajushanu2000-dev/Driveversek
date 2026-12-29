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
    vec3 localNormal = inNormal;
    mediump float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    mediump float extra = pc.metallicEmissiveWindTime.z;
    float elapsedTime = pc.metallicEmissiveWindTime.w;
    fragDamage = 0.0;

    // Sky Dome: exact unit direction for GTA 6 sunset gradient & clouds
    if (matType == 12) {
        fragWorldNormal = vec3(0.0, 1.0, 0.0);
        fragWorldPos = inPos;
        fragTexCoord = inTexCoord;
        gl_Position = pc.mvp * vec4(localPos, 1.0);
        return;
    }

    // True 3D Articulated Joint-Rotation Walk + Spring-Damper Jiggle for Lucia (SkinFabric4K = 9)
    // lucia.glb normalized localPos: y in [-0.90, +0.90], hip ~ -0.02, shoulder ~ +0.46, arms |x| > 0.19
    if (matType == 9) {
        float speed = clamp(extra, 0.0, 1.0);
        float stepPhase = elapsedTime * (7.2 + speed * 3.6);
        float stride = sin(stepPhase);
        float doubleStep = cos(stepPhase * 2.0);
        float sideSign = (localPos.x < 0.0) ? -1.0 : 1.0;

        float armMask = smoothstep(0.18, 0.28, abs(localPos.x))
                      * smoothstep(-0.18, 0.12, localPos.y)
                      * smoothstep(0.64, 0.42, localPos.y);

        // Spring-Damper Jiggle Physics (Chest + Hips)
        float jiggleAmp = 0.18 + speed * 0.82;
        float chestMask = smoothstep(0.16, 0.34, localPos.y)
                        * smoothstep(0.52, 0.38, localPos.y)
                        * smoothstep(-0.02, 0.10, localPos.z)
                        * (1.0 - armMask);
        float hipMask = smoothstep(-0.22, -0.04, localPos.y)
                      * smoothstep(0.12, -0.02, localPos.y)
                      * (1.0 - armMask);
        float springBounce = (doubleStep * 0.018 + sin(stepPhase * 2.0 - 0.45) * 0.010) * jiggleAmp;
        localPos.y += chestMask * springBounce;
        localPos.z += chestMask * sin(stepPhase * 2.0) * 0.012 * jiggleAmp;
        localPos.y -= hipMask * springBounce * 0.75;
        localPos.x += hipMask * stride * 0.022 * speed;

        if (speed > 0.03) {
            // True 3D Hip-Pivot Rotation for Left/Right Legs (smooth arc, NOT flat shearing!)
            float legMask = smoothstep(0.04, -0.14, localPos.y) * (1.0 - armMask);
            if (legMask > 0.001) {
                float hipAngle = stride * sideSign * 0.48 * speed * legMask;
                float ch = cos(hipAngle);
                float sh = sin(hipAngle);
                vec2 rel = vec2(localPos.y - (-0.02), localPos.z);
                localPos.y = -0.02 + rel.x * ch - rel.y * sh;
                localPos.z = rel.x * sh + rel.y * ch;
                vec2 nrel = vec2(localNormal.y, localNormal.z);
                localNormal.y = nrel.x * ch - nrel.y * sh;
                localNormal.z = nrel.x * sh + nrel.y * ch;

                // Natural knee bend on trailing/lifting shin
                float shinMask = smoothstep(-0.36, -0.56, localPos.y) * legMask;
                float kneeBend = max(0.0, -stride * sideSign) * 0.36 * speed * shinMask;
                float ck = cos(kneeBend);
                float sk = sin(kneeBend);
                vec2 srel = vec2(localPos.y - (-0.42), localPos.z);
                localPos.y = -0.42 + srel.x * ck - srel.y * sk;
                localPos.z = srel.x * sk + srel.y * ck;
            }

            // True 3D Shoulder-Pivot Opposite Arm Swing
            if (armMask > 0.001) {
                float armAngle = -stride * sideSign * 0.38 * speed * armMask;
                float ca = cos(armAngle);
                float sa = sin(armAngle);
                vec2 arel = vec2(localPos.y - 0.46, localPos.z);
                localPos.y = 0.46 + arel.x * ca - arel.y * sa;
                localPos.z = arel.x * sa + arel.y * ca;
            }

            // Natural stride vertical bob & slight forward lean
            localPos.y += abs(stride) * 0.035 * speed;
            float upperMask = smoothstep(0.0, 0.55, localPos.y);
            localPos.z += upperMask * 0.045 * speed;
        } else {
            // Subtle lifelike idle breathing
            float breath = sin(elapsedTime * 2.2) * 0.007;
            localPos.y += breath * smoothstep(0.0, 0.48, localPos.y);
            localPos.z += breath * smoothstep(0.0, 0.42, localPos.y);
        }
    } else if (matType == 2 && extra > 0.5) {
        // Strictly Localized 4-Zone Car Crash Deformation (Front / Rear / Left / Right independently!)
        uint packedDent = uint(extra + 0.5);
        float dFront = float(packedDent & 15u) / 15.0;
        float dRear  = float((packedDent >> 4u) & 15u) / 15.0;
        float dLeft  = float((packedDent >> 8u) & 15u) / 15.0;
        float dRight = float((packedDent >> 12u) & 15u) / 15.0;

        float yMask = smoothstep(0.06, 0.95, localPos.y);
        float mFront = smoothstep(0.32, 1.55,  localPos.z) * yMask;
        float mRear  = smoothstep(0.32, 1.55, -localPos.z) * yMask;
        float mLeft  = smoothstep(0.38, 0.86, -localPos.x) * yMask * smoothstep(1.85, 0.55, abs(localPos.z));
        float mRight = smoothstep(0.38, 0.86,  localPos.x) * yMask * smoothstep(1.85, 0.55, abs(localPos.z));

        float fDent = mFront * dFront;
        float rDent = mRear  * dRear;
        float lDent = mLeft  * dLeft;
        float rtDent = mRight * dRight;
        float localDent = clamp(fDent + rDent + lDent + rtDent, 0.0, 1.0);
        fragDamage = localDent;

        if (localDent > 0.005) {
            float ripple1 = sin(localPos.x * 8.3 + localPos.y * 5.7 + localPos.z * 3.9);
            float ripple2 = cos(localPos.x * 13.1 - localPos.z * 6.4 + localPos.y * 4.2);
            // Push ONLY the impacted zone inward + subtle crease buckling on bonnet/boot/doors
            localPos.z -= fDent * (0.28 + abs(ripple1) * 0.08);
            localPos.z += rDent * (0.28 + abs(ripple1) * 0.08);
            localPos.x += lDent * (0.22 + abs(ripple2) * 0.06);
            localPos.x -= rtDent * (0.22 + abs(ripple2) * 0.06);
            localPos.y += (fDent + rDent) * ripple1 * 0.06 - (lDent + rtDent) * abs(ripple2) * 0.04;
            localNormal = normalize(localNormal + vec3(ripple1 * 0.42, ripple2 * 0.32, -ripple1 * 0.28) * localDent);
        }
    } else if (matType == 8 && extra > 0.05) {
        // Localized Damaged Wheel Bent-Axle Wobble & Suspension Camber (ONLY on impacted wheel!)
        float wDmg = clamp(extra, 0.0, 1.0);
        localPos.x += sin(elapsedTime * 12.0 + localPos.y * 4.0) * wDmg * 0.045;
        localPos.y += wDmg * 0.05;
    } else if (matType == 1 && extra > 0.01) {
        // Damaged Car Glass (windshield & windows: pass damage to fragment shader for spiderweb cracks, never wind-sway)
        fragDamage = clamp(extra, 0.0, 1.0);
        float glassDent = fragDamage * smoothstep(0.25, 1.5, abs(localPos.z)) * 0.04;
        localPos.z *= (1.0 - glassDent);
        localPos.y -= glassDent * 0.5;
    } else if (matType != 8 && matType != 1 && matType != 2 && extra > 0.001 && localPos.y > 0.0) {
        // Multi-frequency organic wind displacement for 3D mountain grass & forest foliage
        float tip = clamp(localPos.y * 1.4, 0.0, 1.0);
        float tip2 = tip * tip;
        float phase = elapsedTime * 2.5 + pc.worldPosYaw.x * 0.17 + pc.worldPosYaw.z * 0.13;
        float gust = sin(phase) * 0.65 + cos(phase * 0.47 + pc.worldPosYaw.x * 0.05) * 0.35;
        localPos.x += gust * extra * 0.24 * tip2;
        localPos.z += (cos(phase * 0.85) * 0.7 + sin(phase * 0.38) * 0.3) * extra * 0.16 * tip2;
if (matType == 6) {
    // Independent high-frequency per-leaf flutter layered on branch gust sway (trunks stay anchored at base)
    float leafMask = smoothstep(0.25, 0.75, tip);
    float leafFlutter = sin(elapsedTime * 6.8 + pc.worldPosYaw.x * 3.7 + pc.worldPosYaw.z * 4.3 + localPos.y * 5.0) * 0.045 * extra;
    localPos.x += leafFlutter * leafMask;
    localPos.y += leafFlutter * 0.35 * leafMask;
    localPos.z += cos(elapsedTime * 6.2 + pc.worldPosYaw.z * 4.1 + localPos.x * 4.5) * 0.035 * extra * leafMask;
}
    }

    float cy = cos(pc.worldPosYaw.w);
    float sy = sin(pc.worldPosYaw.w);
    vec3 rotNormal = vec3(
        localNormal.x * cy + localNormal.z * sy,
        localNormal.y,
        -localNormal.x * sy + localNormal.z * cy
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
