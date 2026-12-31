# Strand solver (ropes, cables, hair, cloth)

`StrandSolver` (module `strand_solver`, optional: `module_strand_solver_enabled=no` removes it) simulates chains of
particles. It is meant for things that are long and thin: ropes, cables, chains, hair and the yarns of a cloth.

## Principle

Position based dynamics with substeps (XPBD, Macklin et al. 2016). Normal XPBD solves the constraints one after the
other (Gauss-Seidel). Information then travels one segment per sweep, so a rope with a heavy end needs as many sweeps as
it has segments before the weight is felt at the top. That is why such ropes stretch.

Here the stretch constraints of a whole strand are solved **together**, once per substep. The matrix of the linearised
system is tridiagonal for the stretch (and pentadiagonal for the bending), so a banded LDL^T solve costs O(n) and the
weight at the end acts on the whole strand at once (idea after Deul et al. 2018, "Direct Position-Based Solver for Stiff
Rods"). Bending uses the second difference of three neighbours, which is linear in the positions. The code is our own
implementation of the published method; no code of another project is used.

* Cloth is built from two families of yarns (columns and rows). Yarns of one family share no particles, so they are
  solved in parallel, and the two families alternate (line relaxation).
* Collisions: ground plane, spheres and capsules, with position level Coulomb friction. Wind with drag.
* Many strands run on all cores (`threaded`). The result does not depend on the thread count.
* Positions are stored relative to a per-strand origin (double), so ropes far from the world origin stay precise.

## Numbers (cloud container, 4 cores, optimised build; scripts in `tools/godot-noa/tests/strand_solver`)

Strain is the worst segment: |length / rest length - 1|.

| Scene | Solver | Strain | Cost per physics tick |
|---|---|---|---|
| 30 links x 0.5 m swinging, end 20x heavy | Jolt PinJoint chain | 171 % (gap between links) | 0.17 ms |
| same | iterative XPBD, 8 substeps x 4 sweeps | 1.9 % peak | 19 us |
| same | iterative XPBD, 16 substeps x 32 sweeps | 0.011 % | 270 us |
| same | **direct, 4 substeps** | 0.024 % | 3.4 us |
| same | **direct, 8 substeps** | 0.0013 % | 6.9 us |
| 2D hang, end 20x heavy | Godot Physics 2D chain | 140 % | 0.26 ms |
| same, end 100x heavy | Godot Physics 2D chain | 1650 % | 0.14 ms |
| same, end 100x heavy | iterative, 8 x 4 / 16 x 32 | 0.27 % / 0.014 % | 19 us / 270 us |
| same, end 100x heavy | **direct, 4 substeps** | 0.0000 % | 3.7 us |
| cloth 24 x 24 | Jolt SoftBody3D | 22 % | 494 us |
| same | iterative, 4 x 4 | 1.5 % | 332 us |
| same | **yarn direct, 4 substeps** | 0.0001 % | 118 us |

So at equal cost the direct solver is stiffer by two to three orders of magnitude, and at equal stiffness it is 30 to 80
times cheaper. The cloth numbers are for the first version without optimisation work.

## Limits

* A single linearised solve per substep is not stable for fast swings of a heavy end that moves more than about half a
  segment per substep. Use at least 4 substeps (8 for 100+ segments). `newton_passes` and `polish_sweeps` (a few
  Gauss-Seidel sweeps after the solve) make it more robust at a small cost.
* More than 16 substeps in float32 injects noise (positions at 10 m quantise); stay at 16 or below.
* No twist (Bergou et al. 2008 would add it), no strand against strand contact, global parameters only.
* No collision with arbitrary meshes; spheres and capsules, which is what hair and ropes need for bodies.

## CPU or GPU

`tools/godot-noa/tests/strand_solver/gpu/` holds a compute shader (one invocation per strand, all substeps in one
dispatch, up to 32 points) that follows the CPU core and agrees with it to 0.3 mm after 120 frames on 500 strands.

* Few long strands (ropes, cables, cloth): CPU. One long strand cannot be split on the GPU, and the data is small.
* Thousands of short strands (hair) whose result is only drawn: GPU, with the positions staying in a buffer. The
  readback costs as much as the simulation.
* The cloud has only a software Vulkan device, so GPU timings must be taken on the PC (`gpu_check.gd -- bench`).
  CPU on 4 cores: 3.3 us per 16-point strand and tick on one thread, 3.5x faster with 4 threads.

## Papers

Macklin, Mueller, Chentanez: XPBD (2016). Deul, Kugelstadt, Weiler, Bender: Direct Position-Based Solver for Stiff Rods
(2018). Kugelstadt, Schoemer: Position and Orientation Based Cosserat Rods (2016). Bergou et al.: Discrete Elastic Rods
(2008). Mueller, Kim, Chentanez: Fast Simulation of Inextensible Hair and Fur (2012).
