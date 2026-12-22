// SlateX - 2026
// Decal/clothing overlay program — world-space quads from DecalRenderer.
// Same lighting + PCF shadow response as da part program so overlays
// shade identically to da part they sit on

#type vertex
#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aTint;
layout(location = 4) in float aAlpha;
uniform mat4 uViewProj;
uniform mat4 uLightViewProj;
uniform float uShadowTexelWorld;
out vec3 vNormal;
out vec2 vUV;
out vec3 vTint;
out float vAlpha;
out vec4 vLightSpacePos;
void main() {
    vNormal = aNormal;
    vUV     = aUV;
    vTint   = aTint;
    vAlpha  = aAlpha;

    // quads already float 0.02 off da face, keep da acne-clearing push small
    vec3 offsetPos    = aPos + aNormal * max(0.02, uShadowTexelWorld * 1.2);
    vLightSpacePos    = uLightViewProj * vec4(offsetPos, 1.0);
    gl_Position       = uViewProj * vec4(aPos, 1.0);
}

#type fragment
#version 300 es
precision highp float;
in vec3 vNormal;
in vec2 vUV;
in vec3 vTint;
in float vAlpha;
in vec4 vLightSpacePos;
uniform sampler2D uTex;
uniform vec3      uLightDir;
uniform vec3      uLightColor;
uniform vec3      uAmbient;
uniform vec3      uOutdoorAmbient;
uniform float     uBrightness;
uniform sampler2D uShadowMap;
uniform highp sampler2DShadow uShadowMapCmp;
uniform float     uShadowDepthRange;
uniform float     uShadowTexelWorld;
out vec4 FragColor;

// verbatim from default.glsl — 4-tap PCF through da comparison sampler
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
    vec4 tex = texture(uTex, vUV);
    if (tex.a * vAlpha <= 0.003) discard;

    vec3 norm  = normalize(vNormal);
    vec3 light = normalize(-uLightDir);

    float Exposure = ComputeExposure(norm, light);

    float diff    = max(dot(norm, light), 0.0) * Exposure;
    vec3  base    = vTint * tex.rgb;
    vec3  ambient = mix(uAmbient, uOutdoorAmbient, Exposure) * base;
    vec3  diffuse = diff * uLightColor * base * uBrightness;

    FragColor = vec4(ambient + diffuse, tex.a * vAlpha);
}
