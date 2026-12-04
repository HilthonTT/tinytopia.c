#version 330
// Linear-space lighting. Output is HDR linear colour; tonemapping and gamma
// happen in the post-process pass (or here when postEnabled == 0).
in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
in vec3 objOrigin;
uniform sampler2D texture0;
uniform sampler2DShadow shadowMap;
uniform mat4 lightVP;
uniform vec4 colDiffuse;
uniform vec3 sunDir;          // direction light travels
uniform vec3 sunColor;        // linear, may exceed 1
uniform vec3 ambientSky;
uniform vec3 ambientGround;
uniform vec3 fogColor;
uniform float fogDensity;
uniform vec3 viewPos;
uniform float shadowStrength;
uniform float shadowTexel;
uniform vec3 emissive;
uniform float windowGlow;     // 0 by day, 1 at night
uniform int postEnabled;
#define MAX_LIGHTS 32
uniform int lightCount;
uniform vec4 lightPosRadius[MAX_LIGHTS];
uniform vec3 lightColor[MAX_LIGHTS];
out vec4 finalColor;

const vec2 POISSON[12] = vec2[](
    vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457), vec2(-0.203,  0.621),
    vec2( 0.962, -0.195), vec2( 0.473, -0.480), vec2( 0.519,  0.767), vec2( 0.185, -0.893),
    vec2( 0.507,  0.064), vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));

float Hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233)))*43758.5453); }

float ShadowFactor(vec3 n, float ndl)
{
    // normal offset reduces acne without peter-panning
    vec3 wp = fragPosition + n*(0.035 + 0.05*(1.0 - ndl));
    vec4 lp = lightVP*vec4(wp, 1.0);
    vec3 p = lp.xyz/lp.w*0.5 + 0.5;
    if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0 || p.z >= 1.0) return 1.0;
    float bias = 0.0007;
    // rotate the kernel per shadow-map texel, not per screen pixel: the noise
    // then sticks to the world instead of crawling over it as the camera moves
    float ang = Hash(floor(p.xy/shadowTexel))*6.2831853;
    float s = sin(ang), c = cos(ang);
    mat2 rot = mat2(c, -s, s, c);
    float radius = 1.8*shadowTexel;
    float lit = 0.0;
    for (int i = 0; i < 12; i++)
        lit += texture(shadowMap, vec3(p.xy + rot*POISSON[i]*radius, p.z - bias));
    lit /= 12.0;
    // fade out toward the edge of the shadow map
    vec2 e = smoothstep(vec2(0.0), vec2(0.06), p.xy)*smoothstep(vec2(0.0), vec2(0.06), 1.0 - p.xy);
    return mix(1.0, lit, e.x*e.y);
}

void main()
{
    vec4 tex = texture(texture0, fragTexCoord);
    vec4 srgb = tex*colDiffuse*fragColor;
    if (srgb.a < 0.05) discard;
    vec3 albedo = pow(srgb.rgb, vec3(2.2));
    vec3 n = normalize(fragNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 L = -sunDir;
    vec3 V = normalize(viewPos - fragPosition);
    float ndl = max(dot(n, L), 0.0);
    // facing away from the sun past the diffuse wrap, diff and spec are both 0,
    // so the shadow term cannot change the result: skip the 12 shadow taps
    float sh = 1.0;
    if (shadowStrength > 0.0 && dot(n, L) > -0.15)
        sh = mix(1.0, ShadowFactor(n, ndl), shadowStrength);

    // cheap ambient occlusion: darken the base of walls and the undersides of things
    float height = fragPosition.y;
    float wallAO = mix(0.55, 1.0, smoothstep(0.0, 0.22, height));
    float ao = mix(1.0, wallAO, 1.0 - abs(n.y));
    ao *= mix(0.75, 1.0, n.y*0.5 + 0.5);

    vec3 ambient = mix(ambientGround, ambientSky, n.y*0.5 + 0.5)*ao;
    // wrapped diffuse keeps the low-poly shapes readable on the shadow side
    float diff = max((dot(n, L) + 0.15)/1.15, 0.0);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(n, H), 0.0), 48.0)*0.25*ndl;
    float fres = pow(1.0 - max(dot(n, V), 0.0), 4.0);

    vec3 light = ambient + sunColor*(diff*sh) ;
    vec3 col = albedo*light + sunColor*spec*sh + ambientSky*fres*0.12*ao;

    for (int i = 0; i < MAX_LIGHTS; i++)
    {
        if (i >= lightCount) break;
        vec3 d = lightPosRadius[i].xyz - fragPosition;
        float dist = length(d);
        float r = lightPosRadius[i].w;
        float att = clamp(1.0 - (dist*dist)/(r*r), 0.0, 1.0);
        att = att*att/(1.0 + dist*dist*2.0);
        float nd = max(dot(n, d/max(dist, 0.001)), 0.0)*0.8 + 0.2;
        col += albedo*lightColor[i]*att*nd*3.0;
    }

#ifndef SKINNED
    // lit windows at night: the pale-blue glass colour of the city kits
    if (windowGlow > 0.0 && abs(n.y) < 0.3)
    {
        float lum = dot(srgb.rgb, vec3(0.299, 0.587, 0.114));
        float glass = step(0.62, lum)*step(0.12, srgb.b - srgb.r)*step(srgb.r, srgb.g)*step(0.8, srgb.b);
        float on = step(0.35, Hash(floor(objOrigin.xz*3.7) + floor(fragPosition.y*6.0)));
        col += glass*on*windowGlow*vec3(2.4, 1.6, 0.8);
    }
#endif

    col += emissive*4.0;
    float dist = length(viewPos - fragPosition);
    float fog = 1.0 - exp(-pow(dist*fogDensity, 2.0));
    col = mix(col, fogColor, clamp(fog, 0.0, 1.0));
    if (postEnabled == 0)
    {
        col = col/(col + vec3(0.8))*1.6;         // simple tonemap fallback
        col = pow(clamp(col, 0.0, 1.0), vec3(1.0/2.2));
    }
    finalColor = vec4(col, srgb.a);
}
