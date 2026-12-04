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
    vec4 w = vertexBoneWeights;
    float wsum = w.x + w.y + w.z + w.w;
    if (wsum > 0.001)
    {
        // blend the bone matrices once, then transform position and normal with
        // the result; dividing by wsum keeps slightly-off exported weights from
        // shrinking the mesh. Normals use the bone matrix directly, which is
        // correct as long as bones carry no non-uniform scale.
        w /= wsum;
        int b0 = int(vertexBoneIds.x), b1 = int(vertexBoneIds.y), b2 = int(vertexBoneIds.z), b3 = int(vertexBoneIds.w);
        mat4 skin = w.x*boneMatrices[b0] + w.y*boneMatrices[b1] + w.z*boneMatrices[b2] + w.w*boneMatrices[b3];
        pos = vec4((skin*pos).xyz, 1.0);
        nrm = vec4(mat3(skin)*nrm.xyz, 0.0);
    }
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
