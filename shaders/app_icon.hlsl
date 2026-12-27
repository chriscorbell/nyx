// App-icon thumbnail filter (D3D12 SM 5.1 / SM 6.0 port of shaders/app_icon.metal).
// The mark comes from its 512 px PNG (the opaque icon occupies 412 of them).
// The dispatch flag bit (IMAGE_ICON_THUMB) is interpolated directly from
// src/app_icon.blood by src/hud/shaders.blood so this file stays in sync with ImageInst.flags.

float4 hex_mark_sample(Texture2D<float4> art, float2 uv) {
    // Static sampler s1 (image_samp) uses CLAMP; guard [0, 1] explicitly to match MSL
    // address::clamp_to_zero (and reject NaN UVs). SampleLevel stays valid in varying branches.
    float4 out_col = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (all(uv >= 0.0f) && all(uv <= 1.0f)) {
        float4 c = art.SampleLevel(image_samp, uv, 0.0f);
        out_col = ((image_flags & 1u) != 0u) ? c : float4(c.rgb * c.a, c.a);
    }
    return out_col;
}

// The full-size texture has to read at 16-40 pt. Integrate across a screen pixel in
// linear light so the thin rails survive the reduction. Callers compute dx = ddx(uv) and
// dy = ddy(uv) in uniform control flow before any clip discard or flag branch.
float4 hex_mark_small(Texture2D<float4> art, float2 uv, float2 dx, float2 dy) {
    float4 c = float4(0.0f, 0.0f, 0.0f, 0.0f);
    [unroll]
    for (int i = 0; i < 4; ++i) {
        [unroll]
        for (int j = 0; j < 4; ++j) {
            c += hex_mark_sample(art, uv + (((float)i - 1.5f) * dx + ((float)j - 1.5f) * dy) * 0.25f);
        }
    }
    return c * 0.0625f;
}
