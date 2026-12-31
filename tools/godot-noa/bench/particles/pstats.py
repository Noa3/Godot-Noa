#!/usr/bin/env python3
"""Adds (or removes with --revert) the local particle counters used by tests/particles_bench.

The counters print one line per 120 frames when the environment variable PSTATS is set:
  PSTAT systems=.. slots=.. live=.. | per 120 frames: process_calls .. copy_lists .. draw_calls .. update_us_per_frame ..
They are for measuring only and are never committed. Run from the repository root:
  python3 tools/godot-noa/bench/particles/pstats.py            # apply
  python3 tools/godot-noa/bench/particles/pstats.py --revert   # remove again
"""

import sys

RD = "servers/rendering/renderer_rd/storage_rd/particles_storage.cpp"
FC = "servers/rendering/renderer_rd/forward_clustered/render_forward_clustered.cpp"

# (file, anchor, replacement) with the anchor kept inside the replacement, so reverting is the inverse.
EDITS = [
    (RD, '#include "particles_storage.h"\n', '#include "particles_storage.h"\n#include "core/os/os.h" // PSTATS\n'),
    (
        RD,
        "using namespace RendererRD;\n",
        """using namespace RendererRD;

// PSTATS (local measuring patch, never commit).
struct PStats {
	uint64_t process_calls = 0, process_threads = 0, copy_lists = 0, copy_threads = 0;
};
PStats g_pstats;
uint64_t g_pstat_draw_calls = 0, g_pstat_draw_instances = 0, g_pstat_update_us = 0;
""",
    ),
    (
        RD,
        """	RD::get_singleton()->compute_list_end();
}

void ParticlesStorage::particles_set_view_axis""",
        """	RD::get_singleton()->compute_list_end();
	g_pstats.process_calls++;
	g_pstats.process_threads += process_amount;
}

void ParticlesStorage::particles_set_view_axis""",
    ),
    (
        RD,
        """			RD::get_singleton()->compute_list_dispatch_threads(compute_list, total_amount, 1, 1);

			RD::get_singleton()->compute_list_end();
		}

		particles->dependency.changed_notify""",
        """			RD::get_singleton()->compute_list_dispatch_threads(compute_list, total_amount, 1, 1);

			RD::get_singleton()->compute_list_end();
			g_pstats.copy_lists++;
			g_pstats.copy_threads += total_amount;
		}

		particles->dependency.changed_notify""",
    ),
    (
        RD,
        '	RENDER_TIMESTAMP("Update GPUParticles");\n',
        '	uint64_t pstat_t0 = OS::get_singleton()->get_ticks_usec();\n	RENDER_TIMESTAMP("Update GPUParticles");\n',
    ),
    (
        RD,
        """		particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
	}
}
""",
        """		particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
	}

	g_pstat_update_us += OS::get_singleton()->get_ticks_usec() - pstat_t0;
	static uint32_t stat_frames = 0;
	if (++stat_frames % 120 == 0 && getenv("PSTATS")) {
		uint64_t live = 0, slots = 0, systems = 0;
		LocalVector<RID> all = particles_owner.get_owned_list();
		for (const RID &r : all) {
			const Particles *pp = particles_owner.get_or_null(r);
			if (!pp || pp->particle_buffer.is_null()) {
				continue;
			}
			int total = pp->amount;
			if (pp->trails_enabled && pp->trail_bind_poses.size() > 1) {
				total *= pp->trail_bind_poses.size();
			}
			uint32_t sz = sizeof(ParticleData) + sizeof(float) * 4 * pp->userdata_count;
			Vector<uint8_t> buf = RD::get_singleton()->buffer_get_data(pp->particle_buffer);
			if (buf.size() != (int)(total * sz)) {
				continue;
			}
			systems++;
			slots += total;
			for (int i = 0; i < total; i++) {
				live += (((const ParticleData *)&buf.ptr()[sz * i])->active & 1) ? 1 : 0;
			}
		}
		print_line(vformat("PSTAT systems=%d slots=%d live=%d | per 120 frames: process_calls=%d process_threads=%d copy_lists=%d copy_threads=%d draw_calls=%d draw_instances=%d update_us_per_frame=%d", systems, slots, live, g_pstats.process_calls, g_pstats.process_threads, g_pstats.copy_lists, g_pstats.copy_threads, g_pstat_draw_calls, g_pstat_draw_instances, (int)(g_pstat_update_us / 120)));
		g_pstats = PStats();
		g_pstat_draw_calls = g_pstat_draw_instances = g_pstat_update_us = 0;
	}
}
""",
    ),
    (
        FC,
        "using namespace RendererSceneRenderImplementation;",
        "extern uint64_t g_pstat_draw_calls, g_pstat_draw_instances; // PSTATS (local patch)\n\nusing namespace RendererSceneRenderImplementation;",
    ),
    (
        FC,
        """				RD::get_singleton()->draw_list_draw(draw_list, index_array_rd.is_valid(), instance_count);
			}
		}

		i += element_info.repeat - 1; //skip equal elements""",
        """				RD::get_singleton()->draw_list_draw(draw_list, index_array_rd.is_valid(), instance_count);
				if (surf->owner->data->base_type == RSE::INSTANCE_PARTICLES) {
					g_pstat_draw_calls++;
					g_pstat_draw_instances += instance_count;
				}
			}
		}

		i += element_info.repeat - 1; //skip equal elements""",
    ),
]

revert = "--revert" in sys.argv
files: dict[str, str] = {}
for f, old, new in EDITS:
    files.setdefault(f, open(f).read())
for f, old, new in reversed(EDITS) if revert else EDITS:
    a, b = (new, old) if revert else (old, new)
    if a not in files[f]:
        print("anchor not found in", f, ":", a[:60].replace("\n", " "))
        sys.exit(1)
    if not revert and b in files[f]:
        print("already applied")
        sys.exit(0)
    files[f] = files[f].replace(a, b, 1)
for f, text in files.items():
    open(f, "w").write(text)
print("reverted" if revert else "applied")
