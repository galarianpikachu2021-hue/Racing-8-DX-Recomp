# Tires and gliders on the Karts page (More than CTGP) — design

User (2026-12-24): "gliders and tires should be part of the karts section as it is a part of the karts, you can give them separate boxes
for kart, glider and tires"; chose "Replace + new choice": each glider/tire mod can replace its part or be added as a new choice on the
kart screen, like New kart for bodies.

## Goals
- The Karts page has three boxes: Karts (bodies), Tires, Gliders. One import button takes zip / rar / 7z files or packs of them (a rar
  of rars too); what each file holds decides the box.
- A tire or glider entry: Off / Replace / New tire (New glider). Replace swaps the game's part for everyone; New adds a row at the end
  of that kart-screen column with the base part's stats, raced only by the player who picked it.
- A pack with several parts (Drag n Drop: 10 tires) becomes one entry per part. Pictures: the pack's own PNGs (any name containing
  tc_KP_T_<code> / tc_KP_G_<code>), or the part's texture out of a menu.sarc the pack ships; else the base part's picture.
- Two entries replacing the same part: turning one on (Replace) turns the other off, and the mod build keeps the first, never fails.

## Non-goals
- Rendering tire/glider pictures (bodies only, as now). No new hook points (no game rebuild for users).

## How
- Library `<config>/plugins/more-than-ctgp/karts/`: MK_nn bodies, MW_nn tires, MG_nn gliders; info.json {"name", "body"} or
  {"name", "tire": "<code>"} or {"name", "glider": "<code>"}. Codes = the game's ETireID / glider enum (4.0.1 rodata 0x387080 /
  0x38681c): id = index - 1.
- Engine (ctgp_dx.cpp): `KARTRECOMP_KART_SLOTS="MK_05=8,MW_00=11,MG_00=7"`; the kart-screen column events (native 0x474660 /
  0x474bf0 / 0x4c1bfc) add rows for all three kinds; picks per player per kind; each racer's load carries its three picks packed
  (6+5+5 bits, so at most 63 bodies, 31 tires, 31 gliders); Kart/Tire* and Kart/TireTex files come from the racer's tire slot,
  Kart/Wing* / WingTex from its glider slot, any other Kart/ file from its body slot. Row pictures tc_KP_<slug>^l for all kinds.
- Approaches considered: (a) tire/glider as companions of a body only (no own row) — rejected, the user wants their own choice;
  (b) a separate plugin page — rejected, the user wants them in the Karts section.
