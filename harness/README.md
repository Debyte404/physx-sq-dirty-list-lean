# Harness

Standalone programs used for the PhysX PR. They are **not** part of the SDK;
the in-repo regression test is
`snippets/snippetscenequerydirtylist/SnippetSceneQueryDirtyList.cpp`.

## Files

| file | purpose |
|---|---|
| `bench_sq_dirty.cpp` | A/B removal benchmark (main table) |
| `bench_sq_flush.cpp` | Flush-side cost benchmark |
| `test_sq_dirty.cpp` | Larger correctness harness |

## Build against a PhysX CPU-only Release build

The commands below assume a static-lib build (`PX_GENERATE_STATIC_LIBRARIES`)
and the GCC preset. On Windows use `cl` and the `.lib` names.

```bash
g++ -std=c++14 -O2 -DNDEBUG \
  -DPX_PUBLIC_RELEASE=1 -DDISABLE_CUDA_PHYSX \
  -DPX_SUPPORT_PVD=0 -DPX_SUPPORT_OMNI_PVD=0 \
  -I <physx>/include \
  bench_sq_dirty.cpp -o bench_sq_dirty \
  -L <physx>/bin/<platform>/release \
  -lPhysXExtensions_static_64 -lPhysXPvdSDK_static_64 \
  -lPhysX_static_64 -lPhysXCommon_static_64 -lPhysXFoundation_static_64 \
  -lpthread -ldl
```

The default CMake build may produce shared core libraries instead of static
ones; link the matching names, or build with
`-DPX_GENERATE_STATIC_LIBRARIES=ON`.

## Run

```bash
# Correctness (returns 0 on success)
./test_sq_dirty

# Removal benchmark: N moved shapes deleted before any query/step
./bench_sq_dirty 128000 mark
./bench_sq_dirty 128000 nomark

# Flush-side benchmark
./bench_sq_flush 128000 flush
./bench_sq_flush 128000 remove
./bench_sq_flush 128000 removenoflush
```

`mark` calls `setGlobalPose` on every shape, so every shape is pending in the
scene-query dirty list; `nomark` is the control. `bench_sq_dirty` times only the
removal loop.

For a proper A/B, build two binaries (or swap the shared core library) from the
base commit and the fix commit, alternate them for 5 rounds, and report the
median. The PR numbers used fresh processes and interleaved rounds.

## Caveats

- The benchmark isolates the removal loop; it does not claim a whole-frame
  speedup.
- Stale dirty-list entries are reclaimed at the next flush.
- Timing thresholds are not part of the test; wall-clock assertions are flaky.
