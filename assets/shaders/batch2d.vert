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
    if (aMarkerHalfSizePixels > 0.0 || aLineHalfWidthPixels > 0.0) {
        vec2 pixelOffset = aMarkerOffset * aMarkerHalfSizePixels;
        if (any(notEqual(aLineDirection, vec3(0.0)))) {
            vec2 edgeOffset = vec2(0.0);
            if (gl_Position.w > 0.0) {
                vec4 edge = uViewProjection * vec4(aLineDirection, 0.0);
                // Local projected tangent; no need to project an endpoint
                // that may lie behind the camera in perspective view.
                vec2 screenDirection = (edge.xy - gl_Position.xy / gl_Position.w * edge.w) *
                                       uViewportPixels;
                float directionLength = length(screenDirection);
                if (directionLength > 0.0001) {
                    vec2 tangent = screenDirection / directionLength;
                    vec2 normal = vec2(-tangent.y, tangent.x);
                    edgeOffset = tangent * pixelOffset.x +
                                 normal * (pixelOffset.y + aLineSide * aLineHalfWidthPixels);
                }
            }
            pixelOffset = edgeOffset;
        }
        gl_Position.xy += pixelOffset * (2.0 / uViewportPixels) * gl_Position.w;
    }
    vColor = uUseColorOverride != 0 ? uColorOverride : aColor;
    if (uUseColorOverride != 0 && aEmphasis >= 1.0) {
        vColor.a = 1.0;
    }
}
