shader_type spatial;
render_mode cull_disabled, diffuse_burley;

uniform sampler2DArray u_texture_array : source_color, filter_nearest_mipmap_anisotropic, repeat_enable;
varying float v_layer;

void vertex() {
    v_layer = UV2.x;
}

void fragment() {
    vec4 tex = texture(u_texture_array, vec3(UV, v_layer));
    
    ALBEDO = tex.rgb;
    ALPHA = tex.a;
    ALPHA_SCISSOR_THRESHOLD = 0.5;
}
