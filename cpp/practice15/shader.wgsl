@group(0) @binding(0) var fontTexture: texture_2d<f32>;
@group(0) @binding(1) var linearSampler: sampler;

struct Immediates {
    transform: mat4x4f,
    sdfScale: f32,
}

var<immediate> immediates: Immediates;

struct VertexIn {
    @location(0) position: vec2f,
    @location(1) texcoord: vec2f,
}

struct VertexOut {
    @builtin(position) clipPosition: vec4f,
    @location(0) texcoord: vec2f,
}

@vertex
fn vertexMain(in: VertexIn) -> VertexOut {
    return VertexOut(
        immediates.transform * vec4f(in.position, 0.0, 1.0),
        in.texcoord
    );
}

fn median(v: vec3f) -> f32 {
    return max(
        min(v.r, v.g),
        min(max(v.r, v.g), v.b)
    );
}

@fragment
fn fragmentMain(in: VertexOut) -> @location(0) vec4f {
    let msdf = textureSample(fontTexture, linearSampler, in.texcoord).rgb;
    let distance = immediates.sdfScale * (median(msdf) - 0.5);
    let gradient = vec2f(dpdx(distance), dpdy(distance));
    let edgeWidth = max(length(gradient) / sqrt(2.0), 1e-6);

    let outlineWidth = 0.8;
    let outlineColor = vec3f(1.0, 0.92, 0.0);
    let outline = smoothstep(-edgeWidth, edgeWidth, distance + outlineWidth);
    let fill = smoothstep(-edgeWidth, edgeWidth, distance);
    return vec4f(outlineColor * (1.0 - fill), outline);
}
