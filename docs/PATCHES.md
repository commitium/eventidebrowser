# Patch system

Eventide does not fork the Chromium git repository. It stores an ordered series
of patches against a pinned Chromium release (`CHROMIUM_VERSION`), plus a
generated branding overlay. This keeps every Eventide change small, reviewable
and rebasable onto new Chromium releases.

## Layout

```
patches/
  series                 ordered list of patch files (comments start with #)
  core/…                 profile paths, identity, build fixes
  ui/…                   interface changes (toolbar, tabs, theme)
  features/<name>/…      exclusive features (Spaces, Sleep, Shield, …)
```

## How it works

Inside the Chromium checkout (`$EVENTIDE_WORKDIR/chromium/src`):

- `eventide-baseline` is a tag at the pristine Chromium release.
- `./eventide patch apply` resets to the baseline, creates an `eventide` branch and
  runs `git am --3way` on each patch in `series`, so **every patch is one
  commit**.
- `./eventide brand` adds one more commit, `eventide: branding (generated…)`. It is
  regenerated on every run and never exported.

## Making or changing a patch

```sh
./eventide patch apply                     # start from the current series
cd ~/eventide-build/chromium/src
# edit files…
git commit -a -m "core: use eventide-browser profile directory" \
           -m "Why the change is needed." \
           --trailer "Eventide-Patch: core/profile-directory.patch"
cd -; ./eventide patch export              # writes patches/ and series
```

To change an existing patch, edit and `git commit --fixup <sha>` followed by
`git rebase -i --autosquash eventide-baseline` (or amend in place), then export.
To reorder patches, reorder commits. `export` writes commits in branch order.

Rules:

1. Every commit must carry an `Eventide-Patch: <path>` trailer naming its file.
2. One logical change per patch; keep patches as small as possible.
3. Prefer adding new files (under `chrome/browser/eventide/`, etc.) over
   editing upstream files; upstream edits are what break on rebase.
4. Never disable a Chromium security mechanism (sandbox, site isolation,
   CFI in official builds, Safe Browsing hooks) in a patch.
5. Patches to nested repositories (`v8/`, `third_party/skia/`, …) are not
   supported by the tooling yet; extend `./eventide` before adding one.

## Upgrading Chromium

1. Update `CHROMIUM_VERSION` to the new stable tag.
2. `./eventide patch reset && ./eventide sync` (moves the baseline tag).
3. `./eventide patch apply`. On a conflict, resolve in `src`, `git am --continue`,
   then rerun until the series completes.
4. `./eventide patch export`, build, test, commit.
