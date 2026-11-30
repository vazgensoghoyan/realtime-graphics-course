struct Particle {
    position: vec3f,
    _padding0: f32,
    velocity: vec3f,
    _padding1: f32,
    baseSize: f32,
    size: f32,
    rotation: f32,
    _padding2: f32,
}

struct Immediate {
    dt: f32,
    time: f32,
}

@group(0) @binding(0) var<storage, read_write> particles: array<Particle>;

var<immediate> immediates: Immediate;

@compute @workgroup_size(64)
fn computeMain(@builtin(global_invocation_id) id: vec3u) {
    if (id.x >= arrayLength(&particles)) { return; }

    let dt = immediates.dt;
    let time = immediates.time;

    var particle = particles[id.x];

    particle.position += particle.velocity * dt;
    particle.rotation += 0.5 * dt;
    particle.size = particle.baseSize * (1.0 + 0.5 * sin(time));

    particles[id.x] = particle;
}
