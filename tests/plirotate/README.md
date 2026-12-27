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
