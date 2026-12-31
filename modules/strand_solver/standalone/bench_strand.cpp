// Standalone comparison of the direct strand solver and Gauss-Seidel XPBD (single thread).
//   g++ -O3 -std=c++17 -I.. bench_strand.cpp -o bench_strand && ./bench_strand
#include "strand_core.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace strand_core;

static void make_rope(Data &d, int n, float seg, float end_mass_ratio, bool horizontal, float ox = 0, float oy = 10, float oz = 0) {
	std::vector<float> p(n * 3), w(n, 1.0f);
	for (int i = 0; i < n; i++) {
		p[i * 3] = ox + (horizontal ? i * seg : 0.0f);
		p[i * 3 + 1] = oy - (horizontal ? 0.0f : i * seg);
		p[i * 3 + 2] = oz;
	}
	w[0] = 0.0f;
	w[n - 1] = 1.0f / end_mass_ratio;
	add_strand(d, p, w);
}

struct Result {
	float max_strain = 0, mean_strain = 0;
	double us_per_frame = 0;
	bool exploded = false;
	float peak_strain = 0;
};

// Runs `frames` frames of 1/60 s; strain is measured at the end of each frame, peak over the second half.
static Result run(Data d, Params p, int substeps, int frames, int strands_repeat = 1) {
	Scratch s;
	const float dt = 1.0f / 60.0f, h = dt / substeps;
	Result r;
	auto t0 = std::chrono::steady_clock::now();
	for (int f = 0; f < frames; f++) {
		for (int sub = 0; sub < substeps; sub++) {
			for (int st = 0; st < d.strand_count(); st++) {
				substep_strand(d, p, nullptr, st, h, s);
			}
		}
		if (f >= frames / 2) {
			float mx, mn;
			strain(d, mx, mn);
			if (mx > r.peak_strain) {
				r.peak_strain = mx;
			}
		}
	}
	auto t1 = std::chrono::steady_clock::now();
	r.us_per_frame = std::chrono::duration<double, std::micro>(t1 - t0).count() / frames;
	strain(d, r.max_strain, r.mean_strain);
	r.exploded = !(r.peak_strain < 5.0f);
	for (float v : d.pos) {
		if (!(std::fabs(v) < 1e5f)) {
			r.exploded = true;
		}
	}
	return r;
}

int main(int argc, char **argv) {
	struct Scene {
		const char *name;
		int n;
		float seg, ratio;
		bool horizontal;
		int frames;
	};
	// hang: rope hangs from the top with a heavy end. swing: released horizontally, the end swings down.
	Scene scenes[] = {
		{ "hang  n=32  end x1", 32, 0.1f, 1.0f, false, 240 },
		{ "hang  n=32  end x20", 32, 0.1f, 20.0f, false, 240 },
		{ "hang  n=32  end x1000", 32, 0.1f, 1000.0f, false, 240 },
		{ "hang  n=128 end x20", 128, 0.05f, 20.0f, false, 240 },
		{ "swing n=32  end x20", 32, 0.1f, 20.0f, true, 240 },
		{ "swing n=128 end x20", 128, 0.05f, 20.0f, true, 240 },
	};
	printf("%-24s %-26s %9s %9s %9s %s\n", "scene", "solver", "peak%", "final%", "us/frame", "");
	for (const Scene &sc : scenes) {
		Data base;
		make_rope(base, sc.n, sc.seg, sc.ratio, sc.horizontal);
		struct Cfg {
			bool direct;
			int substeps, iterations; // iterations: Gauss-Seidel sweeps, or Newton passes for direct.
		};
		Cfg cfgs[] = {
			{ false, 1, 4 },
			{ false, 1, 16 },
			{ false, 4, 4 },
			{ false, 8, 4 },
			{ false, 8, 16 },
			{ false, 16, 32 },
			{ true, 1, 1 },
			{ true, 2, 1 },
			{ true, 4, 1 },
			{ true, 8, 1 },
			{ true, 1, 2 },
			{ true, 1, 3 },
			{ true, 2, 2 },
			{ true, 4, 2 },
		};
		for (const Cfg &c : cfgs) {
			Params p;
			p.direct = c.direct;
			p.iterations = c.iterations;
			p.newton = c.direct ? c.iterations : 1;
			p.polish = getenv("POLISH") ? atoi(getenv("POLISH")) : 0;
			if (getenv("COMPL")) {
				p.stretch_compliance = (float)atof(getenv("COMPL"));
			}
			p.max_step = c.direct && getenv("MAXSTEP") ? (float)atof(getenv("MAXSTEP")) : 0.0f;
			Result r = run(base, p, c.substeps, sc.frames);
			char label[64];
			if (c.direct) {
				snprintf(label, sizeof(label), "direct  sub=%d newton=%d", c.substeps, c.iterations);
			} else {
				snprintf(label, sizeof(label), "gs      sub=%d it=%d", c.substeps, c.iterations);
			}
			printf("%-24s %-26s %9.3f %9.3f %9.1f %s\n", sc.name, label, r.peak_strain * 100, r.max_strain * 100, r.us_per_frame, r.exploded ? "EXPLODED" : "");
		}
		printf("\n");
	}
	return 0;
}
