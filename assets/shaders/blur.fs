#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 direction;   // texel-sized step
out vec4 finalColor;
void main()
{
    vec3 c = texture(texture0, fragTexCoord).rgb*0.227027;
    c += texture(texture0, fragTexCoord + direction*1.3846154).rgb*0.3162162;
    c += texture(texture0, fragTexCoord - direction*1.3846154).rgb*0.3162162;
    c += texture(texture0, fragTexCoord + direction*3.2307692).rgb*0.0702703;
    c += texture(texture0, fragTexCoord - direction*3.2307692).rgb*0.0702703;
    finalColor = vec4(c, 1.0);
}
