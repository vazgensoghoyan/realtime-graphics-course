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
@group(0) @binding(4) var blueNoise: texture_2d<f32>;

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
const absorption = vec3f(0.0);
const scattering = vec3f(5.0, 10.0, 15.0);
const extinction = absorption + scattering;
const steps = 64;
const lightSteps = 16;

fn density(p: vec3f) -> f32 {
    let uvw = (p - volume.bboxMin) / (volume.bboxMax - volume.bboxMin);
    return textureSampleLevel(cloudTexture, cloudSampler, uvw, 0.0).r;
}

fn lightOpticalDepth(p: vec3f) -> vec3f {
    let hit = intersectBBox(p, volume.lightDirection);
    let tMin = max(hit.x, 0.0);
    let dt = (hit.y - tMin) / f32(lightSteps);

    var depth = vec3f(0.0);
    for (var i = 0; i < lightSteps; i++) {
        let t = tMin + (f32(i) + 0.5) * dt;
        depth += extinction * density(p + t * volume.lightDirection) * dt;
    }
    return depth;
}

@fragment
fn fragmentMain(in: VertexOut) -> @location(0) vec4f {
    let direction = normalize(in.position - camera.position);
    let hit = intersectBBox(camera.position, direction);
    let tMin = max(hit.x, 0.0);
    let dt = (hit.y - tMin) / f32(steps);

    let pixel = vec2u(in.clipPosition.xy) % textureDimensions(blueNoise);
    let offset = textureLoad(blueNoise, pixel, 0).r;

    var opticalDepth = vec3f(0.0);
    var scatteredLight = vec3f(0.0);
    for (var i = 0; i < steps; i++) {
        let t = tMin + (f32(i) + offset) * dt;
        let p = camera.position + t * direction;
        let d = density(p);
        opticalDepth += extinction * d * dt;

        let transmission = exp(-opticalDepth - lightOpticalDepth(p));
        scatteredLight += volume.lightIntensity * transmission * d * scattering * dt / (4.0 * PI);
    }

    let opacity = vec3f(1.0) - exp(-opticalDepth);
    let sky = vec3f(0.6, 0.8, 1.0);
    return vec4f(mix(sky, scatteredLight, opacity), 1.0);
}
