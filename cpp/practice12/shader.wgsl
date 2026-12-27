struct CameraUniforms {
    viewProjection: mat4x4f,
    position: vec3f,
}

struct VolumeUniforms {
    bboxMin: vec3f,
    bboxMax: vec3f,
    lightDirection: vec3f,
    lightIntensity: vec3f,
}

struct VertexIn {
    @location(0) position: vec3f,
}

struct VertexOut {
    @builtin(position) clipPosition: vec4f,
    @location(0) position: vec3f,
}

@group(0) @binding(0) var<uniform> camera: CameraUniforms;
@group(0) @binding(1) var<uniform> volume: VolumeUniforms;
@group(0) @binding(2) var cloudTexture: texture_3d<f32>;
@group(0) @binding(3) var cloudSampler: sampler;

@vertex
fn vertexMain(in: VertexIn) -> VertexOut {
    let position = volume.bboxMin + in.position * (volume.bboxMax - volume.bboxMin);
    return VertexOut(
        camera.viewProjection * vec4f(position, 1.0),
        position
    );
}

fn min3(value: vec3f) -> f32 {
    return min(value.x, min(value.y, value.z));
}

fn max3(value: vec3f) -> f32 {
    return max(value.x, max(value.y, value.z));
}

fn intersectBBox(origin: vec3f, direction: vec3f) -> vec2f {
    let t0 = (volume.bboxMin - origin) / direction;
    let t1 = (volume.bboxMax - origin) / direction;

    let tmin = min(t0, t1);
    let tmax = max(t0, t1);

    return vec2f(max3(tmin), min3(tmax));
}

const PI = 3.141592653589793;
const showRayLength = false;
const showMidpointDensity = false;
const absorption = 1.0;
const steps = 64;

fn density(p: vec3f) -> f32 {
    let uvw = (p - volume.bboxMin) / (volume.bboxMax - volume.bboxMin);
    return textureSampleLevel(cloudTexture, cloudSampler, uvw, 0.0).r;
}

@fragment
fn fragmentMain(in: VertexOut) -> @location(0) vec4f {
    let direction = normalize(in.position - camera.position);
    let hit = intersectBBox(camera.position, direction);
    let tMin = max(hit.x, 0.0);
    let rayLength = hit.y - tMin;

    if showRayLength {
        return vec4f(vec3f(rayLength / 4.0), 1.0);
    }

    if showMidpointDensity {
        let midpoint = camera.position + direction * ((tMin + hit.y) / 2.0);
        return vec4f(vec3f(density(midpoint)), 1.0);
    }

    let dt = rayLength / f32(steps);
    var opticalDepth = 0.0;
    for (var i = 0; i < steps; i++) {
        let t = tMin + (f32(i) + 0.5) * dt;
        let p = camera.position + t * direction;
        opticalDepth += absorption * density(p) * dt;
    }

    let opacity = 1.0 - exp(-opticalDepth);
    return vec4f(0.25, 0.0, 0.25, opacity);
}
