struct VertexIn {
    @builtin(vertex_index) vertexIndex: u32,
    @location(0) position: vec3f,
    @location(1) size: f32,
    @location(2) rotation: f32,
}

struct VertexOut {
    @builtin(position) position: vec4f,
    @location(0) texcoord: vec2f,
}

struct Camera {
    viewProjection: mat4x4f,
    position: vec3f,
}

@group(0) @binding(0) var<uniform> camera: Camera;
@group(0) @binding(1) var particleTexture: texture_2d<f32>;
@group(0) @binding(2) var particleSampler: sampler;

const QUAD_VERTICES = array<vec2f, 6>(
    vec2f(-1.0, -1.0),
    vec2f( 1.0, -1.0),
    vec2f(-1.0,  1.0),
    vec2f(-1.0,  1.0),
    vec2f( 1.0, -1.0),
    vec2f( 1.0,  1.0),
);

@vertex
fn vertexMain(in: VertexIn) -> VertexOut {
    let localZ = normalize(camera.position - in.position);
    let localX = normalize(cross(vec3f(0.0, 1.0, 0.0), localZ));
    let localY = cross(localZ, localX);

    let corner = QUAD_VERTICES[in.vertexIndex];

    let c = cos(in.rotation);
    let s = sin(in.rotation);
    let rotated = vec2f(
        c * corner.x - s * corner.y,
        s * corner.x + c * corner.y
    );

    let offset = rotated.x * localX + rotated.y * localY;
    let position = in.position + in.size * offset;

    return VertexOut(
        camera.viewProjection * vec4f(position, 1.0),
        corner * 0.5 + vec2f(0.5)
    );
}

@fragment
fn fragmentMain() -> @location(0) vec4f {
    return vec4f(1.0, 1.0, 1.0, 1.0);
}
