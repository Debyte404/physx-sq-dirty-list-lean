import Std

/-!
# Scene-query dirty list: lazy deletion and the O(1) removal invariant

This file models `Sq::PrunerExt` in
`physx/source/scenequery/src/SqManager.cpp`.

The dirty list is an array of pruner handles; the dirty bitmap says which of
them still need their scene-query bounds recomputed.  The original code removed
a handle from the array with `findAndReplaceWithLast`, a linear search.  When a
batch of moved shapes is deleted before the next flush, every deletion scans
the whole pending list, so `k` deletions cost `k * n` comparisons and a batch
of `n` costs `O(n^2)`.  The patched code clears the bitmap bit and leaves the
array alone; the flush skips entries whose bit is clear.  Removal is then a
constant-time bitmap update and the flush visits the list once.

The model deliberately separates the two concerns:

* `list` is the pending array (insertion order, possibly containing stale
  entries),
* `valid` is the bitmap (a function `Nat -> Bool`).

A handle is *dirty* when its bit is set.  `Inv` states the safety invariant the
C++ relies on: a set bit implies the handle is present in the list.  The main
theorems are

* `mem_flush_iff`: a flush processes exactly the dirty handles,
* `remove_len`, `remove_list`: removal does not touch the array,
* `removed_not_updated`: a handle removed before the flush is not processed,
* `valid_updated`: a dirty handle is processed,
* `Inv` preservation for add, remove and flush,
* `old_total`, `new_total`: the cost model of the old linear-search removal
  versus the new constant-time removal.

Scope: the array/bitmap algorithm and its cost model.  Not formalized: the C++
code, pointer/handle recycling (the model uses `Nat` handles and a functional
bitmap), the pruners, and floating-point bounds.
-/

namespace PhysXSq

/-- Dirty-list state: pending handles and the dirty bitmap. -/
structure State where
  /-- Pending handles, in insertion order. May contain stale entries. -/
  list  : List Nat
  /-- The dirty bitmap. `valid h = true` means handle `h` is still dirty. -/
  valid : Nat → Bool

/-- An empty dirty list. -/
def State.init : State := { list := [], valid := fun _ => false }

/--
`addToDirtyList`: set the bit and append the handle only if the bit was clear.
If the bit is already set the handle is already pending, so nothing changes.
-/
def State.add (s : State) (h : Nat) : State :=
  if s.valid h then s
  else { list := s.list ++ [h],
         valid := fun x => if x = h then true else s.valid x }

/--
Patched `removeFromDirtyList`: clear the bit and leave the array untouched.
The array entry, if any, becomes stale and is skipped at the next flush.
-/
def State.remove (s : State) (h : Nat) : State :=
  { s with valid := fun x => if x = h then false else s.valid x }

/--
`processDirtyList`: compute bounds for the entries whose bit is still set, then
clear the list and the bitmap.  The returned list is the set of updated
handles (duplicates, if the array contains them, do not matter for the set).

