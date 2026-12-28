// Example for run_all.sh: the same four constructs that differ in Compatibility, written with the helpers. Must print "ok".
shader_type spatial;
render_mode unshaded;
#include "res://noa_srgb.gdshaderinc"
void fragment() {
	// a linear colour, scaled by a factor, from a literal
	ALBEDO = noa_encode(vec3(0.2, 0.3, 0.1)) * noa_factor(0.5);
}
