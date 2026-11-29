#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
#ifdef SKINNED
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;
#define MAX_BONE_NUM 128
uniform mat4 boneMatrices[MAX_BONE_NUM];
#endif
uniform mat4 mvp;
out vec2 fragTexCoord;
void main()
{
    vec4 pos = vec4(vertexPosition, 1.0);
#ifdef SKINNED
    int b0 = int(vertexBoneIds.x), b1 = int(vertexBoneIds.y), b2 = int(vertexBoneIds.z), b3 = int(vertexBoneIds.w);
    vec4 sp = vertexBoneWeights.x*(boneMatrices[b0]*pos) + vertexBoneWeights.y*(boneMatrices[b1]*pos)
            + vertexBoneWeights.z*(boneMatrices[b2]*pos) + vertexBoneWeights.w*(boneMatrices[b3]*pos);
    float wsum = vertexBoneWeights.x + vertexBoneWeights.y + vertexBoneWeights.z + vertexBoneWeights.w;
    if (wsum > 0.001) pos = vec4(sp.xyz, 1.0);
#endif
    fragTexCoord = vertexTexCoord;
    gl_Position = mvp*pos;
}