`updateList` processes the array in order and clears each processed handle's
bit immediately, so a handle that was removed and re-added before the flush is
processed once (the first, stale entry computes the current bounds; the second
entry is skipped).  This mirrors the C++ in-place compaction.
-/
def updateList : List Nat → (Nat → Bool) → List Nat × (Nat → Bool)
  | [], valid => ([], valid)
  | h :: t, valid =>
      if valid h then
        let (out, valid') := updateList t (fun x => if x = h then false else valid x)
        (h :: out, valid')
      else
        updateList t valid

def State.flush (s : State) : List Nat × State :=
  let (out, _) := updateList s.list s.valid
  (out, { list := [], valid := fun _ => false })

/-- The handles a flush would update: the dirty entries of the array. -/
def State.dirtySet (s : State) : List Nat :=
  s.list.filter (fun h => s.valid h)

/-- The handles actually updated by a flush. -/
def State.updated (s : State) : List Nat := (s.flush).1

/-- A dirty handle is always present in the array. -/
def State.Inv (s : State) : Prop := ∀ h, s.valid h = true → h ∈ s.list

/-! ## List membership lemmas -/

theorem mem_filter_true {l : List Nat} {p : Nat → Bool} {x : Nat}
    (h : x ∈ l.filter p) : x ∈ l ∧ p x = true := by
  induction l with
  | nil => simp at h
  | cons a as ih =>
      simp only [List.filter_cons] at h
      by_cases hp : p a = true
      · simp only [hp, ite_eq_left] at h
        rcases List.mem_cons.mp h with rfl | hmem
        · exact ⟨List.mem_cons_self, hp⟩
        · obtain ⟨h1, h2⟩ := ih hmem
          exact ⟨List.mem_cons_of_mem _ h1, h2⟩
      · simp only [hp] at h
        obtain ⟨h1, h2⟩ := ih h
        exact ⟨List.mem_cons_of_mem _ h1, h2⟩

theorem mem_filter_of_mem {l : List Nat} {p : Nat → Bool} {x : Nat}
    (hmem : x ∈ l) (hp : p x = true) : x ∈ l.filter p := by
  induction l with
  | nil => simp at hmem
  | cons a as ih =>
      simp only [List.filter_cons]
      by_cases ha : p a = true
      · simp only [ha, ite_eq_left]
        rcases List.mem_cons.mp hmem with rfl | hmem
        · exact List.mem_cons_self
        · exact List.mem_cons_of_mem _ (ih hmem)
      · simp only [ha]
        rcases List.mem_cons.mp hmem with rfl | hmem
        · exact absurd hp ha
        · exact ih hmem

/-! ## Flush semantics -/

/-- The processed handles are exactly the entries whose bit was set at the
start of the flush. -/
theorem mem_updateList_iff (l : List Nat) (valid : Nat → Bool) (x : Nat) :
    x ∈ (updateList l valid).1 ↔ x ∈ l ∧ valid x = true := by
  induction l generalizing valid with
  | nil => simp [updateList]
  | cons h t ih =>
      simp only [updateList]
      split
      · rename_i hv
        rw [List.mem_cons, ih]
        by_cases hx : x = h
        · simp [hx, hv]
        · simp [hx]
      · rename_i hv
        rw [List.mem_cons, ih]
        by_cases hx : x = h
        · subst hx
          simp [hv]
        · simp [hx]

/-- A flush updates exactly the dirty handles. -/
theorem mem_flush_iff (s : State) (h : Nat) :
    h ∈ s.updated ↔ h ∈ s.list ∧ s.valid h = true := by
  simpa [State.updated, State.flush] using mem_updateList_iff s.list s.valid h

/-- The updated handles are the dirty set.  The patched code does not lose
updates by leaving stale array entries behind, and resetting a handle's bit
while compacting prevents a re-added handle from being processed twice. -/
theorem mem_updated_iff_mem_dirtySet (s : State) (h : Nat) :
    h ∈ s.updated ↔ h ∈ s.dirtySet := by
  rw [mem_flush_iff]
  unfold State.dirtySet
  exact ⟨fun ⟨hmem, hv⟩ => mem_filter_of_mem hmem hv,
         fun hm => mem_filter_true hm⟩

/-- A dirty handle present in the array is updated. -/
theorem valid_updated (s : State) (h : Nat)
    (hmem : h ∈ s.list) (hv : s.valid h = true) : h ∈ s.updated := by
  exact (mem_flush_iff s h).2 ⟨hmem, hv⟩

/-! ## Removal -/

/-- Removal leaves the array untouched: no linear search, no swap-remove. -/
theorem remove_list (s : State) (h : Nat) : (s.remove h).list = s.list := rfl

/-- In particular the length is unchanged. -/
theorem remove_len (s : State) (h : Nat) :
    (s.remove h).list.length = s.list.length := rfl

/-- The removed handle's bit is clear. -/
theorem remove_valid_self (s : State) (h : Nat) :
    (s.remove h).valid h = false := by
  simp [State.remove]

/-- Other handles keep their bit. -/
theorem remove_valid_other (s : State) (h x : Nat) (hx : x ≠ h) :
    (s.remove h).valid x = s.valid x := by
  simp [State.remove, hx]

/-- A handle removed before the flush is never updated. -/
theorem removed_not_updated (s : State) (h : Nat) :
    h ∉ (s.remove h).updated := by
  rw [mem_flush_iff]
  simp [State.remove]

/-- Removal is idempotent. -/
theorem remove_idem (s : State) (h : Nat) :
    (s.remove h).remove h = s.remove h := by
  cases s with
  | mk list valid =>
      simp [State.remove]

/-! ## Add -/

theorem add_valid_self (s : State) (h : Nat) : (s.add h).valid h = true := by
  unfold State.add
  by_cases hv : s.valid h
  · simp [hv]
  · simp [hv]

theorem add_valid_other (s : State) (h x : Nat) (hx : x ≠ h) :
    (s.add h).valid x = s.valid x := by
  unfold State.add
  by_cases hv : s.valid h
  · simp [hv]
  · simp [hv, hx]

/-! The useful add lemma carries the invariant: in the "bit already set"
branch the handle is known to be in the array. -/

theorem add_dirtySet_mem_inv (s : State) (h x : Nat) (hinv : s.Inv) :
    x ∈ (s.add h).dirtySet ↔ x = h ∨ (x ∈ s.list ∧ s.valid x = true) := by
  unfold State.add State.dirtySet
  by_cases hv : s.valid h
  · simp only [hv, ite_eq_left]
    constructor
    · intro hx; exact Or.inr (mem_filter_true hx)
    · intro hx
      rcases hx with hx_eq | hx
      · rw [hx_eq]
        exact mem_filter_of_mem (hinv h hv) hv
      · exact mem_filter_of_mem hx.1 hx.2
  · simp only [hv]
    by_cases hx : x = h
    · subst hx
      simp [List.mem_append]
    · simp [List.mem_append, hx]

/-- `add` preserves the safety invariant. -/
theorem add_inv (s : State) (h : Nat) (hinv : s.Inv) : (s.add h).Inv := by
  unfold State.add State.Inv
  split
  · exact hinv
  · intro x hx
    by_cases hxeq : x = h
    · rw [hxeq]
      exact List.mem_append_right _ (List.mem_singleton_self h)
    · have hx' : s.valid x = true := by simpa [hxeq] using hx
      exact List.mem_append_left _ (hinv x hx')

/-- `remove` preserves the safety invariant. -/
theorem remove_inv (s : State) (h : Nat) (hinv : s.Inv) : (s.remove h).Inv := by
  unfold State.remove State.Inv
  intro x hx
  by_cases hxeq : x = h
  · subst hxeq; simp at hx
  · simp only [hxeq, ite_false] at hx
    exact hinv x hx

/-- A flush leaves the empty invariant. -/
theorem flush_inv (s : State) : (s.flush).2.Inv := by
  unfold State.flush State.Inv
  intro h hx
  simp at hx

/-- `init` satisfies the invariant. -/
theorem init_inv : State.init.Inv := by
  unfold State.init State.Inv
  intro h hx
  simp at hx

/-! ## Cost model -/

/--
Worst-case comparison count of one old removal: `findAndReplaceWithLast`
scans the pending array, so it can visit every entry.
-/
def oldRemovalCost (pending : Nat) : Nat := pending

/-- Comparison count of one patched removal: the bitmap update is constant. -/
def newRemovalCost (_pending : Nat) : Nat := 1

/-- Old cost of deleting `n` pending entries one by one (worst case: the
searched handle sits at the end of the shrinking array). -/
def oldTotal : Nat → Nat
  | 0 => 0
  | n + 1 => (n + 1) + oldTotal n

/-- New cost of the same `n` deletions. -/
def newTotal : Nat → Nat
  | 0 => 0
  | n + 1 => 1 + newTotal n

theorem newTotal_eq (n : Nat) : newTotal n = n := by
  induction n with
  | zero => rfl
  | succ n ih =>
      simp only [newTotal, ih]
      omega

/-- Every old removal visits the pending array, so deleting `n` entries costs
at least `n` comparisons even in the best case. -/
theorem oldTotal_ge (n : Nat) : n ≤ oldTotal n := by
  induction n with
  | zero => simp [oldTotal]
  | succ n ih =>
      simp only [oldTotal]
      omega

/-- The patched removal never costs more comparisons than the old one. -/
theorem newTotal_le_oldTotal (n : Nat) : newTotal n ≤ oldTotal n := by
  rw [newTotal_eq]
  exact oldTotal_ge n

/-- For two or more deletions the old linear-search scheme is strictly worse:
the array is scanned on every deletion, while the patched scheme only clears
a bit. -/
theorem newTotal_lt_oldTotal (n : Nat) (hn : 2 ≤ n) : newTotal n < oldTotal n := by
  rw [newTotal_eq]
  cases n with
  | zero => omega
  | succ m =>
      simp only [oldTotal]
      have h := oldTotal_ge m
      omega

/-! ## Executable checks

Concrete transitions, checked by evaluation, complement the abstract theorems.
-/

example : (State.init.add 3).valid 3 = true := by decide

example : ((State.init.add 3).remove 3).updated = [] := by decide

example : ((State.init.add 3).add 4).updated = [3, 4] := by decide

example : (((State.init.add 3).remove 3).add 3).updated = [3] := by decide

example : oldTotal 4 = 10 := by decide

example : newTotal 4 = 4 := by decide

end PhysXSq
