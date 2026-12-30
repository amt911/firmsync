# 3D menus — design (2026-12-30)

**Intent.** The user: "me gustaría que tuviera opción 3D en los menús, que por ejemplo sobresalte la opción seleccionada". Approved by the user
the same day ("me parece bien").

**What it does.** The console's own 3D slider is the switch; there is no setting.

- Slider down: nothing changes (800 px top screen, sharp text).
- Slider up: stereoscopic 3D, stronger the higher the slider. The selected row of the Apps list, of the Universal-DB results stands out 6 px at full
  slider; the others stay on the screen. While the selection moves, one row sinks as the next one rises.
- Firmware page: nothing is selected there, so its two cards stand out 2 px and their status pills 4 px. The file picker's card: 2 px.
- The header, the footer and the log are flat. The touch screen has no 3D on any console.

**Limits.** 3D and the 800 px mode exclude each other (libctru `gfx.h`): with the slider up the text is the 400 px one. Consoles without a 3D
screen (Old 2DS, New 2DS XL), an unknown model or a failed read never enter 3D.

**Approaches.** (1) The slider alone — chosen. (2) A switch in the app: repeats the slider. (3) 3D at 800 px: the hardware does not do it.

**My calls.** Whole-pixel parallax only (a bitmap font blurs between pixels), so depth moves in steps of 1 px between the eyes. The approved text also said the
background would sink a little: it is one flat colour, so sinking it cannot be seen, and nothing is done for it. 3D starts at 6 % of the slider and ends below
3 %, so a slider resting on the edge does not flip the mode.

## After the user's test on a console (2026-12-30, same day)

"Es cantoso cuando se activa que baja la resolución de todo… me parece poco que sobresalga tan poco, creo que hay que hacer que el fondo se vaya un poco más al
fondo y que sobresalga más… cuando seleccionas una la sensación es que se levanta (bien), pero se vuelve algo más pequeña". This replaces the depths above.

- **The change of mode.** 400 columns per eye is what the hardware has. The jump is what can go: 3D draws the 800 px mode's own fonts at the same places, each 2x2
  texels averaged into one pixel, so no letter changes shape or moves; and the depth follows the slider over 250 ms, both ways, before 3D goes off.
- **Depth**, in px at full slider: background -10, rows -6, header, footer and log 0, cards 5, pills 9, selected row 10 (16 from the others, it was 6).
- **A background to sink**: faint scattered dots, only in 3D. Not a grid: the eyes can match a regular pattern with itself, at a wrong depth.
- **The selected row grows 4.5 % as it rises.** Coming nearer without growing reads as shrinking. The rows are 10 px narrower on each side, to leave room.

## After v0.12.0 on a console (2026-12-30)

"Se hacen más estrechas las opciones de apps y en el fondo hay residuos como estrellas… cuando seleccionas uno todavía se ve raro, como muy para arriba, demasiado,
y se ve que es más pequeño". The dots and the narrower rows are gone. This replaces the depths, the growth and the background above; the softer change stays.

- **Why it looked smaller**: the rows went from 384 to 364 px, so 4.5 % more was still less than without 3D; and 16 px of parallax need 5 % (3DS) to 7 % (XL).
- **Why it was too much**: 16 px put the row 2.6 times its own height in front of the others.
- **Depth**, px at full slider: rows -4, selected row 0 (4 apart), Firmware cards -4, pills 0, header, footer, log and scroll bar 0.
- **The selected row** is the same width as the others plus 2 px each side, 4 px taller, and lighter. Its contents are not scaled. There is no room to make up for all
  of the width (it would take 10 to 13 px); height, frame and brightness carry it.
- **Chosen on a console** by the user between two test builds ("me gusta más la versión B"). The other had rows -6, selected row 2, 1 px each side.
