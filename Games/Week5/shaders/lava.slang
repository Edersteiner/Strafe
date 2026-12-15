import strafe;

// Lava that churns: the texture warps in slow waves and its glow pulses.
// It ignores the light, since lava gives off its own.
struct LavaParams {
    [Color] float4 tint = float4(1.0);
    Texture albedo;
    Sampler sampler;
    // How far the texture warps, in repeats.
    float warp = 0.05;
    // How many waves fit in one repeat.
    float waves = 1.5;
    float speed = 1.0;
    // How much the brightness rises and falls.
    float pulse = 0.15;
};

[shader("fragment"), Material("LavaParams")]
float4 fsMain(Surface surface) : SV_Target {
    let m = material<LavaParams>();
    let t = frame().time * m.speed;
    let uv = surface.uv;
    // Each axis waves along the other, which gives the rolling look of Quake's liquids.
    let phase = uv.yx * (m.waves * 6.2831853) + t * float2(1.1, 0.9);
    let warped = uv + m.warp * sin(phase) + float2(0.02, 0.01) * t;
    let glow = 1.0 + m.pulse * sin(t * 1.7 + (uv.x + uv.y) * 4.0);
    return m.albedo.sample(m.sampler, warped) * m.tint * glow;
}
