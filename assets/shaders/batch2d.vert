#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec2 aMarkerOffset;
layout(location = 3) in float aMarkerHalfSizePixels;
layout(location = 4) in float aEmphasis;
layout(location = 5) in vec3 aLineDirection;
layout(location = 6) in float aLineSide;
layout(location = 7) in float aLineHalfWidthPixels;

uniform mat4 uViewProjection;
uniform vec4 uColorOverride;
uniform int uUseColorOverride;
uniform int uFlattenDepth;
uniform vec2 uViewportPixels;

out vec4 vColor;

void main() {
    vec3 position = aPosition;
    if (uFlattenDepth != 0) {
        position.z = 0.0;
    }
    gl_Position = uViewProjection * vec4(position, 1.0);
    if (aMarkerHalfSizePixels > 0.0) {
        vec2 pixelOffset =
            aMarkerOffset * aMarkerHalfSizePixels * 2.0 / uViewportPixels;
        gl_Position.xy += pixelOffset * gl_Position.w;
    }
    if (aLineHalfWidthPixels > 0.0) {
        vec4 directionClip =
            uViewProjection * vec4(position + aLineDirection, 1.0);
        vec2 screenDirection =
            (directionClip.xy / directionClip.w - gl_Position.xy / gl_Position.w) *
            uViewportPixels * 0.5;
        float directionLength = length(screenDirection);
        if (directionLength > 0.0001) {
            vec2 normal =
                vec2(-screenDirection.y, screenDirection.x) / directionLength;
            vec2 pixelOffset =
                normal * aLineSide * aLineHalfWidthPixels * 2.0 / uViewportPixels;
            gl_Position.xy += pixelOffset * gl_Position.w;
        }
    }
    vColor = uUseColorOverride != 0 ? uColorOverride : aColor;
    if (uUseColorOverride != 0 && aEmphasis >= 1.0) {
        vColor.a = 1.0;
    }
}
