import strafe;

struct BrushParams {
    [Color] float4 tint = float4(1.0);
    Texture albedo;
    Sampler sampler;
    // Metres of world covered by one repeat of the texture, across and down.
    float2 size = float2(2.0);
};

// A brush is a cube scaled to its box, so its own texture coordinates would
// stretch one copy of the texture over each face. The texture is projected
// from world space instead, along the axis the face points most along, the
// way Quake maps are textured, so it tiles at the same size on every brush.
[shader("fragment"), Material("BrushParams"), Blend("opaque")]
float4 fsMain(Surface surface) : SV_Target {
    let m = material<BrushParams>();
    let n = abs(surface.world_normal);
    let p = surface.world_position;
    // Walls run the texture down as the world goes up, so it stands upright.
    float2 uv;
    if (n.y >= n.x && n.y >= n.z) {
        uv = p.xz;
    } else if (n.x >= n.z) {
        uv = float2(p.z, -p.y);
    } else {
        uv = float2(p.x, -p.y);
    }
    let albedo = m.albedo.sample(m.sampler, uv / m.size) * m.tint;
    return float4(lambert(surface, albedo.rgb), 1.0);
}
