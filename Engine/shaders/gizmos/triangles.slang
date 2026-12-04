import strafe;
import gizmos.common;

[shader("vertex")]
GizmoFragment vsMain(uint vertex_id : SV_VulkanVertexID) {
    let vertex = gizmoVertex(vertex_id);
    GizmoFragment output;
    output.position = biasDepth(mul(frame().view_projection, float4(vertex.position_size.xyz, 1.0)));
    output.color = gizmoColor(vertex.color);
    output.edge = float2(0.0);
    // Wide enough that nothing fades.
    output.half_size = 1.0;
    return output;
}

[shader("fragment"), Blend("alpha"), Cull("none"), Depth("test")]
float4 fsMain(GizmoFragment fragment) : SV_Target {
    return shadeGizmo(fragment);
}
