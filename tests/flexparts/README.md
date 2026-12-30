# Flexible part test model

`flex_save.mpd` has parts as LDCad generates them (hoses, bands) next to plain
submodels and a custom part. Some have a `0 STEP` before `0 NOFILE`, some do not.

Open the model, make a small change, save, and repeat this twice. Check that:

- every `0 FILE` name is in the saved file once, and all part lines are still there;
- no `0 STEP` is added to the generated parts (only `nostep.ldr` gets one);
- the last page shows ten items: `hose-a` to `hose-d`, `band`, `custom.dat` and
  `wrap.ldr` included.

Before the fix, generated and custom parts with an end `0 STEP` were already
empty after opening, so a save wrote only `0 STEP` for them. The others got a
`0 STEP` on the first save and were lost at the next one.
