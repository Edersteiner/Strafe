import strafe;
import gizmos.common;

static const float2 kCorners[6] = {
    float2(-1.0, -1.0), float2(-1.0, 1.0), float2(1.0, 1.0), float2(-1.0, -1.0), float2(1.0, 1.0), float2(1.0, -1.0),
};

// Six vertices for each point, a quad around it with a round dot inside.
[shader("vertex")]
GizmoFragment vsMain(uint vertex_id : SV_VulkanVertexID) {
    let vertex = gizmoVertex(vertex_id / 6);
    let corner = kCorners[vertex_id % 6];
    let clip = mul(frame().view_projection, float4(vertex.position_size.xyz, 1.0));

    GizmoFragment output;
    if (nearDistance(clip) < 0.0) {
        output.position = kCulled;
        return output;
    }
    let size = max(vertex.position_size.w, 1.0);
    // A pixel more on each side, for the edge to fade over.
    let half_width = size * 0.5 + 1.0;
    output.position = biasDepth(offsetPixels(clip, corner * half_width));
    output.color = gizmoColor(vertex.color);
    output.edge = corner * half_width;
    output.half_size = size * 0.5;
    return output;
}

[shader("fragment"), Blend("alpha"), Cull("none"), Depth("test")]
float4 fsMain(GizmoFragment fragment) : SV_Target {
    return shadeGizmo(fragment);
}
