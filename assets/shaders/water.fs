#version 330
in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
uniform vec3 sunDir;
uniform vec3 sunColor;
uniform vec3 ambientSky;
uniform vec3 fogColor;
uniform float fogDensity;
uniform vec3 viewPos;
uniform float time;
uniform int postEnabled;
out vec4 finalColor;
void main()
{
    vec2 p = fragPosition.xz;
    float w1 = sin(p.x*2.3 + time*1.3) + sin(p.y*1.7 - time*1.1);
    float w2 = sin((p.x + p.y)*3.1 + time*2.0) + sin((p.x - p.y)*4.7 - time*2.6);
    vec3 n = normalize(vec3(w1*0.06 + w2*0.03, 1.0, cos(p.x*1.9 - time)*0.05 + w2*0.03));
    vec3 v = normalize(viewPos - fragPosition);
    vec3 h = normalize(v - sunDir);
    float spec = pow(max(dot(n, h), 0.0), 180.0)*3.0;
    float fres = 0.04 + 0.96*pow(1.0 - max(dot(n, v), 0.0), 5.0);
    vec3 deep = vec3(0.02, 0.11, 0.22), shallow = vec3(0.05, 0.32, 0.45);
    vec3 body = mix(deep, shallow, 0.5 + w1*0.12)*(ambientSky*0.9 + sunColor*0.25);
    vec3 sky = ambientSky*1.4 + fogColor*0.3;
    vec3 col = mix(body, sky, fres) + sunColor*spec;
    float dist = length(viewPos - fragPosition);
    float fog = 1.0 - exp(-pow(dist*fogDensity, 2.0));
    col = mix(col, fogColor, clamp(fog, 0.0, 1.0));
    if (postEnabled == 0) col = pow(clamp(col/(col + vec3(0.8))*1.6, 0.0, 1.0), vec3(1.0/2.2));
    finalColor = vec4(col, 0.86);
}
