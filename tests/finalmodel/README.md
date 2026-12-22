# Final model page

`callout_last_step.mpd`: Highlight Step is on, so the app adds a final model page
(`0 !LPUB INSERT MODEL`). The last step ends with a callout. The page must come after the
`0 STEP` that follows `0 !LPUB CALLOUT END`, not between them.

Expected: the model opens without an "Insert Meta" error. The page after step 2 shows the
complete model with the build modification removed, followed by the back cover.

`burst_bom_back.mpd`: the same model, with a bill of materials in its own step and no
`0 !LPUB INSERT PAGE`. Expected: step pages, final model page, bill of materials, back cover.
Add a star burst to the final model page and save: the star stays on that page, and the file now
has `0 !LPUB INSERT DISPLAY_MODEL`, `0 !LPUB INSERT PAGE` and `0 STEP` after the star line.
