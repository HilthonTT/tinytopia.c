#version 330
// Downsample (4 taps) + soft-threshold bright pass for bloom.
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 texel;
uniform float threshold;
out vec4 finalColor;
void main()
{
    vec3 c = texture(texture0, fragTexCoord + texel*vec2(-1.0, -1.0)).rgb
           + texture(texture0, fragTexCoord + texel*vec2( 1.0, -1.0)).rgb
           + texture(texture0, fragTexCoord + texel*vec2(-1.0,  1.0)).rgb
           + texture(texture0, fragTexCoord + texel*vec2( 1.0,  1.0)).rgb;
    c *= 0.25;
    float l = max(c.r, max(c.g, c.b));
    float knee = 0.5;
    float soft = clamp(l - threshold + knee, 0.0, 2.0*knee);
    soft = soft*soft/(4.0*knee + 1e-4);
    float contrib = max(soft, l - threshold)/max(l, 1e-4);
    finalColor = vec4(c*contrib, 1.0);
}
