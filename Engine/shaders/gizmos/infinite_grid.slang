import strafe;
import gizmos.common;

// Must match InfiniteGridParams in gizmo_batches.cpp (scalar layout).
struct GridParams {
    float4 color;       // sRGB
    float4 major_color; // sRGB
    float height;
    float cell_size;
    float major_every;
    float fade_distance;
    uint axes;
}

// The renderer passes the parameters where a draw's material would go.
GridParams gridParams() {
    return *(GridParams*)g_draw.material;
}

struct GridFragment {
    float4 position : SV_Position;
    float3 world_position : TEXCOORD0;
}

static const float2 kCorners[6] = {
    float2(-1.0, -1.0), float2(1.0, -1.0), float2(1.0, 1.0), float2(-1.0, -1.0), float2(1.0, 1.0), float2(-1.0, 1.0),
};

static const float3 kXAxisColor = float3(0.9, 0.2, 0.2);
static const float3 kZAxisColor = float3(0.25, 0.4, 1.0);

// A square on the plane under the camera, reaching as far as the grid fades.
[shader("vertex")]
GridFragment vsMain(uint vertex_id : SV_VulkanVertexID) {
    let params = gridParams();
    let camera = frame().camera_position;
    let corner = kCorners[vertex_id] * params.fade_distance;
    let world_position = float3(camera.x + corner.x, params.height, camera.z + corner.y);

    GridFragment output;
    // Biased like the other gizmos, so it shows on floors at its height.
    output.position = biasDepth(mul(frame().view_projection, float4(world_position, 1.0)));
    output.world_position = world_position;
    return output;
}

// How much of a pixel the lines at every whole coord cover, one pixel wide.
// Lines closer together than a few pixels fade, so the distance doesn't
// shimmer.
float lineCoverage(float2 coord) {
    let per_pixel = max(fwidth(coord), float2(1e-6));
    let pixels_to_line = abs(frac(coord - 0.5) - 0.5) / per_pixel;
    let coverage = 1.0 - saturate(pixels_to_line);
    let spacing = 1.0 / per_pixel;
    let crowding = saturate((spacing - 2.0) / 6.0);
    return max(coverage.x * crowding.x, coverage.y * crowding.y);
}

// How much of a pixel the line where value is zero covers, two pixels wide.
float axisCoverage(float value) {
    return 1.0 - saturate(abs(value) / max(fwidth(value), 1e-6) - 0.5);
}

[shader("fragment"), Blend("alpha"), Cull("none"), Depth("test")]
float4 fsMain(GridFragment fragment) : SV_Target {
    let params = gridParams();
    let plane = fragment.world_position.xz;
    let cells = plane / params.cell_size;

    var color = float4(srgbToLinear(params.color.rgb), params.color.a * lineCoverage(cells));
    let major_alpha = params.major_color.a * lineCoverage(cells / params.major_every);
    if (major_alpha > color.a) {
        color = float4(srgbToLinear(params.major_color.rgb), major_alpha);
    }
    if (params.axes != 0) {
        // The X axis runs where z is zero, and the Z axis where x is.
        let x_axis = axisCoverage(plane.y);
        let z_axis = axisCoverage(plane.x);
        if (x_axis > color.a) {
            color = float4(kXAxisColor, x_axis);
        }
        if (z_axis > color.a) {
            color = float4(kZAxisColor, z_axis);
        }
    }

    let distance = length(plane - frame().camera_position.xz);
    color.a *= 1.0 - smoothstep(params.fade_distance * 0.4, params.fade_distance, distance);
    if (color.a <= 0.001) {
        discard;
    }
    return color;
}
