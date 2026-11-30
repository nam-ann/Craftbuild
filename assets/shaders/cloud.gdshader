shader_type spatial;
render_mode unshaded, cull_front, fog_disabled, depth_draw_never, shadows_disabled;

uniform vec3 cloud_color : source_color = vec3(1.0);
uniform float opacity = 0.85;
uniform float coverage = 0.65;
uniform float cell_size = 12.0;
uniform float speed = 1.2;
uniform float cloud_thickness = 4.0;
uniform float cloud_radius = 512.0;

const int MAX_STEPS = 192;

varying vec3 world_pos;

void vertex() {
    VERTEX.xz += CAMERA_POSITION_WORLD.xz;
    world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p, float period) {
    vec2 i = floor(p);
    vec2 f = smoothstep(0.0, 1.0, fract(p));
    float x0 = mod(i.x, period);
    float x1 = mod(i.x + 1.0, period);
    return mix(mix(hash(vec2(x0, i.y)), hash(vec2(x1, i.y)), f.x),
               mix(hash(vec2(x0, i.y + 1.0)), hash(vec2(x1, i.y + 1.0)), f.x), f.y);
}

bool is_cloud(vec2 cell, float period) {
    return noise(cell / 8.0, period / 8.0) * 0.7 + noise(cell / 4.0, period / 4.0) * 0.3 >= coverage;
}

void fragment() {
    vec3 origin = CAMERA_POSITION_WORLD;
    vec3 dir = normalize(world_pos - origin);
    dir = mix(dir, vec3(1e-5), vec3(lessThan(abs(dir), vec3(1e-5))));

    float bottom = MODEL_MATRIX[3].y - cloud_thickness * 0.5;
    float t0 = (bottom - origin.y) / dir.y;
    float t1 = (bottom + cloud_thickness - origin.y) / dir.y;
    float t = max(min(t0, t1), 0.1);
    float t_end = min(max(t0, t1), cloud_radius / length(dir.xz));
    if (t >= t_end) discard;

    float period = 3600.0 * speed / cell_size;
    vec2 start = origin.xz + vec2(TIME * speed, 0.0);

    vec2 cell = floor((start + dir.xz * t) / cell_size);
    vec2 cell_step = sign(dir.xz);
    vec2 t_delta = cell_size / abs(dir.xz);
    vec2 t_next = ((cell + step(vec2(0.0), dir.xz)) * cell_size - start) / dir.xz;

    float shade = dir.y > 0.0 ? 0.72 : 1.0;
    bool hit = false;

    for (int i = 0; i < MAX_STEPS; i++) {
        if (is_cloud(cell, period)) {
            hit = true;
            break;
        }

        if (t_next.x < t_next.y) {
            t = t_next.x;
            t_next.x += t_delta.x;
            cell.x += cell_step.x;
            shade = 0.90;
        }
        else {
            t = t_next.y;
            t_next.y += t_delta.y;
            cell.y += cell_step.y;
            shade = 0.82;
        }
        if (t >= t_end) break;
    }
    if (!hit) discard;

    vec3 hit_pos = origin + dir * t;

    vec4 clip = PROJECTION_MATRIX * VIEW_MATRIX * vec4(hit_pos, 1.0);
    DEPTH = clip.z / clip.w;

    float dist = distance(hit_pos.xz, origin.xz);
    ALBEDO = cloud_color * shade;
    ALPHA = opacity * (1.0 - smoothstep(cloud_radius * 0.6, cloud_radius, dist));
}