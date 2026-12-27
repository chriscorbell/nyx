// The app mark, read from its 512 px PNG (the opaque icon occupies 412 of them).
static inline float4 hex_mark_sample(texture2d<float> art, float2 uv) {
    constexpr sampler s(filter::linear, address::clamp_to_zero);
    float4 c = art.sample(s, uv);
    return float4(c.rgb * c.a, c.a);
}

// The full-size texture has to read at 16–40 pt. Integrate across
// a screen pixel in linear light so the thin rails survive the reduction.
static inline float4 hex_mark_small(texture2d<float> art, float2 uv) {
    float2 dx = dfdx(uv), dy = dfdy(uv);
    float4 c = 0.f;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            c += hex_mark_sample(art, uv + ((i - 1.5f)*dx + (j - 1.5f)*dy)*.25f);
        }
    }
    return c * .0625f;
}
