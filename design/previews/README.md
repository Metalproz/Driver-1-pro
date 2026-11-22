# City preview pictures for the Take a Ride selector (Design, 2026-10-14)

Chicago currently shows LA's picture (LA2). This folder holds a Chicago preview in Driver 1's own format and
style, plus first drafts for Havana / Las Vegas / Rio. Generator: `make_previews.py` (sources in
`chicago/work/design_src/`, ripped game data, not in git). Outputs in `out/`:

| file | what |
|---|---|
| `CHICAGO.png`, `CHICAGO_3x.png` | the picture (RGBA, index 0 transparent) |
| `CHICAGO.4bit` | 128 x 228 px (LA2 quad height, Infrastructure 14.10.), 4-bit, two pixels per byte (low nibble = left pixel), 14592 bytes: the VRAM half-page block |
| `CHICAGO.clut` | 16 colours, 15-bit PSX BGR (`<H` each), 32 bytes: the FECLUT entry |
| `mockup_chicago.png` | pasted into the page-2 menu screenshot at the picture quad (160,190) |
| `all_3x.png`, `HAVANA/VEGAS/RIO.png` | the four D2 cities side by side (the three drafts use D2's own low-res city photos; see plan) |

## Driver 1's preview picture format (found 14.10., disc DRIVER/FRNT)
- `FRNT.B1` / `.B2` / `.B3`: banks of raw 4-bit 256x256 texture pages (header = u32 offsets per page,
  0xFFFFFFFF terminator; B1/B2 7 pages, B3 5 pages = 229404 / 163864 bytes).
- `TPDATA.DAT`: 47 entries (36 bytes: name[16] `NAME.TIM`, u32 index, x, y, w, h in VRAM halfwords; a 4-bit
  picture is 4 px per halfword). City pictures: LA2 index 0x11 (x 0, y 0, w 32, h 228), SF2 0x21 (x 32: right
  half, h 228), MIAMI 0x19 (x 32, h 232), NY2 0x1a (x 0, h 232). So a picture = 128 px wide, 228-232 tall,
  one half of a page: LA2+SF2 share B1 page 3, NY2+MIAMI share B1 page 5.
- `FECLUT.CLT`: u32 count (47) + 47 x 32-byte 16-colour CLUTs, indexed by the TPDATA index (0-based).
- FRONTEND.BIN draws the row's picture as one 128x232 quad at (160,190)-(288,422) (QA-3, research_day_music.md);
  the picture-name pointers (MIAMI/SF2/LA2/NY2, used with "%s.TIM") sit at 0x801CE0AC..B8; the plugin's
  Chicago row currently writes LA's picture word (0x801CDFC0 = 0x00C80148) in apply_first_row.
- Style of the four originals: posterised black-and-white photo collage (11 greys, no dither), gold frame
  (two golds 216/160/8 and 208/152/0, 4 px, rounded corners), one landmark breaking the frame (Liberty's crown,
  Miami's palm, LA's star badge), Miami in sepia. Index 0 = transparent, so the frame's outside shows the menu.

## The Chicago picture
Top: Driver 2's own Chicago skyline from its sky panorama (SKY0.RAW, Sears Tower + Hancock), the tower tops
breaking the frame like NY's Liberty. Bottom: a downtown street of the converted city (authentic D2 Chicago
geometry and textures, probe screenshot) with a car, like Miami's picture. Same 16-colour scheme as LA2/SF2
(11 greys + 2 golds + brown + gold highlight). It is deliberately black-and-white: the D1 pictures are, and
colour would single Chicago out on page 2.

## Insertion (Infrastructure; no engine code needed in principle)
1. Append the 14848-byte block as a new half page: FRNT.B1 page 4 left half has free rows (the Training figure
   uses ~37 % of the half) but not a clean 232-row strip; the clean way is an **8th page appended to FRNT.B1**
   (header: add one offset, file +32768 bytes; the file is a relocated disc_user file like chicago.lev, directory
   record patched like SKY.BIN) with CHICAGO at x 0 and room for HAVANA at x 32 (page 9 for VEGAS/RIO).
