class_name FluidMath
extends RefCounted
## Kernel functions shared by the CPU solver, the GPU solver's parameter block and the tests.
## poly6 gives the density, the spiky kernel its gradient (pressure). Constants differ for 2D and 3D.


static func poly6_coef(h: float, dim: int) -> float:
	if dim == 3:
		return 315.0 / (64.0 * PI * pow(h, 9.0))
	return 4.0 / (PI * pow(h, 8.0))


## Coefficient of the spiky gradient. It is negative: the gradient points towards the neighbor.
static func spiky_coef(h: float, dim: int) -> float:
	if dim == 3:
		return -45.0 / (PI * pow(h, 6.0))
	return -30.0 / (PI * pow(h, 5.0))


static func poly6(r2: float, h: float, coef: float) -> float:
	var h2 := h * h
	if r2 >= h2:
		return 0.0
	var d := h2 - r2
	return coef * d * d * d


## Sum of the kernel over a regular lattice of the given spacing, as seen from one lattice point (itself included).
## A particle whose neighbors sit on this lattice has exactly the rest density with the mass chosen from it.
static func lattice_sum(spacing: float, h: float, dim: int) -> float:
	var coef := poly6_coef(h, dim)
	var n := int(ceil(h / spacing)) + 1
	var total := 0.0
	var zr := 0 if dim == 2 else n
	for z in range(-zr, zr + 1):
		for y in range(-n, n + 1):
			for x in range(-n, n + 1):
				var r2 := (x * x + y * y + z * z) * spacing * spacing
				total += poly6(r2, h, coef)
	return total


## Number of lattice neighbors inside the kernel radius (the particle itself not counted).
static func lattice_neighbours(spacing: float, h: float, dim: int) -> int:
	var n := int(ceil(h / spacing)) + 1
	var count := 0
	var zr := 0 if dim == 2 else n
	for z in range(-zr, zr + 1):
		for y in range(-n, n + 1):
			for x in range(-n, n + 1):
				if x == 0 and y == 0 and z == 0:
					continue
				if (x * x + y * y + z * z) * spacing * spacing < h * h:
					count += 1
	return count


## Normalizing factor for the surface field: the sum of (1 - r²/R²)³ over a lattice, so that the inside of the liquid reads 1.
static func field_sum(spacing: float, radius: float, dim: int) -> float:
	var n := int(ceil(radius / spacing)) + 1
	var total := 0.0
	var zr := 0 if dim == 2 else n
	for z in range(-zr, zr + 1):
		for y in range(-n, n + 1):
			for x in range(-n, n + 1):
				var r2 := (x * x + y * y + z * z) * spacing * spacing
				if r2 < radius * radius:
					var w := 1.0 - r2 / (radius * radius)
					total += w * w * w
	return total
