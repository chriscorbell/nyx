// App-icon thumbnail filter (WGSL port of shaders/app_icon.metal / app_icon.hlsl).
// The mark comes from its 512 px PNG (the opaque icon occupies 412 of them).
// The dispatch flag bit (IMAGE_ICON_THUMB) is interpolated directly from
// src/app_icon.blood by src/hud/shaders_wgsl.blood so this file stays in sync with ImageInst.flags.
// Only called from image_fs (image_pl, group 0 + group 1), so image_tex / image_samp stay scoped
// to the image pipeline.

fn hex_mark_sample(uv: vec2<f32>) -> vec4<f32> {
    // image_samp uses clamp-to-edge; guard [0, 1] explicitly to match MSL address::clamp_to_zero
    // (and reject NaN UVs). textureSampleLevel stays valid in non-uniform control flow.
    // pkg/ui/linux uploads straight-alpha sRGB texels (RGBA8UnormSrgb), read back linear here.
    if (all(uv >= vec2<f32>(0.0)) && all(uv <= vec2<f32>(1.0))) {
        let c = textureSampleLevel(image_tex, image_samp, uv, 0.0);
        return vec4<f32>(c.rgb * c.a, c.a);
    }
    return vec4<f32>(0.0);
}

// The full-size texture has to read at 16-40 pt. Integrate across a screen pixel in
// linear light so the thin rails survive the reduction. Callers compute dx = dpdx(uv) and
// dy = dpdy(uv) in uniform control flow before any clip discard or flag branch.
fn hex_mark_small(uv: vec2<f32>, dx: vec2<f32>, dy: vec2<f32>) -> vec4<f32> {
    var c = vec4<f32>(0.0);
    for (var i = 0; i < 4; i = i + 1) {
        for (var j = 0; j < 4; j = j + 1) {
            c = c + hex_mark_sample(uv + ((f32(i) - 1.5) * dx + (f32(j) - 1.5) * dy) * 0.25);
        }
    }
    return c * 0.0625;
}
