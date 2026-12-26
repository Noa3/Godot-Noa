# `@native` marks a function for native code in an export. The script stays plain GDScript with the same result in the VM.

@native
func sum_squares(values: PackedFloat32Array) -> float:
	var total := 0.0
	for v in values:
		total += v * v
	return total

@native
static func wrap_add(a: int, b: int) -> int:
	return a + b

@native
func mixed(x: int) -> Variant:
	# Not translatable (Variant result), so it must simply run as usual.
	return [x, str(x)]

func not_marked(x: int) -> int:
	return x * 2

func test():
	print(sum_squares(PackedFloat32Array([1.0, 2.0, 3.0])))
	print(wrap_add(9223372036854775807, 1))
	print(mixed(7))
	print(not_marked(21))
