import strafe;
import gizmos.common;

// The two triangles of a segment's quad, as (end, side): end 0 is the first
// vertex and 1 the second, side -1 and 1 the two edges.
static const float2 kCorners[6] = {
    float2(0.0, -1.0), float2(0.0, 1.0), float2(1.0, 1.0), float2(0.0, -1.0), float2(1.0, 1.0), float2(1.0, -1.0),
};

// Six vertices for each segment, which is two of Im3d's vertices.
[shader("vertex")]
GizmoFragment vsMain(uint vertex_id : SV_VulkanVertexID) {
    let a = gizmoVertex(vertex_id / 6 * 2);
    let b = gizmoVertex(vertex_id / 6 * 2 + 1);
    let corner = kCorners[vertex_id % 6];
    let view_projection = frame().view_projection;
    var clip_a = mul(view_projection, float4(a.position_size.xyz, 1.0));
    var clip_b = mul(view_projection, float4(b.position_size.xyz, 1.0));

    GizmoFragment output;
    // A segment crossing the near plane is cut at it, since the divide by w
    // flips whatever is behind the camera.
    let distance_a = nearDistance(clip_a);
    let distance_b = nearDistance(clip_b);
    if (distance_a < 0.0 && distance_b < 0.0) {
        output.position = kCulled;
        return output;
    }
    if (distance_a < 0.0) {
        clip_a = lerp(clip_a, clip_b, distance_a / (distance_a - distance_b));
    } else if (distance_b < 0.0) {
        clip_b = lerp(clip_b, clip_a, distance_b / (distance_b - distance_a));
    }

    let viewport = frame().viewport_size;
    let screen_a = clip_a.xy / clip_a.w * viewport * 0.5;
    let screen_b = clip_b.xy / clip_b.w * viewport * 0.5;
    let along = screen_b - screen_a;
    let direction = length(along) > 1e-4 ? normalize(along) : float2(1.0, 0.0);
    let across = float2(-direction.y, direction.x);

    let at_b = corner.x > 0.5;
    let vertex = at_b ? b : a;
    // Thinner than a pixel draws a pixel wide, and fainter instead.
    let thickness = max(vertex.position_size.w, 1.0);
    // A pixel more on each side, for the edge to fade over.
    let half_width = thickness * 0.5 + 1.0;
    output.position = biasDepth(offsetPixels(at_b ? clip_b : clip_a, across * corner.y * half_width));
    output.color = gizmoColor(vertex.color);
    output.color.a *= min(vertex.position_size.w, 1.0);
    output.edge = float2(corner.y * half_width, 0.0);
    output.half_size = thickness * 0.5;
    return output;
}

[shader("fragment"), Blend("alpha"), Cull("none"), Depth("test")]
float4 fsMain(GizmoFragment fragment) : SV_Target {
    return shadeGizmo(fragment);
}
