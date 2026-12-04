import strafe;

// Must match Im3d::VertexData (scalar layout, 20 bytes).
struct GizmoVertex {
    float4 position_size; // xyz is the position, w the thickness in pixels
    uint color;           // RGBA8 sRGB, red in the highest byte
}

struct GizmoFragment {
    float4 position : SV_Position;
    float4 color : COLOR0;
    // Pixels from the middle of the line or point, and the half thickness
    // the edge fades out at.
    float2 edge : TEXCOORD0;
    float half_size : TEXCOORD1;
}

// The renderer passes the gizmo vertices where a mesh's would go.
GizmoVertex gizmoVertex(uint index) {
    return ((GizmoVertex*)g_draw.vertices)[index];
}

float4 gizmoColor(uint packed) {
    let srgb = float4(
        float((packed >> 24) & 0xFF), float((packed >> 16) & 0xFF), float((packed >> 8) & 0xFF), float(packed & 0xFF));
    let color = srgb / 255.0;
    return float4(srgbToLinear(color.rgb), color.a);
}

// How far in front of the near plane, negative behind it. Both projections
// put the near plane at depth 1 (reverse-Z), where z equals w.
float nearDistance(float4 clip) {
    return clip.w - clip.z;
}

// Moves a clip space position by pixels on the screen.
float4 offsetPixels(float4 clip, float2 pixels) {
    let viewport = frame().viewport_size;
    return float4(clip.xy + pixels / (viewport * 0.5) * clip.w, clip.zw);
}

// Pulls a clip space position this fraction of its depth towards the camera,
// so gizmos on a surface show rather than fight it. Reverse-Z, so a larger
// depth is nearer.
static const float kDepthBias = 1e-4;

float4 biasDepth(float4 clip) {
    return float4(clip.xy, clip.z * (1.0 + kDepthBias), clip.w);
}

// Outside the clip volume, so the rasterizer drops the triangle.
static const float4 kCulled = float4(2.0, 2.0, 2.0, 1.0);

float4 shadeGizmo(GizmoFragment fragment) {
    let coverage = saturate(fragment.half_size + 0.5 - length(fragment.edge));
    return float4(fragment.color.rgb, fragment.color.a * coverage);
}
