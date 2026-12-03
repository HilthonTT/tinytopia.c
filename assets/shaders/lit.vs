#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec2 vertexTexCoord2;     // baked meshes: xz origin of the instance
#ifdef SKINNED
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;
#define MAX_BONE_NUM 128
uniform mat4 boneMatrices[MAX_BONE_NUM];
#endif
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;     // transpose(inverse(matModel)), set by raylib
uniform int baked;          // 1 while drawing static-batched chunks
out vec3 fragPosition;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 objOrigin;
void main()
{
    vec4 pos = vec4(vertexPosition, 1.0);
    vec4 nrm = vec4(vertexNormal, 0.0);
#ifdef SKINNED
    int b0 = int(vertexBoneIds.x), b1 = int(vertexBoneIds.y), b2 = int(vertexBoneIds.z), b3 = int(vertexBoneIds.w);
    vec4 sp = vertexBoneWeights.x*(boneMatrices[b0]*pos) + vertexBoneWeights.y*(boneMatrices[b1]*pos)
            + vertexBoneWeights.z*(boneMatrices[b2]*pos) + vertexBoneWeights.w*(boneMatrices[b3]*pos);
    vec4 sn = vertexBoneWeights.x*(boneMatrices[b0]*nrm) + vertexBoneWeights.y*(boneMatrices[b1]*nrm)
            + vertexBoneWeights.z*(boneMatrices[b2]*nrm) + vertexBoneWeights.w*(boneMatrices[b3]*nrm);
    float wsum = vertexBoneWeights.x + vertexBoneWeights.y + vertexBoneWeights.z + vertexBoneWeights.w;
    if (wsum > 0.001) { pos = vec4(sp.xyz, 1.0); nrm = vec4(sn.xyz, 0.0); }
#endif
    vec4 world = matModel*pos;
    fragPosition = world.xyz;
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(mat3(matNormal)*nrm.xyz);
    objOrigin = baked == 1 ? vec3(vertexTexCoord2.x, 0.0, vertexTexCoord2.y)
                           : (matModel*vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    gl_Position = mvp*pos;
}