2. TPDATA.DAT: add an entry `CHICAGO.TIM`, index 47, x 0, y 0, w 32, h 232 (and FECLUT count 47 -> 48 with
   `CHICAGO.clut` appended). If the loader keys the page by entry order rather than the index, Infrastructure
   checks how TPDATA index -> page/x is resolved (the TIM loader in FRONTEND.BIN that reads "%s.TIM").
3. FRONTEND: a 5th picture name "CHICAGO" + its pointer; the plugin's Chicago row sets the picture word to
   the new page/CLUT instead of LA's 0x00C80148 (apply_first_row and the row highlight handler).
   Simplest runtime alternative if the loader is awkward: the plugin uploads the 4-bit block + CLUT straight into
   LA2's VRAM slot while page 2 is shown and restores LA2 on page 1 (no file changes; needs a VRAM write path).
4. Mod-memory / PS1 path: the data is 14.9 KB + 32 B on disc, nothing in RAM: fine for Milestone 8.

## Plan for Havana / Las Vegas / Rio
- Same pipeline per city; the drafts in `out/` use D2's menu photos (CITY.RAW_1..3, 256x219 red dither), which
  are too low-res: usable only as a placeholder behind the greyed rows.
- Final pictures once each city is converted: top = that city's D2 sky panorama landmark band (SKY1 Havana:
  Capitolio/Malecon skyline, SKY2 Las Vegas: the Strip at dusk, SKY3 Rio: Sugarloaf/Corcovado), bottom = a street
  screenshot of the converted city with a D2 car of that city; breakout motif: Havana = a palm/Capitolio dome,
  Vegas = the "Welcome to Fabulous Las Vegas" sign top (D2's own photo has it), Rio = Christ the Redeemer.
  Las Vegas is the one that wants a night version (D2's Vegas is at its best at night); D1's pictures have no
  day/night variants, so one picture per city.
- Greyed rows: the engine draws the highlighted row's picture only, so greyed cities need no picture until they
  become selectable.

## C206 (Design, 06.11.): selector pictures for all 11 rows
Generator `make_c206.py [OUT]` (deterministic; reads the discs via chicago/inputs.py + psxiso.py; contact sheet
`out/c206_sheet_3x.png` = Miami, SF, LA, NY, Newtown, Interview, Desert, Chicago, Havana, Las Vegas, Rio at 3x).
All outputs are 128 px wide, 4-bit, low nibble = left pixel, `.clut` = 16 x 15-bit BGR, index 0 transparent.

| row | file(s) | size | CLUT | source |
|---|---|---|---|---|
| Chicago | `CHICAGO.4bit` + `.clut` | 128x228, 14592 B | sepia ramp + 2 golds + brown + gold hilite | D2 `DRIVER2/GFX/LOADCHIC.TIM` |
| Havana | `HAVANA.4bit` + `.clut` | same | same | `DRIVER2/GFX/LOADHAVA.TIM` |
| Las Vegas | `VEGAS.4bit` + `.clut` | same | same | `DRIVER2/GFX/LOADVEGA.TIM` |
| Rio | `RIO.4bit` + `.clut` | same | same | `DRIVER2/GFX/LOADRIO.TIM` |
| Newtown | `NEWTOWN.4bit` + `.clut` | same | greys + 2 golds + 2 reds (crane) | user ref frame (not disc) |
| Desert | `DESERT.4bit` + `.clut` (re-laid out 228) or `DESERT_asis184.*` | 228 / 184 rows | D1 FECLUT idx 7 | D1 Training picture |
| Interview | `INTERVIEW.4bit` + `.clut` or `INTERVIEW_asis184.*` | 228 / 184 rows | D1 FECLUT idx 16 | D1 Training picture |

D2 loading screens: TIM flag 9 (8-bit), CLUT block 524 B (256 x 15-bit at (0,511)), image 160 halfwords x 512 rows = 320 x 512 px, anamorphic
(`ShowLoadingScreen` shows it as two 256x256 sprites = 512 x 256). Generator resamples to 512x256, then crops two stacked blocks per city
below the "DRIVER 2" logo (avoiding the "Is Loading" text), posterises to the 11-step ramp (sepia, like the sources and D1 Miami), gold frame via
make_previews.compose. Breakout cut-outs (outline + light fill, our own drawings): Chicago = Sears Tower (twin antennas) + Hancock, Havana = palm
(same as the 14.10. palm), Las Vegas = "Welcome to Fabulous Las Vegas" sign top (diamond + star), Rio = Christ the Redeemer. Newtown = repainted
beta frame (road + cop car lower block, sky/walls upper block) with a drawn red lattice crane rising out of the frame top-right.
Also `out/NEWTOWN_clean_ref_4x.png` = denoised 4x version of the user's frame for reference. `out/mockup_c206_chicago.png` = Chicago pasted
into the page-2 menu at (160,190).

D1 Training pictures (FRNT.B1/B2 page order B1 0-6, B2 7-13, B3 14-18; x in halfwords = 4 px):
- DESERT.TIM (TPDATA idx 7): FRNT.B1 page 2, x 16..48 hw (px 64..192), y 0, 128x184, FECLUT idx 7.
- GARAGE.TIM (idx 16, the Interview garage): FRNT.B2 page 3, x 32..64 hw (right half), y 0, 128x184, FECLUT idx 16.
- Both already carry D1's gold frame, but are 184 rows; the selector quad shows 228-232 rows, and the page rows below (184+) hold other art
  (DESERT: SLIDEPSX at y 184..200) so pointing the row at them unchanged would show junk under the picture. Two options: (A) as is, if the quad is
  clipped to 184 rows (not done by the engine today, we think) or the 44 rows below are cleared; (B, recommended) use `DESERT.4bit` / `INTERVIEW.4bit`
  (frame ends kept 1:1, middle 140 rows stretched to 184; same CLUT as the original).

### Wiring spec (Infrastructure)
Same path as CHICAGO today (preview_vblank uploads over LA2's VRAM slot while the row is highlighted): per row upload the `.4bit` (14592 B =
128 x 228 px) into LA2's 32-halfword x 228 slot and the `.clut` (32 B) into LA2's CLUT (FECLUT idx 17 position), restore LA2 on leaving.
Selector rows -> files: Chicago CHICAGO, Havana HAVANA, Las Vegas VEGAS, Rio RIO, Newtown NEWTOWN, Desert DESERT, Interview INTERVIEW.
Desert/Interview alternative with no upload: point the row's picture word at the existing TPDATA entries (DESERT idx 7 / GARAGE idx 16, 184 rows)
but see option A/B above; the engine's four picture names (MIAMI/SF2/LA2/NY2) are looked up as "%s.TIM", so the TPDATA path needs two new names. Disc-derived
pixels (D2 loading screens, D1 Training pictures) must be generated at install time via make_c206.py, never shipped; NEWTOWN is our own repaint of the
user's frame (the frame itself is a video capture: user's call whether it ships).

### C206 v2 (06.11., after Strategy review) - supersedes the crop description above
Sheet `out/c206_sheet_v2_3x.png`. Frame top is now 36 rows down (mp.TOP=36: room for D1-sized breakouts); picture block layout unchanged (128x228, same files/CLUTs; wiring spec above stands).
City backgrounds (disc-read): Chicago = SKY0.RAW skyline band (Sears Tower is cut out of the photo itself: its dark pixels above the frame, gold outline hugging it) over a LOADCHIC street crop;
Havana = SKY1.RAW Malecon hotels + LOADHAVA crop, hand-drawn shaded palm; Las Vegas = LOADVEGA Strip/street crops + hand-drawn shaded Welcome sign (diamond plate, star, pole);
Rio = SKY3.RAW sea/hills + LOADRIO coast crop, hand-drawn shaded Corcovado with Christ the Redeemer on the summit. Newtown crane: shaded reds with the gold outline wrapping it.
People only appear small in the lower blocks. Generator: `make_c206.py` (main2); shading = dark outline / light rim / banded fill in the picture palette; `hug()` = 2 px gold ring.

### C206 v3 (06.11.)
Sheet `out/c206_sheet_v3_3x.png` (v2 sheet replaced). Rio = real SKY3.RAW mountain photo breaking the frame top (dark pixels, gold outline) with a shaded Christ the Redeemer standing on its highest point; Newtown back to v1 layout (sky/walls top, road + car below) with the shaded crane. Formats/names unchanged.

### C206 v4 (06.11., Design #D5, after the user's probe 39 review) - NOT wired yet, Infrastructure decides
Sheet `out/c206_sheet_v4_3x.png` (top row = Driver 1's own MIAMI / SF2 / LA2 / NY2 + Desert + Interview, bottom row = v4). Pictures are written to `out/v4/` by `python make_c206.py --v4 [OUT_DIR]` (function `main4`; main2 and the current package behaviour are unchanged). Same names and formats as v3 (128x228, 4-bit, 16-colour CLUT, index 0 transparent) plus two new files `D1CITIES` and `D2CITIES`.

**Sources (all read from the player's discs at package time, nothing shipped):**
- Chicago / Havana / Las Vegas / Rio: `DRIVER2/GFX/LOADCHIC|LOADHAVA|LOADVEGA|LOADRIO.TIM`. Plain crop of the real screen, no repaint, no breakout, no sky panoramas, no hand-drawn landmarks.
- Newtown: the user's frame `chicago/work/design_src/c206/newtown_user_ref.png` (local, git-ignored), median 3 only, no crane.
- D1CITIES: Driver 1's own `DRIVER/GFX/MLOAD.TIM` (the PAL cover art: Tanner's silhouette, purple car, DRIVER logo; the same art as the user's reference). D2CITIES: `DRIVER2/GFX/FELOAD.TIM` (the Driver 2 loading screen with the faces). The user's reference images were not needed. The red "Back on the streets" cover is not on the discs.
- Desert / Interview: unchanged, D1's Training pictures (no clear improvement found).

**Crops (zoomed out):** a loading screen is 320x512 pixels shown as 512x256. The selector window is 120x184 (portrait), so the widest possible slice is the full 256 rows x 167 columns (scale 0.72 in display space; 1.15x horizontally from the real pixels, which is the most zoomed out that fills the frame). Boxes in 512x256 coordinates: Chicago 188..355, Havana 255..422, Las Vegas 300..467, Rio 140..307; D2CITIES 212..379; D1CITIES 190..329 x 4..213 (the rows below are the progress bar). Pictures are resampled once, straight from the native pixels (Lanczos). The "Is Loading" text and progress bar are inpainted away, only their own strokes. The Driver 2 logo stays in the picture on purpose (it is what makes them read as loading screens). A "below the logo" crop (zoom in) was tried and rejected: it is soft and noisy, which is the quality problem the user named.

**Palette method:** levels on the luminance (0.5 / 99 percent, gamma 0.75 lift, same scale on all channels so colours stay), then 13-colour k-means (seeded along the luminance so the black and highlights survive, green-weighted distance), a light 4x4 ordered dither (9 grey levels) against banding in the dark ramps. Index 0 transparent, 1 = frame gold (208,152,0 = D1's own gold), 2 = rim, 3..15 = the 13 picture colours (3 is the darkest and doubles as the frame's inner line). D1 itself uses 13 to 15 picture colours plus one gold, so the budget is the same. The page-row pictures keep their colours (the purple of D1's cover).

**Verdict vs Driver 1 (judged on the sheet):** sharpness and palette depth sit at the level of D1's Desert and Interview pictures (the same kind of photo, 4-bit, soft ordered dither) and close to SF2 / NY2 in tone range. They are not as graphic as MIAMI / LA2: those are hand-posterised cut-outs with a landmark through the frame, ours are plain photos, which is what the user asked for ("less touched up"). Weak point: the logo letters are cut at the window edge (Chicago "VER", Rio "RIVE"; Havana and Las Vegas read "ER 2"), a side effect of a portrait window on a landscape screen; no breakouts were added because none looked natural. 16 colours are enough for these sepia sources (they hold about 12 real tones). Only the D1 cover (purple + white + black) would gain from 8-bit, a little.
**Alternative if wanted (not needed):** 8-bit CLUT = 64 halfwords x 228 of VRAM (twice LA2's 32) + a 256-entry CLUT row; would remove the dither and the slight banding.

**Wiring spec for the two page rows (Infrastructure):**
- What they are: the last row of each Take a Ride page is a page switch (`R_PAGE`, `driver_chicago.c` s_page1 / s_page2 / s_page2d): page 1 ends with "Driver 2 cities", page 2 ends with "Driver 1 cities". Today they have no picture of their own: the handlers are NOP, so the quad word 0x801D2DB0 keeps what the row before drew (LA's quad after the Desert / Rio row, which shows LA2; Miami's quad when you wrap up from Miami), and `c206_vblank(-1)` restores LA2.
- Mapping: the row that SAYS "Driver 2 cities" (page 1, last row) shows D2CITIES; the row that SAYS "Driver 1 cities" (page 2, last row) shows D1CITIES. Both are 4-bit 128x228, so use the same slot as the other C206 pictures: over LA2's VRAM (512,0) 32 halfwords x 228 + CLUT (960,273).
- Plugin: C206_N 7 -> 9, names "D1CITIES", "D2CITIES" (assets/c206/NAME.bin = 14592 B + 32 B CLUT, same as the others); `c206_pic_of` must return them for `kind == R_PAGE` (page 1 -> D2CITIES, page 2 -> D1CITIES; at the moment `virt == -1` for both), so `c206_vblank` needs the row kind, not only virt. Upload when the cursor lands on the row (same change-only rule as before). Because the quad word is not set by a NOP handler, also write the LA quad when the row is highlighted (`psx_mod_write_word(0x801D2DB0, 0x801D2D60)`, as `apply_first_row` does; the caption words 0x801CDFC4 / 0x801CDFC0 can stay LA's or be cleared) so the picture shows when you arrive from Miami / Chicago. No upload outside the list (C73 rule unchanged).
- Package: `c206_assets()` runs `main4` instead of main2 (e.g. `--v4` or call main4) and copies the two extra files. Nothing else in the package changes. If a file is missing the row keeps today's behaviour.
- Host-only note (M8): same as the other C206 pictures (PS1: two more FRNT pages entries + TPDATA / FECLUT rows).

### C206 v5 (06.11., Design #D5, after Strategy's review of v4) - supersedes v4; wiring spec of the v4 section (page rows, plugin, package) stands, only the call changes to `main5`
Sheet `out/c206_sheet_v5_3x.png` (top row = D1's own previews, bottom row = v5). `python make_c206.py --v5 [OUT_DIR]` (`main5`; default pictures in `out/v5/`; main2 / main4 untouched). Same names and formats (128x228, 4-bit, 32-byte CLUT) as v3 / v4 including D1CITIES and D2CITIES.
- **Overview step:** all six full screens with candidate windows were compared first (LOADCHIC / HAVA / VEGA / RIO, MLOAD, FELOAD). Finding: the loading screens carry the city only as a faint, hazy backdrop under the logo and the faces, so a window of the screen alone does not read as the city.
- **Cities (Chicago, Havana, Las Vegas, Rio):** no logo letters and no big faces anywhere. Top = a skyline strip (50 rows) from the disc's own sky panorama (`DRIVER2/DATA/SKY0/1/2/3.RAW`, the same pixels v3 used, only tinted sepia to match the screen, no repaint), 2 dark seam rows, below it a window of the loading screen BELOW the logo (display y 100..256, 144 wide x 156 high, i.e. 0.83x of the 512x256 screen = zoomed out; windows: Chicago x 360 (street, pedestrians), Havana x 20 (balcony / cars), Las Vegas x 314 (the "VEGAS" sign + two men), Rio x 360 (hills, harbour)). The "Is Loading" text + bar are inpainted (only their strokes). Tone: levels 3 / 99.6 percent, gamma 0.95, light unsharp mask, 13-colour k-means palette + 9-level 4x4 ordered dither. Rio's strip shows the hills (SKY3), Las Vegas's the desert mountains (SKY2); they read less strongly than Chicago / Havana skylines.
- **Newtown:** unchanged from v4 (the user's frame, median 3, no crane).
- **D1CITIES:** D1's own cover art from `DRIVER/GFX/MLOAD.TIM`, recomposed: the whole "DRIVER" logo as a 22-row band on top (width-fit, inset so the rounded corners do not clip it), then Tanner's shoulders + the purple car (the logo-covered torso is skipped; scale 1.2x of flat graphic art; the last row is repeated downwards so the body / white background run on). Colours kept (purple).
- **D2CITIES:** D2's `FELOAD.TIM` loading screen: the whole "DRIVER 2" logo band on top, below it Tanner's face (the window below the logo, 1.03x). Text + bar inpainted.
- **Verdict vs D1:** the four city pictures now read as the cities at a glance (skyline on top, street / sign / hills below) and sit at the sharpness and palette depth of D1's Desert and Interview. They are still photographic, not the high-contrast cut-outs of Miami / LA with a landmark through the frame, and the lower third of each is dark (the loading screens fade to black there). The page-row covers read as the covers (whole logo, Tanner, purple car for D1). 4-bit is enough; 8-bit would only soften the dither.
- **Wiring change vs v4:** `c206_assets()` calls `main5` (arg `--v5` or call it) instead of main4/main2; the plugin side (C206_N 9, D1CITIES / D2CITIES, R_PAGE rows, LA quad word write) is as specified in the v4 section. Needs the sky panoramas (`d2_SKY0..3.RAW` via inputs.path, same as v3 already needs).

### C206 v6 (06.11., Design #D5, after Strategy's review of v5) - supersedes v5; wiring spec of the v4 section stands, `c206_assets()` calls `main6`
Sheet `out/c206_sheet_v6_3x.png` (top row = D1's own previews, bottom row = v6). `python make_c206.py --v6 [OUT_DIR]` (`main6`; default `out/v6/`; main2 / 4 / 5 untouched). Same names, formats and file set as v3 to v5.
- **Source (right one this time):** Driver 2's front-end city select, i.e. what the player sees when picking a city. REDRIVER2 `FEmain.c`: `LoadBackgroundFile("DATA\CITYBACK.RAW")` + `SetupExtraPoly("DATA\CITY.RAW", city)`. `DRIVER2/DATA/CITY.RAW` block `city * 0x8000` (Chicago 0, Havana 1, Las Vegas 2, Rio 3) = 64 halfwords x 219 rows, 4-bit (256 x 219 px, drawn as a 255 x 219 sprite). CLUT = first 16 entries of the 512-byte segment at 0x58000 of `DRIVER2/DATA/CITYBACK.RAW` (LoadBackgroundFile puts segment 11 at VRAM (960,256), which is the sprite's CLUT). Checked: the pictures decode cleanly (Chicago street + Sears Tower, Havana balcony street + car, the Las Vegas sign, Rio with Christ the Redeemer). They are 16 sepia tones with a strong dither, so shrinking them averages the dither out. Needs `DATA/CITY.RAW` + `DATA/CITYBACK.RAW` from a D2 disc at package time (read through inputs + psxiso, never shipped).
- **Crops:** full 219-row height where it fits, in CITY.RAW pixels: Chicago x 45, 143 wide (0.84x: street, tower, car); Havana x 20, 143 wide (balcony, car, people); Las Vegas x 38, 180 wide (0.67x so the whole "LAS VEGAS" sign fits; the missing rows top / bottom repeat as a mirror of the picture's own dark edge); Rio x 8, 150 wide (0.80x, Christ and the hills). All are downscales of native pixels (Lanczos), no upscale anywhere.
- **Tone / palette:** levels 1 / 99.7 percent + gamma 0.85, then 13-colour k-means + the gold frame, no dither. No repaint, no collage, no breakouts. The white shards at the top left come with the original picture.
- **Kept:** Newtown (v4), Desert / Interview (D1's own), D2CITIES (v5). D1CITIES (v5 recomposition: whole "DRIVER" logo band + shoulders + purple car): the logo band is now area-averaged (cv2 INTER_AREA, 114 x 20) instead of Lanczos; the letters read cleanly at 3x.
- **Verdict vs D1:** the four cities now read at a glance (as clearly as D1's Miami / SF / LA / NY do) and are as sharp as D1's Desert / Interview; they are a little darker and lower in contrast than the D1 cut-outs because the source is a dim, moody picture, and they have no landmark through the frame (not added: nothing looked natural). 4-bit is enough (the source itself is 16 colours).
- **v6 tweaks (06.11., Strategy review):** (1) the white / dark suit shards of the interface art at the top of CITY.RAW are left out by not using the top rows (Chicago / Havana 22, Las Vegas 14, Rio 11 rows; windows now Chicago x 50 w 130, Havana x 24 w 130, Las Vegas x 38 w 180, Rio x 0 w 180). (2) Brightness: levels 1 / 99.7 percent with gamma 1.05 (was 0.85), highlights not clipped beyond the top 0.3 percent. (3) Rio: wider window (0.67x like Las Vegas) so the statue sits whole with the bay. Where a wide window is taller than the picture, the missing rows are filled with the edge row's mean colour (a calm dark band like a letterbox); edge-row repeats and blurs were tried and gave streaks / bands. Rio's head still sits close to the top band because the shard rows had to go.
- **v6 final (06.11.):** Las Vegas and Rio no longer crop the top rows: the bright suit-shard pixels in the top-left corner (x 20..64, y 0..28) are inpainted (cv2 Telea, radius 3), so all 219 real rows stay. Where a 0.67x window is taller than the picture, the rows above and below fade from the picture's edge row (softened along x) into the pictures' own near-black (12,10,6) with a smoothstep, a vignette like the dark bottoms of D1's Desert / Interview, no flat band, no streaks. Rio's head sits fully inside the real picture, below the top fade. Chicago and Havana unchanged (top 22 rows left out, no shards).

### C206 8-bit (06.11., Infrastructure #38, after the user's probe 41 review "covers look really bad, colours missing")
- **What was wrong:** the two covers' 16-colour CLUTs held pure black as `0x0000`, which the PS1 GPU treats as TRANSPARENT. D1CITIES' most used colour (Tanner's silhouette) and D2CITIES' dark parts showed the menu's white map through them. The city pictures never had pure black (their darkest is (12, 10, 6)), so they looked right. Fix in `save()` / `clut_bytes()`: a picture colour that rounds to black is written as `0x8000` (black + STP bit; LA's quad is POLY_FT4 code 0x2C, opaque, so the STP bit changes nothing else). Index 0 stays the transparent `0x0000`.
- **8-bit format:** `python make_c206.py --v6 --bpp 8 [OUT]` writes CHICAGO, HAVANA, VEGAS, RIO, NEWTOWN, D1CITIES, D2CITIES as `NAME.8bit` (128 x 228 bytes, one byte per pixel) + `NAME.clut` (256 entries): 0 transparent, 1 frame gold, 2 rim, 3..255 = up to 253 picture colours (median cut on the 5-bit-rounded picture + 6 weighted k-means rounds, sorted by luminance, 3 = darkest = the frame's inner line), no dither. DESERT / INTERVIEW stay Driver 1's own 4-bit pictures (4-bit sources). The 4-bit output (default) is unchanged except the black fix. `--sheet-bpp` writes `c206_sheet_bpp_3x.png` (top row 4-bit, bottom row 8-bit).
- **Package:** `CHI_C206_BPP=8` (build_package `c206_bpp()`): `assets/c206/NAME.bin` = 29184 B pixels + 512 B CLUT = 29696 B for the 8-bit pictures, 14592 + 32 B for the 4-bit ones (the plugin tells them apart by size).
- **VRAM / quad (plugin):** an 8-bit picture fills LA2's AND SF2's slot (VRAM x 512..575, y 0..227, 64 halfwords; only one picture is on screen, SF's row restores SF2), its CLUT goes to (768, 255) (pages 12-15 rows 211..255 are empty in the city list and the Day / Night screen), and while it is up LA's quad (FRONTEND prim 0x801D2D60) gets tpage colour mode 1 (0x0008 -> 0x0088) and that CLUT (0x3FF0). Slot, SF2, CLUT row and the quad words are saved before the first upload and restored for rows without a picture.
- **M8 (PS1-native path):** an 8-bit FRNT page per picture pair + a 256-entry CLUT row + the row's own quad words (tpage 0x0088); budget per picture 29 KB on the CD, nothing in RAM.

### C206 full covers (07.11., Infrastructure #45, after the user's probe 42 review "the Driver 1 / Driver 2 cities previews look very stretched and zoomed in")
- **Why stretched:** v4 / v5 cut the covers in 512 x 256 "display" coordinates. Driver 1 shows MLOAD.TIM at 320 x 480 interlaced, Driver 2 shows FELOAD.TIM at 320 x 512 (REDRIVER2 loadview.c), and the Take a Ride menu runs at 320 x 470 interlaced (LA's quad 128 x 228 at 1:1): all three have the same pixel shape. v5 scaled x by 1.64 and y by 0.51, so the covers were about 3x too wide on screen (and only a chunk of the art).
- **v7 (`v7_pages`, package `CHI_C206_COVERS=full`, the default; `v5` = probe 42's covers):** the whole screen, one area-average scale (same in x and y) into the 120 x 184 window, the small band left over filled from the picture's own edge; no tone change; 8-bit. D1: MLOAD rows 0..479 (what the TV shows) -> 120 x 180; the empty loading-bar trough under the car is redrawn (the figure in its black between rows 417 / 472, white around it). D2: FELOAD 320 x 512 -> 115 x 184, "Is Loading" inpainted.
- **Disc art vs the reference covers:** D1 = the same art as the box (logo, silhouette, purple car, GT logo), laid out wide, plus the Reflections logo, without the PlayStation / PAL bars. D2 = a different picture: FELOAD is the sepia loading screen (logo over two faces and a car); the red box cover is not on the Driver 2 discs.
- Sheet: `out/c206_sheet_covers.png` (`python make_c206.py --v6 --bpp 8 --sheet-covers OUT`): the user's references next to ours, drawn as a 4:3 screen shows them (menu pixels are twice as wide as tall).
- **Update (07.11., Strategy):** D2CITIES now = the user's red box cover `chicago/work/design_src/c206/d2_cover_user_ref.png` (git-ignored, read at package time, never shipped), whole picture in the menu's pixel shape (64 x 184 px of the window), the band = the cover's own red. `CHI_C206_COVERS=feload` (or the file missing) = FELOAD as above.
