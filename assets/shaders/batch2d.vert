#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;

uniform mat4 uViewProjection;
uniform vec4 uColorOverride;
uniform int uUseColorOverride;
uniform int uFlattenDepth;

out vec4 vColor;

void main() {
    vec3 position = aPosition;
    if (uFlattenDepth != 0) {
        position.z = 0.0;
    }
    gl_Position = uViewProjection * vec4(position, 1.0);
    vColor = uUseColorOverride != 0 ? uColorOverride : aColor;
}
