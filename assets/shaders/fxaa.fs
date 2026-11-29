#version 330
// FXAA 3.11-style (console quality) on the tonemapped image; luma in alpha.
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 texel;
out vec4 finalColor;
void main()
{
    vec2 uv = fragTexCoord;
    float lM = texture(texture0, uv).a;
    float lNW = texture(texture0, uv + vec2(-1.0, -1.0)*texel).a;
    float lNE = texture(texture0, uv + vec2( 1.0, -1.0)*texel).a;
    float lSW = texture(texture0, uv + vec2(-1.0,  1.0)*texel).a;
    float lSE = texture(texture0, uv + vec2( 1.0,  1.0)*texel).a;
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.04, lMax*0.12)) { finalColor = vec4(texture(texture0, uv).rgb, 1.0); return; }
    vec2 dir;
    dir.x = -((lNW + lNE) - (lSW + lSE));
    dir.y =  ((lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE)*0.03125, 1.0/128.0);
    float rcp = 1.0/(min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir*rcp, vec2(-8.0), vec2(8.0))*texel;
    vec3 a = 0.5*(texture(texture0, uv + dir*(1.0/3.0 - 0.5)).rgb + texture(texture0, uv + dir*(2.0/3.0 - 0.5)).rgb);
    vec3 b = a*0.5 + 0.25*(texture(texture0, uv - dir*0.5).rgb + texture(texture0, uv + dir*0.5).rgb);
    float lB = dot(b, vec3(0.299, 0.587, 0.114));
    finalColor = vec4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
