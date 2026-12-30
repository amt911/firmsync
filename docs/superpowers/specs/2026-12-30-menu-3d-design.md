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
