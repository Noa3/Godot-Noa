# Noa-Compression, transform tier

Copy of `include/noac/xt.h`, `src/xt.cpp` and `src/bc7_tables.h` of https://github.com/Noa3/Noa-Compression
(branch claude/project-thread-7o06nq).

Licence: the same terms as GodotN's own additions, see `LICENSE-NOA.md` here (decided by Noa on 2026-12-28; free to use,
copy, modify and distribute, training AI models on it needs Noa's permission). The partition and anchor tables in
`bc7_tables.h` are the ones of the MIT-licensed cvtt kernels (thirdparty/cvtt), see `NOTICE.md`.

Used by `modules/texture_transform`. With `noa_texture_transform_bc7=no` (the default) `NOAC_XT_NO_BC7` is defined and
the BC7 code is not compiled at all.
