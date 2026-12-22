// SlateX - 2026

// ============================================================================
// PART PROGRAM (instanced) — slot 0 default
//
// Per-vertex attrs:  0 = aPos, 1 = aNormal (da unit cube, 24 verts)
// Per-instance attrs: 2..5 = iModel (mat4 columns), 6 = iColor, 7 = iAlpha
// (layout owned by PartInstanceMesh's VAO — keep dem in sync if you touch
// eider side)
//
// uModel/uColor/uAlpha uniforms are GONE — dey were da per-part uniform
// traffic dat cost ~30us per call on ANGLE. Custom shaders (slot 1) now
// read da instance attributes instead.
// ============================================================================

#type vertex
#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in mat4 iModel; // columns land on 2,3,4,5 automatically
layout(location = 6) in vec3 iColor;
layout(location = 7) in float iAlpha;
uniform mat4 uViewProj;
uniform mat4 uLightViewProj;
uniform float uShadowTexelWorld; // studs per shadow texel
out vec3 vNormal;
out vec3 vFragPos;
out vec3 vColor;
out float vAlpha;
out vec4 vLightSpacePos;
void main() {
    vec4 worldPos  = iModel * vec4(aPos, 1.0);
    vFragPos       = worldPos.xyz;
    vColor         = iColor;
    vAlpha         = iAlpha;

    // normalize(mat3(iModel) * n) is EXACT for da box even under nonuniform
    // Size scaling: M = T*R*S, so inverse-transpose gives R*S^-1, and for an
    // axis-aligned n da S^-1 only rescales da one nonzero component —
    // direction identical to R*n. mat3(iModel)*n is also parallel to R*n.
    // Same answer as transpose(inverse(uModel)) at a fraction of da cost,
    // per-vertex. If you ever add smooth-normal meshes, swap back to
    // inverse-transpose — dis trick is box-only.
    vNormal        = normalize(mat3(iModel) * aNormal);

    // nudges da point used for da shadow lookup along its own normal,
    // away from da surface, before projecting into light space —
    // fixes self-shadow acne between DIFFERENT touching parts of da
    // SAME rig (head sitting flush on torso was shadowing itself at
    // da seam). Da real rendered position (gl_Position/vFragPos)
    // stays untouched, only da shadow-map sample point moves
    // offset scales wif da texel size: a fixed 0.08 is half a texel at far
    // range and does nothing, a texel-sized push actually clears da acne
    vec3 offsetPos = worldPos.xyz + normalize(vNormal) * max(0.08, uShadowTexelWorld * 1.2);
    vLightSpacePos = uLightViewProj * vec4(offsetPos, 1.0);
    gl_Position    = uViewProj * worldPos;
}

#type fragment
#version 300 es
precision highp float;
in vec3 vNormal;
in vec3 vFragPos;
in vec3 vColor;
in float vAlpha;
in vec4 vLightSpacePos;
uniform float     uTime;
uniform vec3      uLightDir;
uniform vec3      uLightColor;
uniform vec3      uAmbient;
uniform vec3      uOutdoorAmbient;
uniform float     uBrightness;
uniform sampler2D uShadowMap;
uniform highp sampler2DShadow uShadowMapCmp; // same texture on unit 2 w/ a
                                             // comparison sampler — hardware PCF
uniform float     uShadowDepthRange; // studs spanned by depth 0..1
uniform float     uShadowTexelWorld; // studs per shadow texel
out vec4 FragColor;

