shader_type spatial;
render_mode unshaded, cull_disabled, blend_mix, depth_draw_never;

uniform vec4 tint_color : source_color = vec4(1.0, 1.0, 1.0, 0.25);
uniform float rim_power : hint_range(0.5, 8.0) = 3.0;
uniform float rim_boost : hint_range(0.0, 3.0) = 1.5;

void fragment() {
	float ndotv = clamp(abs(dot(normalize(NORMAL), normalize(VIEW))), 0.0, 1.0);
	float fresnel = pow(1.0 - ndotv, rim_power);

	ALBEDO = tint_color.rgb;
	ALPHA = clamp(tint_color.a * (0.25 + fresnel * rim_boost), 0.0, 1.0);
}
