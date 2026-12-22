# Final model page

`callout_last_step.mpd`: Highlight Step is on, so the app adds a final model page
(`0 !LPUB INSERT MODEL`). The last step ends with a callout. The page must come after the
`0 STEP` that follows `0 !LPUB CALLOUT END`, not between them.

Expected: the model opens without an "Insert Meta" error. The page after step 2 shows the
complete model with the build modification removed, followed by the back cover.