// 0 = in shadow (also used as "indoor" for ambient), 1 = lit/outdoor.
//
// da old version compared against ONE nearest texel wif a bias of 0.005 of da
// depth range. da range is a few hundred studs, so dat bias was ~1.5 studs:
// small parts lost or detached dere shadows, and da single-texel lookup gave
// da jagged blocky edges. now:
//  - bias is in STUDS (converted wif uShadowDepthRange) and scales wif da
//    texel size and da surface slope, which is what real acne scales wif
//  - 4 taps through uShadowMapCmp (bilinear-weighted depth compare per tap,
//    same texture as uShadowMap, its NEAREST state untouched), offset half
//    a texel diagonally so da taps interleave into a ~3x3 footprint =
//    smooth PCF edges at a quarter of da old 4x4 tent cost
float ComputeExposure(vec3 Norm, vec3 LightVec) {
    vec3 ProjCoords = vLightSpacePos.xyz / vLightSpacePos.w;
    ProjCoords = ProjCoords * 0.5 + 0.5;

    if (ProjCoords.x < 0.0 || ProjCoords.x > 1.0 ||
        ProjCoords.y < 0.0 || ProjCoords.y > 1.0 ||
        ProjCoords.z > 1.0) return 1.0;

    float CosT  = clamp(dot(Norm, LightVec), 0.05, 1.0);
    float TanT  = min(sqrt(1.0 - CosT * CosT) / CosT, 4.0);
    float BiasStuds = 0.02 + uShadowTexelWorld * (0.5 + TanT);
    float Ref = ProjCoords.z - BiasStuds / max(uShadowDepthRange, 1.0);

    vec2 Texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    vec2 Offs[4] = vec2[4](vec2(-0.5, -0.5), vec2(0.5, -0.5),
                           vec2(-0.5,  0.5), vec2(0.5,  0.5));
    float Lit = 0.0;
    for (int i = 0; i < 4; i++)
        Lit += texture(uShadowMapCmp, vec3(ProjCoords.xy + Offs[i] * Texel, Ref));
    return Lit * 0.25;
}

void main() {
    vec3 norm  = normalize(vNormal);
    vec3 light = normalize(-uLightDir);

    float Exposure = ComputeExposure(norm, light);

    float diff    = max(dot(norm, light), 0.0) * Exposure;
    vec3  ambient = mix(uAmbient, uOutdoorAmbient, Exposure) * vColor;
    vec3  diffuse = diff * uLightColor * vColor * uBrightness;

    FragColor = vec4(ambient + diffuse, vAlpha);
}

// ============================================================================
// DEPTH PROGRAM (instanced) — shadow pass
// Same instance stream as da part program; color/alpha attrs stay enabled
// in da VAO but unconsumed here, which is legal (GL ignores enabled arrays
// da program doesnt read).
// ============================================================================

#type vertex_depth
#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 2) in mat4 iModel;
uniform mat4 uLightViewProj;
void main() {
    gl_Position = uLightViewProj * iModel * vec4(aPos, 1.0);
}

#type fragment_depth
#version 300 es
precision highp float;
out vec4 FragColor;
void main() {
    FragColor = vec4(1.0);
}

// ============================================================================
// SKY — unchanged, verbatim
// ============================================================================

#type vertex_sky_cubemap
#version 300 es
precision highp float;
layout(location=0) in vec2 aPos;
out vec2 vClipPos;
void main() {
    vClipPos    = aPos;
    gl_Position = vec4(aPos, 0.999, 1.0);
}

#type fragment_sky_cubemap
#version 300 es
precision highp float;
in vec2 vClipPos;
out vec4 FragColor;
uniform samplerCube uSkybox;
uniform mat4        uInvViewProj;
uniform vec3        uCamPos;
uniform float       uDayFactor;
void main() {
    vec4 worldPos = uInvViewProj * vec4(vClipPos, 1.0, 1.0);
    vec3 dir      = normalize(worldPos.xyz / worldPos.w - uCamPos);
    vec4 tex      = texture(uSkybox, dir);
    FragColor     = vec4(tex.rgb * mix(0.05, 1.0, uDayFactor), tex.a);
}

#type vertex_sky_sphere
#version 300 es
precision highp float;
layout(location=0) in vec2 aPos;
out vec2 vClipPos;
void main() {
    vClipPos    = aPos;
    gl_Position = vec4(aPos, 0.999, 1.0);
}

#type fragment_sky_sphere
#version 300 es
precision highp float;
in vec2 vClipPos;
out vec4 FragColor;
uniform sampler2D uPanorama;
uniform mat4      uInvViewProj;
uniform vec3      uCamPos;
uniform float     uDayFactor;
const float PI = 3.14159265359;
void main() {
    vec4 worldPos = uInvViewProj * vec4(vClipPos, 1.0, 1.0);
    vec3 dir      = normalize(worldPos.xyz / worldPos.w - uCamPos);
    float u = 0.5 + atan(dir.z, dir.x) / (2.0 * PI);
    float v = 0.5 - asin(clamp(dir.y, -1.0, 1.0)) / PI;
    vec4 tex = texture(uPanorama, vec2(u, v));
    FragColor = vec4(tex.rgb * mix(0.05, 1.0, uDayFactor), tex.a);
}