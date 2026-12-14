# physx-sq-dirty-list-lean

Lean 4 model of the PhysX scene-query dirty list
(`physx/source/scenequery/src/SqManager.cpp`), used for the PR
"Make scene-query dirty-list removal O(1)".

PhysX issue: [#614](https://github.com/NVIDIA-Omniverse/PhysX/issues/614)  
PhysX PR: [#615](https://github.com/NVIDIA-Omniverse/PhysX/pull/615)

The file is self-contained (`import Std`, no Mathlib) and has no `sorry`.

## Build

```bash
lake build
lake env lean Check.lean
```

`Check.lean` prints the axioms of the audited theorems. The current output is

```
'PhysXSq.mem_updateList_iff' depends on axioms: [propext]
'PhysXSq.mem_flush_iff' depends on axioms: [propext]
'PhysXSq.mem_updated_iff_mem_dirtySet' depends on axioms: [propext]
'PhysXSq.valid_updated' depends on axioms: [propext]
'PhysXSq.remove_list' does not depend on any axioms
'PhysXSq.remove_len' does not depend on any axioms
'PhysXSq.removed_not_updated' depends on axioms: [propext, Quot.sound]
'PhysXSq.remove_idem' depends on axioms: [propext, Quot.sound]
'PhysXSq.add_valid_self' depends on axioms: [propext, Quot.sound]
'PhysXSq.add_dirtySet_mem_inv' depends on axioms: [propext, Quot.sound]
'PhysXSq.add_inv' depends on axioms: [propext, Quot.sound]
'PhysXSq.remove_inv' depends on axioms: [propext]
'PhysXSq.flush_inv' depends on axioms: [propext]
'PhysXSq.init_inv' depends on axioms: [propext]
'PhysXSq.newTotal_eq' depends on axioms: [propext, Classical.choice, Quot.sound]
'PhysXSq.oldTotal_ge' depends on axioms: [propext, Classical.choice, Quot.sound]
'PhysXSq.newTotal_le_oldTotal' depends on axioms: [propext, Classical.choice, Quot.sound]
'PhysXSq.newTotal_lt_oldTotal' depends on axioms: [propext, Classical.choice, Quot.sound]
```

The model is executable: concrete move/remove/readd/flush examples are checked
by `decide` at the end of `DirtyList.lean`, including the remove-then-readd
case that the old `filter` model got wrong.

## Model

`State` is a pending array (`list : List Nat`) plus a bitmap
(`valid : Nat -> Bool`). The C++ invariant is one-directional: a set bit
implies the handle is present in the list; an entry with a clear bit is stale.

| C++ | Lean |
|---|---|
| `addToDirtyList` | `State.add` |
| patched `removeFromDirtyList` | `State.remove` (bit only, list unchanged) |
| `processDirtyList` | `updateList` + `State.flush` (in-loop bit reset) |
| `mDirtyList` | `State.list` |
| `mDirtyMap` | `State.valid` |

`updateList` processes the array in order and clears each processed handle's
bit immediately, so a handle that was removed and re-added is processed once
(the first entry computes the current bounds). This matches the C++ in-place
compaction.

## Theorems

- `mem_updateList_iff`: the processed handles are exactly the entries whose bit
  was set at the start of the flush.
- `mem_flush_iff`: `h` is updated by a flush iff `h` is in the list and its bit
  is set.
- `valid_updated`, `removed_not_updated`: completeness and soundness of the
  update set.
- `mem_updated_iff_mem_dirtySet`: the updated set equals the dirty set.
- `remove_list`, `remove_len`: removal does not touch the array, so it performs
  no linear search.
- `remove_valid_self`, `remove_valid_other`, `remove_idem`.
- `add_valid_self`, `add_valid_other`, `add_dirtySet_mem_inv`.
- `init_inv`, `add_inv`, `remove_inv`, `flush_inv`: the safety invariant.
- `newTotal_eq`, `oldTotal_ge`, `newTotal_le_oldTotal`, `newTotal_lt_oldTotal`:
  the old removal scans the pending array; the patched removal is constant
  time. For `n >= 2` the old scheme is strictly worse.

## Scope

Formalized: the array/bitmap algorithm, its update-set semantics, and the
removal cost model.

Not formalized: the C++ code, pruner payloads and bounds, pointer/handle
recycling (the model uses `Nat` handles and a functional bitmap), the
`PxBitMap` implementation, and floating-point behavior.

## Harness

`harness/` contains the standalone benchmark and correctness programs used for
the PR numbers. They need a PhysX CPU-only Release build; see the comments at
the top of each file for the link line.

## License

The proofs are provided under the same terms as the PhysX contribution
(Apache-2.0).
