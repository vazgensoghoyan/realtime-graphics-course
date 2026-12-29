@group(0) @binding(0) var fontTexture: texture_2d<f32>;
@group(0) @binding(1) var linearSampler: sampler;

var<immediate> transform: mat4x4f;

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
        transform * vec4f(in.position, 0.0, 1.0),
        in.texcoord
    );
}

@fragment
fn fragmentMain(in: VertexOut) -> @location(0) vec4f {
    return vec4f(in.texcoord, 0.0, 1.0);
}
