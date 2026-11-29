#version 330
in vec3 dir;
uniform sampler2D texture0;
uniform sampler2D skyB;
uniform float blend;
uniform vec3 tint;
uniform int postEnabled;
out vec4 finalColor;
const float PI = 3.14159265359;
vec2 equirect(vec3 d)
{
    d = normalize(d);
    return vec2(atan(d.z, d.x)/(2.0*PI) + 0.5, acos(clamp(d.y, -1.0, 1.0))/PI);
}
void main()
{
    vec2 uv = equirect(dir);
    vec3 a = texture(texture0, uv).rgb;
    vec3 b = texture(skyB, uv).rgb;
    vec3 c = mix(a, b, blend)*tint;
    if (postEnabled != 0) c = pow(c, vec3(2.2))*1.15;
    finalColor = vec4(c, 1.0);
}
