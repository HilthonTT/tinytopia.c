#version 330
// HDR -> LDR: bloom, exposure, ACES filmic tonemap, grading, vignette, gamma.
in vec2 fragTexCoord;
uniform sampler2D texture0;   // HDR scene
uniform sampler2D bloomTex;
uniform float exposure;
uniform float bloomStrength;
uniform float saturation;
uniform float contrast;
uniform vec3 tintShadows;
uniform vec3 tintHighlights;
uniform float vignette;
out vec4 finalColor;

vec3 ACES(vec3 x)
{
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x*(a*x + b))/(x*(c*x + d) + e), 0.0, 1.0);
}

void main()
{
    vec3 hdr = texture(texture0, fragTexCoord).rgb;
    vec3 bloom = texture(bloomTex, fragTexCoord).rgb;
    hdr += bloom*bloomStrength;
    vec3 c = ACES(hdr*exposure);
    // split toning
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c *= mix(tintShadows, tintHighlights, smoothstep(0.05, 0.7, l));
    // saturation & contrast (in linear space, around mid grey)
    l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, saturation);
    c = max(vec3(0.0), (c - 0.18)*contrast + 0.18);
    c = c*c*(3.0 - 2.0*c)*0.25 + c*0.75;   // gentle S-curve
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0/2.2));
    // vignette
    vec2 q = fragTexCoord - 0.5;
    c *= 1.0 - vignette*dot(q, q)*1.6;
    // luma in alpha for FXAA
    finalColor = vec4(c, dot(c, vec3(0.299, 0.587, 0.114)));
}
