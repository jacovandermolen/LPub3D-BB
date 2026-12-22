# Click icon test model

`0 !LPUB INSERT CLICK_ICON [STYLE BURST|TEXT|RAYS] [SCALE s] [OFFSET x y]` draws an
icon that shows where parts click together. OFFSET is the centre of the icon as a
fraction of the assembly image of the step that holds the line.

`click_icon.ldr`:

| Page | Expected |
|------|----------|
| 2 | Star with word in the middle of the assembly image. |
| 3, first step | Word with lines, 1.5 times as large, centred on the top left corner of the image. |
| 3, second step | Lines only, centred on the right edge, and a star (all defaults) in the middle. |

In the app: right click an assembly image, *Insert Click Icon*. The icon appears
where you clicked. Drag it, drag a corner to resize it, and right click it to change
the style or delete it.
