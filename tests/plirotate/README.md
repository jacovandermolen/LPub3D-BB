# Turned parts in the parts list

`pli_rotate.mpd` has the steering wheel 3829c01 in a single step, in a step
group with a parts list per step, in a step group with one parts list and in
the bill of materials.

1. Right-click the steering wheel in a parts list and choose
   "Rotate Part in Parts List...". Turn it and press OK.
2. The part is turned in every parts list and in the bill of materials. The
   step images do not change.
3. Restore Defaults shows the wheel towards the reader again, as in the
   supplied `mainApp/extras/pli.mpd`.
4. Cancel changes nothing.

The rotations are stored in a `pli.mpd` in the user's application data folder
(Windows: `%APPDATA%\LPub3D-BB\pli.mpd`), so a new version does not remove them.

## PLI Orientation Editor

Configuration > PLI Orientation Editor lists all parts of the model and of the
supplied `pli.mpd` with their picture.

1. Choose "Parts in the supplied pli.mpd" and the category "Slope": only slopes
   are listed. Search for `plate 2 x 4`: 3020 is found.
2. Turn a part and press OK: the parts lists of the open page are drawn again.
3. "Parts that you turned" lists the parts in your own `pli.mpd`. Restore
   Default of This Part removes the entry.
4. Cancel changes nothing, also when a cover page is displayed.
