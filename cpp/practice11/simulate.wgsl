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

struct RNG {
    state: u32,
}

fn xorshift32(value: u32) -> u32 {
    var x = value;
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    return x;
}

fn hashSeed(value: u32) -> u32 {
    var x = value;
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

// returns from [0,1]
fn randPrivate(rng: ptr<function, RNG>) -> f32 {
    (*rng).state = xorshift32((*rng).state);
    return f32((*rng).state) / 4294967295.0;
}

fn rand(rng: ptr<function, RNG>, a: f32, b: f32) -> f32 {
    return a + (b - a) * randPrivate(rng);
}

fn generateNewParticle(rng: ptr<function, RNG>) -> Particle {
    var particle: Particle;
    particle.position = vec3f(rand(rng, -2.0, 2.0), rand(rng, 0.8, 1.6), rand(rng, -2.0, 2.0));
    particle.velocity = vec3f(rand(rng, -0.2, 0.2), rand(rng, -0.75, -0.25), rand(rng, -0.2, 0.2));
    particle.baseSize = rand(rng, 0.01, 0.05);
    particle.size = particle.baseSize;
    particle.rotation = rand(rng, 0.0, 6.2831853);
    return particle;
}

@group(0) @binding(0) var<storage, read_write> particles: array<Particle>;

var<immediate> immediates: Immediate;

@compute @workgroup_size(64)
fn computeMain(@builtin(global_invocation_id) id: vec3u) {
    if (id.x >= arrayLength(&particles)) { return; }

    let dt = immediates.dt;
    let time = immediates.time;

    var particle = particles[id.x];
    var rng = RNG(hashSeed(id.x + 1u));

    if (particle.baseSize == 0.0 || particle.position.y < -1.5) {
        particle = generateNewParticle(&rng);
    }

    particle.position += particle.velocity * dt;
    particle.rotation += 0.5 * dt;
    particle.size = particle.baseSize * (1.0 + 0.5 * sin(time));

    particles[id.x] = particle;
}
