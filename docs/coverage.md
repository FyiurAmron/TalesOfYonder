# B1 routine coverage in B2 (engine/port)

This index lists every `fn_*`/`sub_*` routine defined in
`engine/asm/swreg/src/swreg.asm` (750 routines; definitions are
the lines matching `^(fn|sub)_[0-9A-F]+:`) and records where
each one lands in the B2 sources in `engine/port/`, or why it
has no B2 counterpart.

What this file is, and is not:

- It is an implementation inventory plus a B1 source-inspection
  classification. Each row gives a B2 pointer (impl), an asm
  inspection result (inspect), or both (`impl+inspect`); see
  Evidence kinds below.
- It is not, by itself, a behavioural demonstration against B1.
  A `PORTED` row records a B2 pointer, or an inspected inlining
  into a ported caller. Behavioural comparison against the B1
  executable (`engine/c/`) is claimed only where the
  Compared-vs-B1 section, or an appendix entry, names a tracked
  checker, golden, or test that performs that comparison.
  Where no such pointer is named, read the row as impl/inspect
  only.

Counts: PORTED=660, PLATFORM=36, IRRELEVANT=54, MISSING=0,
total=750 unique routines. The MISSING count is a statement
about this index's rows, not a statement about any milestone.

Method: parse each routine body in the asm; record asm
callers/callees and dispatch-table references; search the B2
sources, headers, and tests for the routine name or address in
a B1-reference context; flag DOS/BIOS/port and
file/EMS/sound/input service bodies as PLATFORM; classify the
unreferenced remainder by segment cluster and caller/callee
evidence in the asm. Appendix entries record the cluster-level
reasoning for rows that rest on manual classification rather
than a direct B2 mention.

A “B2 mention” points to a file containing the routine name or its hex
address in a shared comment. Search for the address in the named file.
A mention locates code; only a behavioral test checks what it does.

Evidence kinds (the `kind` column):

- `impl` -- implementation inventory: the basis names a B2
  file, symbol, or subsystem said to implement (or inline) the
  routine. This shows where to look in B2; it does not by
  itself show B1-identical behaviour.
- `inspect` -- source inspection of the asm: callers/callees,
  dispatch-table references, gating conditions, stub shape, or
  PLATFORM service shape in `swreg.asm`. Used for IRRELEVANT
  and PLATFORM rows, and for inlined helpers.
- `impl+inspect` -- an inlined helper: asm inspection gives
  its callers, and the basis identifies the B2 caller/cluster
  into which it was inlined.
- Compared-vs-B1 executable evidence is not a per-row kind in
  the table; it appears only in the Compared-vs-B1 section
  and in appendix entries that name a tracked gate (`vs-B1:`).

Classes:

- PORTED: a B2 implementation pointer is recorded, or asm
  inspection shows the routine inlined into a ported
  caller/cluster. The basis column gives the B2 file:line or
  the cluster/subsystem.
- PLATFORM: DOS/BIOS/EMS/file/sound/input/video service
  replaced by the B2 platform layer (`engine/port/` boot/file/
  pcx/palette/protocol and `engine/port/tools/`); the basis
  records the inspected service shape.
- IRRELEVANT: asm inspection found a bare stub or a routine
  unreachable in the shipped binary (no asm callers and no
  dispatch-table references, as recorded in the basis).
- MISSING: gameplay/menu functionality with no B2 equivalent.
  The definition is retained so the scheme stays explicit; no
  row in this index uses it.

| routine | segment | asm lines | class | basis | kind |
|---|---|---|---|---|---|
| fn_00000 | S0000 | 510 | PORTED | B2 mention engine/port/include/yt2/ingamemenu.h | impl |
| sub_005C3 | S0000 | 337 | PORTED | main-loop handlers in tool_play.c session dispatch (entry is a no-op fragment) | impl |
| fn_00952 | S0095 | 413 | PORTED | F8 help browser orchestrator implemented in tool_play.c (help_open, PLAY_SCAN_F8) | impl |
| fn_00E6C | S00E6 | 25 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_00EA6 | S00E6 | 17 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_00ECD | S00E6 | 40 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_00F3B | S00E6 | 3 | IRRELEVANT | no asm callers/table refs; tiny stub | inspect |
| fn_00F42 | S00E6 | 47 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_00FBA | S00E6 | 353 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| sub_013DB | S00E6 | 14 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_013FF | S00E6 | 46 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_01488 | S0148 | 108 | PORTED | yt2_intro_credits in intro.c, wired to titlemenu hit4/R | impl |
| sub_0160C | S0148 | 10 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0162A | S0148 | 7 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_01639 | S0148 | 10 | PORTED | credits/rules helpers ported in intro.c (yt2_intro_credits) | impl |
| sub_0164C | S0148 | 10 | PORTED | credits/rules helpers ported in intro.c (yt2_intro_credits) | impl |
| sub_0165F | S0148 | 46 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_016D6 | S0148 | 8 | PORTED | credits/rules helpers ported in intro.c (yt2_intro_credits) | impl |
| sub_016E1 | S0148 | 8 | PORTED | credits/rules helpers ported in intro.c (yt2_intro_credits) | impl |
| sub_016EC | S0148 | 9 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_01702 | S0148 | 5 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_0170F | S0148 | 5 | PORTED | B2 mention engine/port/src/intro.c | impl |
| fn_0171C | S0171 | 190 | PORTED | stairs-completion show ported in combat.c (combat_stairs_show) | impl |
| fn_01A63 | S0171 | 2 | IRRELEVANT | bare ret stub fragment, no callers | inspect |
| sub_01A64 | S0171 | 7 | PORTED | intro logo/attract cluster ported in intro.c/titlemenu.c | impl |
| sub_01A72 | S0171 | 28 | PORTED | stairs-completion show ported in combat.c (combat_stairs_show) | impl |
| sub_01AEE | S0171 | 15 | PORTED | stairs-completion show ported in combat.c (combat_stairs_show) | impl |
| sub_01B28 | S0171 | 10 | PORTED | stairs-completion show ported in combat.c (combat_stairs_show) | impl |
| sub_01B45 | S0171 | 6 | PORTED | intro logo/attract cluster ported in intro.c/titlemenu.c | impl |
| sub_01B56 | S0171 | 38 | PORTED | intro logo/attract cluster ported in intro.c/titlemenu.c | impl |
| sub_01BBA | S0171 | 8 | PORTED | intro logo/attract cluster ported in intro.c/titlemenu.c | impl |
| sub_01BCA | S0171 | 11 | PORTED | intro logo/attract cluster ported in intro.c/titlemenu.c | impl |
| fn_01BE8 | S01BE | 119 | PORTED | B2 mention engine/port/include/yt2/titlemenu.h | impl |
| sub_01D84 | S01BE | 38 | PORTED | B2 mention engine/port/include/yt2/file.h | impl |
| sub_01DFC | S01BE | 90 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_02001 | S01BE | 14 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_02032 | S01BE | 14 | PORTED | inlined helper; callers: fn_01BE8 | impl+inspect |
| sub_02064 | S01BE | 62 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_02158 | S01BE | 14 | PORTED | inlined helper; callers: fn_01BE8 | impl+inspect |
| sub_02189 | S01BE | 14 | PORTED | inlined helper; callers: fn_01BE8 | impl+inspect |
| sub_021BA | S01BE | 16 | PORTED | inlined helper; callers: fn_01BE8 | impl+inspect |
| sub_021FB | S01BE | 14 | PORTED | inlined helper; callers: fn_01BE8 | impl+inspect |
| sub_0222C | S01BE | 22 | PORTED | inlined helper; callers: fn_01BE8 | impl+inspect |
| fn_02262 | S0226 | 83 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_02892 | S0289 | 103 | PORTED | B2 mention engine/port/src/tool_play.c | impl |
| sub_029A4 | S0289 | 59 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| sub_02A6A | S0289 | 49 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| sub_02AE6 | S0289 | 49 | PORTED | B2 mention engine/port/src/tool_play.c | impl |
| sub_02B67 | S0289 | 41 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| sub_02BDB | S0289 | 107 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| sub_02CBE | S0289 | 8 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| sub_02CCF | S0289 | 17 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| sub_02CFB | S0289 | 14 | PORTED | inlined in help-list navigation (window follows selection), tool_play.c play_key | impl |
| sub_02D22 | S0289 | 15 | PORTED | inlined in help-list navigation (window follows selection), tool_play.c play_key | impl |
| sub_02D4A | S0289 | 17 | PORTED | F8 list-menu engine reimplemented over the scene suite in tool_play.c (play_help_key/play_help_click) | impl |
| fn_02D6C | S02D6 | 15 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| fn_02D9E | S02D6 | 43 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_02E27 | S02D6 | 40 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_02E9B | S02D6 | 43 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_02F24 | S02D6 | 26 | PORTED | spell viewer dispatch via scene suite (spell_detail_render_index) in tool_play help | impl |
| fn_02F86 | S02D6 | 21 | PORTED | map viewer dispatch via catalog/mapview scenes in tool_play help | impl |
| fn_02FC3 | S02D6 | 19 | PORTED | monster viewer dispatch via monsters scene in tool_play help | impl |
| fn_03000 | S02D6 | 28 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| fn_0305C | S02D6 | 34 | IRRELEVANT | dead: unreachable in shipped binary (sole caller fn_1BFFC gated off by fn_00000==1; fn_04932: callers gated by boot-set v_5064&1) | inspect |
| sub_030BD | S02D6 | 16 | IRRELEVANT | dead: unreachable in shipped binary (sole caller fn_1BFFC gated off by fn_00000==1; fn_04932: callers gated by boot-set v_5064&1) | inspect |
| fn_03100 | S02D6 | 15 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03132 | S02D6 | 39 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_0319D | S02D6 | 42 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03215 | S02D6 | 78 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_0339A | S02D6 | 17 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_033E2 | S02D6 | 17 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_0342A | S02D6 | 37 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_034B9 | S02D6 | 37 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_03532 | S02D6 | 17 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_03575 | S02D6 | 25 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_035CE | S02D6 | 17 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_0360E | S02D6 | 26 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_03672 | S02D6 | 37 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03709 | S02D6 | 37 | IRRELEVANT | dead: unreachable in shipped binary (sole caller fn_1BFFC gated off by fn_00000==1; fn_04932: callers gated by boot-set v_5064&1) | inspect |
| sub_037A0 | S02D6 | 140 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_03988 | S02D6 | 63 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03A66 | S02D6 | 21 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03A94 | S02D6 | 31 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03ACF | S02D6 | 150 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03CE1 | S02D6 | 19 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03D28 | S02D6 | 53 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03E08 | S02D6 | 7 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_03E18 | S02D6 | 109 | PORTED | F1 map grid/cursor in mapview.c/tool_play.c | impl |
| sub_03F6B | S02D6 | 28 | PORTED | B2 mention engine/port/include/yt2/mapview.h | impl |
| sub_03FE4 | S02D6 | 18 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_04022 | S02D6 | 323 | PORTED | B2 mention engine/port/include/yt2/monster_detail.h | impl |
| sub_044B7 | S02D6 | 49 | PORTED | F2 monster detail main in monster_detail.c | impl |
| sub_04573 | S02D6 | 56 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_04621 | S02D6 | 15 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_04648 | S02D6 | 16 | PORTED | B2 mention engine/port/src/item_detail.c | impl |
| sub_0467C | S02D6 | 21 | PORTED | B2 mention engine/port/src/monster_detail.c | impl |
| sub_046BF | S02D6 | 21 | PORTED | B2 mention engine/port/src/item_detail.c | impl |
| sub_046FB | S02D6 | 17 | PORTED | B2 mention engine/port/src/monster_detail.c | impl |
| sub_04733 | S02D6 | 48 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_047B4 | S02D6 | 13 | PORTED | B2 mention engine/port/src/monster_detail.c | impl |
| sub_047DD | S02D6 | 27 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_04826 | S02D6 | 48 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_048A7 | S02D6 | 13 | PORTED | item/catalog/cluebook page helpers ported in items.c/catalog.c/cluebook.c/item_detail.c | impl |
| sub_048D0 | S02D6 | 25 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_04932 | S0493 | 10 | IRRELEVANT | dead: unreachable in shipped binary (sole caller fn_1BFFC gated off by fn_00000==1; fn_04932: callers gated by boot-set v_5064&1) | inspect |
| fn_0495A | S0493 | 13 | PORTED | inlined helper; callers: sub_03E18,fn_04F7C | impl+inspect |
| fn_0496E | S0493 | 28 | PORTED | B2 mention engine/port/src/item_detail.c | impl |
| fn_049CF | S0493 | 22 | PORTED | text helper inlined in dialogue.c | impl |
| fn_04A1F | S0493 | 25 | PORTED | popup paint helper inlined in B2 dialogue/combat prompts | impl |
| fn_04A81 | S0493 | 69 | PORTED | B2 mention engine/port/src/cluebook.c | impl |
| fn_04B70 | S0493 | 76 | PORTED | generic menu/list input inlined in B2 item pages (items.c) | impl |
| fn_04C46 | S0493 | 35 | PORTED | inlined helper; callers: fn_00952,fn_1BFFC | impl+inspect |
| fn_04C9A | S0493 | 138 | PORTED | state restore semantics via play_state nesting + D-menu snapshot in tool_play.c | impl |
| fn_04E04 | S0493 | 135 | PORTED | state save superseded by play_state nesting (help_open preserves the session) | impl |
| fn_04F2A | S0493 | 36 | PORTED | inlined helper; callers: fn_00952,fn_1BFFC | impl+inspect |
| fn_04F7C | S0493 | 22 | PORTED | B2 mention engine/port/src/item_detail.c | impl |
| fn_04FD9 | S0493 | 65 | PORTED | help backdrop via cluebook/viewer renders in tool_play help | impl |
| fn_050C4 | S050C | 11 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_050DF | S050C | 10 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_050FD | S050C | 32 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_05177 | S050C | 7 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_05185 | S050C | 109 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| fn_052B1 | S050C | 8 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_052BF | S050C | 172 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_054B1 | S050C | 667 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_05D5B | S050C | 145 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_05FC7 | S050C | 10 | PORTED | inlined helper; callers: sub_052BF,sub_06070 | impl+inspect |
| sub_05FDA | S050C | 10 | PORTED | inlined helper; callers: sub_052BF,sub_054B1,sub_0607B | impl+inspect |
| sub_05FED | S050C | 46 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_06064 | S050C | 9 | PORTED | inlined helper; callers: sub_060A5,sub_060B6 | impl+inspect |
| sub_06070 | S050C | 8 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_0607B | S050C | 8 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_06086 | S050C | 6 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_06097 | S050C | 6 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_060A5 | S050C | 7 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_060B6 | S050C | 9 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_060CD | S050C | 5 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_060DA | S050C | 5 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_060E7 | S050C | 38 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_0614B | S050C | 8 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_0615B | S050C | 11 | PORTED | B2 mention engine/port/src/intro.c | impl |
| fn_0617A | S0617 | 32 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_061EA | S0617 | 10 | PORTED | helper fragment of ported gate-star cluster (intro.c) | impl |
| sub_06208 | S0617 | 6 | PORTED | B2 mention engine/port/src/intro.c | impl |
| sub_0621C | S0617 | 7 | PORTED | inlined helper; callers: sub_06208,sub_06280 | impl+inspect |
| sub_0622A | S0617 | 28 | PORTED | inlined helper; callers: fn_0617A | impl+inspect |
| sub_06280 | S0617 | 24 | PORTED | B2 mention engine/port/src/intro.c | impl |
| fn_062DD | S0617 | 6 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_062EE | S062E | 32 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_06382 | S0638 | 78 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_06493 | S0638 | 378 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0690D | S0638 | 149 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_06AC5 | S0638 | 119 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_06BEF | S0638 | 59 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_06C82 | S0638 | 111 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_06DD9 | S0638 | 23 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_06E0B | S0638 | 21 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_06E36 | S0638 | 23 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_06EA4 | S06EA | 89 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_06F6A | S06F6 | 17 | PORTED | text helper inlined in B2 pages | impl |
| fn_06F86 | S06F8 | 51 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_06FF0 | S06FF | 17 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_07010 | S0701 | 76 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_070C6 | S070C | 26 | PORTED | BCD/value copy helper inlined in dialogue.c price arms | impl |
| fn_070EA | S070E | 197 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_07328 | S070E | 14 | PORTED | chest modal helpers ported in combat.c | impl |
| sub_07342 | S070E | 52 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_073E3 | S070E | 244 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_076AC | S070E | 32 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_07727 | S070E | 55 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_077C4 | S070E | 52 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_0784D | S070E | 82 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0795E | S070E | 88 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_07A66 | S070E | 47 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_07AD9 | S070E | 21 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_07B1D | S070E | 13 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_07B45 | S070E | 43 | PORTED | chest modal helpers ported in combat.c | impl |
| sub_07BC1 | S070E | 24 | PORTED | chest modal helpers ported in combat.c | impl |
| sub_07C1F | S070E | 18 | PORTED | chest modal helpers ported in combat.c | impl |
| fn_07C4A | S07C4 | 330 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_08070 | S0807 | 54 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_080F9 | S0807 | 17 | PORTED | B2 mention engine/port/src/item_detail.c | impl |
| fn_08120 | S0812 | 27 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_0814D | S0812 | 22 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_08172 | S0812 | 85 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_08253 | S0812 | 34 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_082BD | S0812 | 17 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_082E2 | S0812 | 12 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_08300 | S0812 | 7 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0830F | S0812 | 50 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_08386 | S0812 | 48 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_083FA | S0812 | 66 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0849C | S0812 | 22 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_085CA | S085C | 52 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_08668 | S085C | 68 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_08763 | S085C | 502 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_08D3F | S085C | 254 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_09032 | S085C | 21 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0908B | S085C | 11 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_090A0 | S085C | 50 | PORTED | pack UI helpers ported in combat.c | impl |
| sub_09157 | S085C | 9 | PORTED | pack UI helpers ported in combat.c | impl |
| sub_09175 | S085C | 13 | PORTED | pack UI helpers ported in combat.c | impl |
| sub_091AF | S085C | 30 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_091F9 | S085C | 5 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_09206 | S085C | 50 | PORTED | pack UI helpers ported in combat.c | impl |
| sub_092C2 | S085C | 21 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_092F2 | S085C | 24 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_0932A | S085C | 43 | PORTED | pack UI helpers ported in combat.c | impl |
| sub_093D4 | S085C | 53 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_09484 | S0948 | 136 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_09619 | S0948 | 193 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0982E | S0948 | 19 | PORTED | B2 mention engine/port/include/yt2/classes.h | impl |
| sub_09855 | S0948 | 14 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0987F | S0948 | 110 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_09A1D | S0948 | 46 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_09ADC | S09AD | 18 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_09B02 | S09AD | 15 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_09B1C | S09AD | 25 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_09B42 | S09AD | 32 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| sub_09B79 | S09AD | 52 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| fn_09C04 | S09AD | 33 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| fn_09C46 | S09AD | 48 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_09CAC | S09AD | 63 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_09D41 | S09AD | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_09D67 | S09AD | 111 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| fn_09E69 | S09AD | 20 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| fn_09E95 | S09AD | 20 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| fn_09EC1 | S09AD | 15 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| sub_09EDB | S09AD | 41 | PORTED | number-format / party-init helpers inlined in item_detail.c/dialogue.c/party.c | impl |
| fn_09F1C | S09F1 | 179 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_0A111 | S09F1 | 25 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_0A14B | S09F1 | 64 | PORTED | award/learn staging helpers ported in dialogue.c/combat.c | impl |
| sub_0A213 | S09F1 | 26 | PORTED | award/learn staging helpers ported in dialogue.c/combat.c | impl |
| sub_0A25B | S09F1 | 53 | PORTED | award/learn staging helpers ported in dialogue.c/combat.c | impl |
| sub_0A2F9 | S09F1 | 35 | PORTED | award/learn staging helpers ported in dialogue.c/combat.c | impl |
| fn_0A35A | S0A35 | 63 | PORTED | ground-drop container flush (fn_0A35A) ported in combat.c | impl |
| sub_0A3E6 | S0A35 | 15 | PORTED | ground-drop flush in combat.c drop-confirm path (pack_flush_member) | impl |
| sub_0A412 | S0A35 | 9 | PORTED | ground-drop container flush (fn_0A35A) ported in combat.c | impl |
| sub_0A430 | S0A35 | 6 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_0A444 | S0A44 | 35 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0A4B6 | S0A4B | 70 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0A58B | S0A4B | 72 | PORTED | password prompt paint ported in combat.c | impl |
| sub_0A648 | S0A4B | 12 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0A66C | S0A4B | 18 | PORTED | timer-consume loop ported in combat.c (combat_transfer_apply) | impl |
| fn_0A692 | S0A69 | 11 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0A6BC | S0A6B | 103 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0A834 | S0A83 | 228 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0AACC | S0AAC | 38 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0AB18 | S0AAC | 2 | IRRELEVANT | no asm callers/table refs; tiny stub | inspect |
| fn_0AB19 | S0AAC | 32 | PORTED | B2 mention engine/port/src/dialogue.c | impl |
| fn_0AB61 | S0AAC | 55 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_0ABEC | S0AAC | 89 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_0ACF5 | S0AAC | 39 | PORTED | B2 mention engine/port/include/yt2/paperdoll.h | impl |
| fn_0AD46 | S0AD4 | 33 | PORTED | inlined helper; callers: fn_09F1C | impl+inspect |
| fn_0AD9D | S0AD4 | 125 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_0AEE9 | S0AD4 | 19 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0AF12 | S0AD4 | 30 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0AF63 | S0AD4 | 32 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0AFBE | S0AFB | 21 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0B00F | S0AFB | 97 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0B195 | S0AFB | 27 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0B20D | S0AFB | 32 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B25A | S0AFB | 27 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0B2D2 | S0AFB | 22 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B30B | S0AFB | 27 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0B383 | S0AFB | 25 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0B3D2 | S0B3D | 104 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0B4EE | S0B4E | 34 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_0B540 | S0B54 | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0B588 | S0B58 | 88 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0B6A0 | S0B58 | 15 | PORTED | dialogue object helper ported in dialogue.c | impl |
| fn_0B6C3 | S0B58 | 72 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B7A4 | S0B58 | 14 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B7C8 | S0B58 | 11 | PORTED | dialogue object helper ported in dialogue.c | impl |
| fn_0B7DD | S0B58 | 20 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B810 | S0B58 | 36 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B86B | S0B58 | 21 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B8A3 | S0B58 | 19 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0B8DE | S0B58 | 63 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B971 | S0B58 | 15 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0B9B4 | S0B58 | 42 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0BA35 | S0B58 | 64 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0BAFB | S0B58 | 40 | PORTED | B2 mention engine/port/src/dialogue.c | impl |
| sub_0BB5C | S0B58 | 69 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0BC0E | S0B58 | 63 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0BCB3 | S0B58 | 212 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0BF67 | S0B58 | 81 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0C05A | S0B58 | 143 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0C1E9 | S0B58 | 346 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0C64F | S0B58 | 194 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0C8CF | S0B58 | 51 | PORTED | dialogue object helper ported in dialogue.c | impl |
| fn_0C956 | S0B58 | 148 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0CB2A | S0B58 | 70 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0CBFD | S0B58 | 49 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0CC8A | S0B58 | 11 | PORTED | dialogue object helper ported in dialogue.c | impl |
| fn_0CCB9 | S0B58 | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0CCF4 | S0B58 | 16 | PORTED | dialogue object helper ported in dialogue.c | impl |
| sub_0CD36 | S0B58 | 14 | PORTED | dialogue object helper ported in dialogue.c | impl |
| sub_0CD5E | S0B58 | 13 | PORTED | dialogue object helper ported in dialogue.c | impl |
| fn_0CD82 | S0CD8 | 81 | PORTED | enhance/repair eligibility (fn_0CD82) ported in combat.c | impl |
| fn_0CE82 | S0CE8 | 70 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0CF31 | S0CE8 | 40 | PORTED | held-item lookup (fn_0CE82) helpers ported in dialogue.c/combat.c | impl |
| sub_0CF91 | S0CE8 | 52 | PORTED | held-item lookup (fn_0CE82) helpers ported in dialogue.c/combat.c | impl |
| sub_0D016 | S0CE8 | 46 | PORTED | held-item lookup (fn_0CE82) helpers ported in dialogue.c/combat.c | impl |
| sub_0D08E | S0CE8 | 33 | PORTED | held-item lookup (fn_0CE82) helpers ported in dialogue.c/combat.c | impl |
| fn_0D0E4 | S0D0E | 16 | PORTED | inlined helper; callers: fn_07C4A,sub_0F38A | impl+inspect |
| fn_0D1DE | S0D1D | 21 | PORTED | B2 mention engine/port/include/yt2/paperdoll.h | impl |
| fn_0D20C | S0D20 | 44 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_0D25E | S0D25 | 30 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_0D29A | S0D29 | 87 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| fn_0D36C | S0D36 | 213 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| fn_0D620 | S0D62 | 328 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_0DA9F | S0D62 | 43 | PORTED | scout/room helper ported in room.c/combat.c | impl |
| sub_0DB4D | S0D62 | 30 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0DB94 | S0D62 | 12 | PORTED | scout/room helper ported in room.c/combat.c | impl |
| sub_0DBAA | S0D62 | 14 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0DBC8 | S0D62 | 89 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0DCDB | S0D62 | 79 | PORTED | potion staging in combat_potion_attack_resolve (fn_1AFF2 &1 arm) | impl |
| sub_0DDDB | S0D62 | 38 | PORTED | scout/room helper ported in room.c/combat.c | impl |
| sub_0DE2E | S0D62 | 15 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0DE48 | S0DE4 | 418 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_0E30F | S0DE4 | 87 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0E3ED | S0DE4 | 36 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0E44D | S0DE4 | 25 | PORTED | inlined helper; callers: sub_0E6AE | impl+inspect |
| sub_0E4A8 | S0DE4 | 7 | PORTED | inlined helper; callers: sub_0E517 | impl+inspect |
| sub_0E4BE | S0DE4 | 26 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E517 | S0DE4 | 55 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E5AF | S0DE4 | 24 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E5DB | S0DE4 | 23 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E612 | S0DE4 | 11 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E63E | S0DE4 | 9 | PORTED | inlined helper; callers: fn_0DE48 | impl+inspect |
| sub_0E662 | S0DE4 | 11 | PORTED | inlined helper; callers: fn_0DE48 | impl+inspect |
| sub_0E68A | S0DE4 | 8 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E6AE | S0DE4 | 50 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_0E783 | S0DE4 | 17 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_0E7B2 | S0E7B | 204 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0EAAB | S0E7B | 80 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_0EB80 | S0E7B | 29 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_0EBD6 | S0EBD | 529 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_0F2C0 | S0EBD | 39 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_0F356 | S0EBD | 16 | PORTED | B2 mention engine/port/include/yt2/ingamemenu.h | impl |
| sub_0F38A | S0EBD | 12 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F3AB | S0EBD | 24 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F3E7 | S0EBD | 9 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F40A | S0EBD | 56 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F49D | S0EBD | 83 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F58A | S0EBD | 54 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F63B | S0EBD | 16 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F684 | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F69F | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F6BA | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F6D5 | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F6F0 | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F70B | S0EBD | 8 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F72C | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F747 | S0EBD | 7 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F762 | S0EBD | 26 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F7B1 | S0EBD | 10 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F7C9 | S0EBD | 25 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0F823 | S0EBD | 160 | PORTED | B2 mention engine/port/include/yt2/ingamemenu.h | impl |
| sub_0FAA8 | S0EBD | 18 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0FAEB | S0EBD | 15 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0FB19 | S0EBD | 23 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| sub_0FB61 | S0EBD | 23 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| fn_0FE63 | S0FBA | 8 | PORTED | timer/sky tick functions ported in room.c (timer flush/tick, sky select) | impl |
| fn_0FE77 | S0FBA | 60 | PORTED | timer/sky tick functions ported in room.c (timer flush/tick, sky select) | impl |
| fn_0FF27 | S0FBA | 7 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_0FF3B | S0FBA | 5 | PORTED | timer/sky tick functions ported in room.c (timer flush/tick, sky select) | impl |
| sub_0FF48 | S0FBA | 60 | PORTED | timer/sky tick functions ported in room.c (timer flush/tick, sky select) | impl |
| sub_0FFD5 | S0FBA | 38 | PORTED | timer/sky tick functions ported in room.c (timer flush/tick, sky select) | impl |
| sub_1002E | S0FBA | 30 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_10073 | S0FBA | 38 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_100F3 | S0FBA | 117 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| sub_10208 | S0FBA | 52 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_10294 | S1029 | 228 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1056F | S1029 | 37 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_105D0 | S1029 | 17 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10608 | S1029 | 9 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1061B | S1029 | 8 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1062A | S1029 | 21 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10670 | S1029 | 11 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1069F | S1029 | 11 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_106CE | S1029 | 21 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10714 | S1029 | 26 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10747 | S1029 | 22 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10794 | S1029 | 24 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_107E4 | S1029 | 19 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1081F | S1029 | 15 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1084A | S1029 | 15 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10876 | S1029 | 27 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_108C4 | S1029 | 40 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10930 | S1029 | 27 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1097F | S1029 | 60 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10A3B | S1029 | 30 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_10AAC | S1029 | 24 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_10AEE | S10AE | 46 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_10B7E | S10AE | 31 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_10BE4 | S10AE | 9 | PORTED | inlined helper; callers: fn_10AEE,fn_10B7E | impl+inspect |
| fn_10BF6 | S10BF | 227 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_10E42 | S10E4 | 13 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_10E6A | S10E4 | 17 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_10EA0 | S10E4 | 14 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_10EB2 | S10E4 | 32 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_10F10 | S10E4 | 23 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_10F53 | S10E4 | 67 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_11036 | S10E4 | 23 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_11078 | S10E4 | 106 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_111DB | S10E4 | 32 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_11239 | S10E4 | 104 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1134C | S10E4 | 25 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_113A3 | S10E4 | 5 | PORTED | inlined helper; callers: sub_11239 | impl+inspect |
| sub_113AB | S10E4 | 45 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1143B | S10E4 | 53 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_114DC | S10E4 | 21 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1150F | S10E4 | 13 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1152A | S10E4 | 66 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_115F8 | S10E4 | 17 | PORTED | inlined helper; callers: sub_1152A | impl+inspect |
| sub_11620 | S10E4 | 92 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_11718 | S10E4 | 26 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_11754 | S1175 | 25 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_117AC | S1175 | 51 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_11836 | S1175 | 56 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_118C0 | S1175 | 20 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_11914 | S1191 | 78 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_11A11 | S1191 | 44 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_11A93 | S1191 | 44 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_11B00 | S11B0 | 166 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_11CA1 | S11B0 | 9 | PORTED | inlined helper; callers: fn_11B00 | impl+inspect |
| sub_11CBA | S11B0 | 10 | PORTED | inlined helper; callers: fn_11B00 | impl+inspect |
| sub_11CE3 | S11B0 | 11 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| fn_11D04 | S11D0 | 206 | PORTED | receipt body ported in combat.c (combat_item_receipt) | impl |
| fn_11F83 | S11D0 | 17 | PORTED | B2 mention engine/port/include/yt2/items.h | impl |
| fn_11FCC | S11FC | 33 | PORTED | B2 mention engine/port/src/tool_play.c | impl |
| fn_1203A | S11FC | 34 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_12097 | S11FC | 8 | PORTED | inlined helper; callers: fn_1203A | impl+inspect |
| sub_120AE | S11FC | 8 | PORTED | inlined helper; callers: fn_1203A | impl+inspect |
| sub_120C5 | S11FC | 13 | PORTED | room text helper ported in room.c cluster | impl |
| fn_120EC | S120E | 43 | PORTED | overhead-map modal ported in mapview.c/tool_play.c | impl |
| fn_1217B | S120E | 190 | PORTED | overhead-map modal ported in mapview.c/tool_play.c | impl |
| fn_123E9 | S120E | 24 | PORTED | B2 mention engine/port/src/tool_play.c | impl |
| fn_1244A | S120E | 43 | PORTED | overhead-map modal ported in mapview.c/tool_play.c | impl |
| sub_124AA | S120E | 62 | PORTED | overhead-map modal ported in mapview.c/tool_play.c | impl |
| sub_1255F | S120E | 33 | PORTED | overhead-map modal ported in mapview.c/tool_play.c | impl |
| fn_125C6 | S120E | 2 | IRRELEVANT | no asm callers/table refs; tiny stub | inspect |
| sub_125C7 | S120E | 14 | PORTED | B2 mention engine/port/src/tool_play.c | impl |
| fn_12602 | S1260 | 14 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_1261F | S1260 | 40 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_12691 | S1260 | 30 | PORTED | B2 mention engine/port/src/create.c | impl |
| fn_126DE | S1260 | 27 | PORTED | room window load ported in room.c | impl |
| fn_1270C | S1260 | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1274F | S1260 | 140 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_128FB | S1260 | 9 | PORTED | B2 mention engine/port/include/yt2/ingamemenu.h | impl |
| sub_1291F | S1260 | 64 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_12A06 | S1260 | 68 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_12A96 | S12A9 | 41 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_12AFF | S12A9 | 19 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_12B29 | S12A9 | 124 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_12C93 | S12A9 | 60 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_12D3F | S12A9 | 23 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_12D72 | S12D7 | 98 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_12E82 | S12D7 | 17 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_12EA0 | S12D7 | 37 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_12EFF | S12D7 | 28 | PORTED | formal-entry monster-buffer helpers ported in combat.c | impl |
| sub_12F48 | S12D7 | 27 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_12F8F | S12D7 | 24 | PORTED | formal-entry monster-buffer helpers ported in combat.c | impl |
| fn_12FC6 | S12D7 | 10 | PORTED | formal-entry monster-buffer helpers ported in combat.c | impl |
| fn_12FF7 | S12D7 | 32 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_13056 | S12D7 | 333 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_13420 | S12D7 | 17 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_13447 | S12D7 | 13 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1345B | S12D7 | 101 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_135B2 | S12D7 | 30 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1360F | S12D7 | 16 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_13645 | S12D7 | 72 | PORTED | formal-entry monster-buffer helpers ported in combat.c | impl |
| fn_136DA | S12D7 | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_136FF | S12D7 | 29 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1374C | S12D7 | 54 | PORTED | formal-entry monster-buffer helpers ported in combat.c | impl |
| sub_137BD | S12D7 | 23 | PORTED | formal-entry monster-buffer helpers ported in combat.c | impl |
| sub_137E9 | S12D7 | 154 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_13D7A | S13D7 | 18 | PORTED | leaf text helper inlined in B2 pages/menus | impl |
| fn_13D92 | S13D9 | 22 | PORTED | B2 mention engine/port/src/create.c | impl |
| fn_13DC2 | S13D9 | 31 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_13E08 | S13D9 | 20 | PORTED | B2 mention engine/port/src/create.c | impl |
| fn_13E2F | S13D9 | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_13E74 | S13D9 | 13 | PORTED | B2 mention engine/port/src/create.c | impl |
| fn_13E8C | S13D9 | 21 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_13EBA | S13D9 | 8 | PORTED | leaf text helper inlined in B2 pages | impl |
| fn_13EC4 | S13EC | 35 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| fn_13F2E | S13EC | 231 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_1426E | S13EC | 361 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_146A1 | S13EC | 28 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_146D9 | S13EC | 7 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_146E9 | S13EC | 135 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_148C4 | S13EC | 302 | PORTED | B2 mention engine/port/include/yt2/paperdoll.h | impl |
| sub_14CA1 | S13EC | 52 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_14D71 | S13EC | 128 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_14F08 | S13EC | 59 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_14FC3 | S13EC | 30 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_15046 | S13EC | 182 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_15312 | S13EC | 24 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_15365 | S13EC | 15 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_153A7 | S13EC | 14 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_153D1 | S13EC | 14 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_153FB | S13EC | 13 | PORTED | inlined helper; callers: sub_1585A | impl+inspect |
| sub_15419 | S13EC | 145 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_15605 | S13EC | 121 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_1576C | S13EC | 49 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_157E2 | S13EC | 27 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_1585A | S13EC | 20 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_158AB | S13EC | 14 | PORTED | B2 mention engine/port/src/create.c | impl |
| sub_158DD | S13EC | 23 | PORTED | inlined helper; callers: fn_13F2E,sub_146E9,sub_148C4,sub_14D71 | impl+inspect |
| fn_1591E | S1591 | 27 | PORTED | inlined helper; callers: fn_0E7B2,fn_10BF6 | impl+inspect |
| fn_1596C | S1596 | 65 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_15A06 | S15A0 | 21 | PORTED | B2 mention engine/port/include/yt2/item_detail.h | impl |
| fn_15A22 | S15A2 | 23 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_15A42 | S15A4 | 7 | PORTED | hourglass number format ported in combat.c (fn_18709) | impl |
| fn_15A56 | S15A5 | 54 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_15AD5 | S15A5 | 36 | PORTED | inlined helper; callers: fn_15A56 | impl+inspect |
| sub_15B2E | S15A5 | 31 | PORTED | clock/save helper inlined in clock.c/file.c cluster | impl |
| fn_15D7C | S15D7 | 7 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| fn_15D89 | S15D7 | 23 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_15DC2 | S15DC | 22 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| sub_15DFD | S15DC | 75 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| sub_15EAE | S15DC | 17 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| sub_15EDD | S15DC | 32 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| sub_15F1F | S15DC | 53 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| sub_15F71 | S15DC | 24 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_15FBC | S15FB | 37 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_16024 | S15FB | 16 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_16044 | S1604 | 118 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_16171 | S1604 | 39 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1620A | S1604 | 49 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_16292 | S1604 | 67 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1636E | S1604 | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_163E1 | S1604 | 17 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16420 | S1604 | 53 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_164DD | S1604 | 24 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_16532 | S1653 | 35 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_1658F | S1653 | 134 | PORTED | B2 mention engine/port/include/yt2/paperdoll.h | impl |
| fn_1672C | S1653 | 185 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_16925 | S1653 | 221 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| fn_16BB9 | S1653 | 24 | PORTED | inlined helper; callers: sub_091AF | impl+inspect |
| sub_16BE4 | S1653 | 54 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| sub_16C88 | S1653 | 18 | PORTED | inlined helper; callers: fn_1658F | impl+inspect |
| sub_16CB7 | S1653 | 28 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16D00 | S1653 | 14 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16D2B | S1653 | 14 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16D56 | S1653 | 9 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| sub_16D74 | S1653 | 8 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16D8B | S1653 | 11 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16DB0 | S1653 | 26 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_16E04 | S1653 | 17 | PORTED | B2 mention engine/port/include/yt2/paperdoll.h | impl |
| sub_16E38 | S1653 | 16 | PORTED | B2 mention engine/port/include/yt2/paperdoll.h | impl |
| sub_16E64 | S1653 | 125 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| sub_16F85 | S1653 | 97 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| sub_1705F | S1653 | 65 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| sub_1711E | S1653 | 6 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| sub_17132 | S1653 | 37 | PORTED | B2 mention engine/port/src/paperdoll.c | impl |
| fn_171AE | S171A | 24 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| sub_1720B | S171A | 30 | PORTED | inlined helper; callers: fn_171AE | impl+inspect |
| fn_17264 | S1726 | 50 | IRRELEVANT | no asm callers or table refs; unreachable in shipped binary | inspect |
| fn_17321 | S1726 | 57 | IRRELEVANT | no asm callers or table refs; unreachable in shipped binary | inspect |
| fn_173F8 | S1726 | 58 | IRRELEVANT | no asm callers or table refs; unreachable in shipped binary | inspect |
| fn_174D3 | S1726 | 37 | IRRELEVANT | no asm callers or table refs; unreachable in shipped binary | inspect |
| fn_1755C | S1755 | 62 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_1760E | S1755 | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1765A | S1755 | 34 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_176EC | S1755 | 151 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1789B | S1755 | 69 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_17951 | S1755 | 17 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1797C | S1797 | 45 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| fn_179C4 | S179C | 169 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_17BD5 | S179C | 38 | PORTED | consumption helpers (fn_179C4) ported in dialogue.c | impl |
| sub_17C3C | S179C | 26 | PORTED | consumption helpers (fn_179C4) ported in dialogue.c | impl |
| sub_17C7F | S179C | 9 | PORTED | consumption helpers (fn_179C4) ported in dialogue.c | impl |
| sub_17C9D | S179C | 48 | PORTED | consumption helpers (fn_179C4) ported in dialogue.c | impl |
| fn_17D2C | S17D2 | 21 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_17D5A | S17D5 | 185 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_17F30 | S17F3 | 7 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_17F3A | S17F3 | 7 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_17F44 | S17F3 | 7 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_17F4E | S17F3 | 6 | PORTED | inlined helper; callers: fn_0BCB3,fn_0BF67 | impl+inspect |
| fn_17F56 | S17F3 | 6 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_17F5E | S17F3 | 6 | PORTED | inlined helper; callers: fn_0C1E9,sub_1576C,fn_1DC94 | impl+inspect |
| fn_17F66 | S17F3 | 6 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_17F6E | S17F3 | 6 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_17F76 | S17F3 | 6 | PORTED | spellbook-bit test inlined in yt2_dialogue_spell_list (dialogue.c); proves cast list reads spellbook only | impl |
| sub_17F7E | S17F3 | 24 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| sub_17FA8 | S17F3 | 24 | PORTED | B2 mention engine/port/src/dialogue.c | impl |
| sub_17FD1 | S17F3 | 24 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| fn_17FFC | S17FF | 13 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_1801D | S17FF | 10 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_1803B | S17FF | 10 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18059 | S17FF | 23 | PORTED | B2 mention engine/port/src/lore_tables.c | impl |
| fn_1808E | S17FF | 13 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_180AF | S17FF | 13 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_180D0 | S17FF | 17 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_180F9 | S17FF | 17 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18122 | S17FF | 13 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_18143 | S17FF | 13 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_18164 | S17FF | 13 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_18185 | S17FF | 13 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_181A6 | S17FF | 10 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_181C4 | S17FF | 10 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_181E2 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18200 | S17FF | 12 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_1821A | S17FF | 11 | PORTED | B2 mention engine/port/include/yt2/intro.h | impl |
| fn_18233 | S17FF | 23 | PORTED | B2 mention engine/port/src/lore_tables.c | impl |
| fn_18268 | S17FF | 14 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_1828A | S17FF | 23 | PORTED | B2 mention engine/port/src/lore_tables.c | impl |
| fn_182BF | S17FF | 23 | PORTED | B2 mention engine/port/src/lore_tables.c | impl |
| fn_182F4 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18312 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18330 | S17FF | 13 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_1834F | S17FF | 13 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_1836E | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1838A | S17FF | 12 | PORTED | B2 mention engine/port/src/ingamemenu.c | impl |
| fn_183A4 | S17FF | 11 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_183BD | S17FF | 17 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_183E6 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18404 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18422 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18440 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1845E | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1847C | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1849A | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_184B8 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_184D6 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_184F0 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1850E | S17FF | 12 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_1852C | S17FF | 12 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_1854A | S17FF | 15 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1856A | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_18584 | S17FF | 12 | PLATFORM | file/EMS window helpers replaced by B2 file layer | inspect |
| fn_1859E | S1859 | 68 | IRRELEVANT | dead: callerless gated debug-overlay paint | inspect |
| sub_186A2 | S1859 | 7 | IRRELEVANT | retf stub; trailing paint code unreachable | inspect |
| sub_186B6 | S186B | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_18709 | S186B | 45 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_187B0 | S187B | 30 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_18C1C | S18C1 | 27 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_18F17 | S18C6 | 113 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_18FF4 | S18FF | 19 | PORTED | leaf text helper inlined in B2 pages/menus | impl |
| fn_19010 | S1901 | 96 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_1912E | S1901 | 31 | PORTED | B2 mention engine/port/src/dialogue.c | impl |
| fn_1916C | S1916 | 82 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1922E | S1922 | 16 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_1924B | S1922 | 23 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_19299 | S1922 | 222 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_19593 | S1922 | 37 | PORTED | inlined helper; callers: fn_0E7B2,fn_10073 | impl+inspect |
| fn_195DA | S1922 | 35 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_19636 | S1922 | 73 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_1973D | S1922 | 70 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_197F3 | S1922 | 21 | PORTED | inlined helper; callers: sub_1973D | impl+inspect |
| sub_19831 | S1922 | 108 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1995A | S1922 | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_199A8 | S199A | 28 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_199FB | S199A | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_19A3D | S199A | 55 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_19AC4 | S19AC | 25 | PORTED | password-target helpers ported in combat.c | impl |
| sub_19AF6 | S19AC | 11 | PORTED | password-target helpers ported in combat.c | impl |
| sub_19B18 | S19AC | 14 | PORTED | password-target helpers ported in combat.c | impl |
| fn_19B42 | S19B4 | 140 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_19CD2 | S19CD | 114 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_19E12 | S19E1 | 274 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_1A03C | S19E1 | 53 | PORTED | B2 mention engine/port/include/yt2/text.h | impl |
| fn_1A0A0 | S19E1 | 5 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_1A0A9 | S19E1 | 518 | PORTED | B2 mention engine/port/include/yt2/world.h | impl |
| fn_1A590 | S19E1 | 103 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1A696 | S19E1 | 15 | PORTED | picture/text helpers ported in pcx.c/text.c/combat.c | impl |
| fn_1A6B5 | S19E1 | 113 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_1A7B1 | S19E1 | 310 | PORTED | potion/scroll apply helpers ported in dialogue.c (spot-checked) | impl |
| sub_1AA4A | S19E1 | 37 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_1AA84 | S19E1 | 23 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| sub_1AAB5 | S19E1 | 22 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1AAD6 | S19E1 | 41 | PORTED | picture/text helpers ported in pcx.c/text.c/combat.c | impl |
| sub_1AB23 | S19E1 | 54 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1AB91 | S19E1 | 44 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1ABED | S19E1 | 25 | PORTED | B2 mention engine/port/src/room.c | impl |
| sub_1AC1B | S19E1 | 9 | PORTED | picture/text helpers ported in pcx.c/text.c/combat.c | impl |
| sub_1AC27 | S19E1 | 80 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_1ACF8 | S19E1 | 5 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_1AD00 | S1AD0 | 25 | PORTED | zero-pad strip inlined in dialogue.c format helpers | impl |
| fn_1AD22 | S1AD2 | 130 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1AEAE | S1AEA | 38 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_1AF1C | S1AEA | 20 | PORTED | inlined helper; callers: fn_1AEAE | impl+inspect |
| fn_1AF47 | S1AEA | 60 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1AFF2 | S1AEA | 241 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B2CC | S1AEA | 29 | PORTED | inlined helper; callers: fn_1AFF2 | impl+inspect |
| sub_1B32E | S1AEA | 18 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B36A | S1AEA | 13 | PORTED | inlined helper; callers: fn_1AEAE,fn_1AF47,fn_1AFF2 | impl+inspect |
| fn_1B382 | S1B38 | 14 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B3B4 | S1B38 | 10 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1B3D6 | S1B3D | 82 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B4C8 | S1B3D | 34 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B552 | S1B3D | 25 | PORTED | inlined helper; callers: fn_1B3D6 | impl+inspect |
| sub_1B5C3 | S1B3D | 25 | PORTED | inlined helper; callers: fn_1B3D6 | impl+inspect |
| sub_1B634 | S1B3D | 49 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B6E9 | S1B3D | 11 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B719 | S1B3D | 79 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1B869 | S1B3D | 38 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_1B91E | S1B91 | 67 | PORTED | B2 mention engine/port/src/room.c | impl |
| fn_1B9D0 | S1B9D | 139 | PORTED | B2 mention engine/port/include/yt2/savefile.h | impl |
| fn_1BBF0 | S1BBF | 61 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| sub_1BCB7 | S1BBF | 8 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BCD3 | S1BBF | 8 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BCEF | S1BBF | 8 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BD0B | S1BBF | 8 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BD27 | S1BBF | 56 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BE00 | S1BBF | 32 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BE71 | S1BBF | 32 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BEE2 | S1BBF | 40 | PORTED | lore pager helpers (fn_1BBF0) ported in combat.c/lore_tables.c | impl |
| sub_1BF6E | S1BBF | 49 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1BFFC | S1BFF | 51 | IRRELEVANT | dead: unreachable in shipped binary (sole caller fn_1BFFC gated off by fn_00000==1; fn_04932: callers gated by boot-set v_5064&1) | inspect |
| fn_1C09C | S1C09 | 21 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_1C0DA | S1C0D | 14 | PORTED | B2 mention engine/port/include/yt2/room.h | impl |
| fn_1C10F | S1C0D | 24 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C154 | S1C0D | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C192 | S1C0D | 33 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_1C1D1 | S1C0D | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C211 | S1C0D | 19 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C230 | S1C0D | 19 | IRRELEVANT | dead: zero asm callers/table refs | inspect |
| fn_1C250 | S1C0D | 33 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C290 | S1C0D | 15 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C2AC | S1C0D | 71 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1C354 | S1C35 | 185 | PORTED | B2 mention engine/port/include/yt2/create.h | impl |
| sub_1C576 | S1C35 | 50 | PORTED | B2 mention engine/port/include/yt2/party.h | impl |
| sub_1C5F6 | S1C35 | 26 | PORTED | inlined helper; callers: fn_1C354 | impl+inspect |
| fn_1C64A | S1C64 | 79 | PORTED | B2 mention engine/port/include/yt2/combat.h | impl |
| fn_1C738 | S1C73 | 1339 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_1D7AA | S1C73 | 2 | IRRELEVANT | no asm callers/table refs; tiny stub | inspect |
| sub_1D7AB | S1C73 | 14 | PORTED | cast-picker helper inlined in combat.c | impl |
| sub_1D7CF | S1C73 | 14 | PORTED | cast-picker helper inlined in combat.c | impl |
| sub_1D7FC | S1C73 | 135 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_1D9AA | S1C73 | 39 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1DA16 | S1C73 | 9 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1DA38 | S1C73 | 15 | PORTED | cast-picker helper inlined in combat.c | impl |
| sub_1DA62 | S1C73 | 29 | PORTED | cast-picker helper inlined in combat.c | impl |
| sub_1DAAA | S1C73 | 20 | PORTED | cast-picker helper inlined in combat.c | impl |
| sub_1DAD2 | S1C73 | 14 | PORTED | cast-picker helper inlined in combat.c | impl |
| sub_1DAF0 | S1C73 | 54 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| sub_1DB81 | S1C73 | 16 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1DBB2 | S1DBB | 52 | PLATFORM | DOS/BIOS/file/sound/input service or calls only platform services | inspect |
| fn_1DC08 | S1DBB | 15 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |
| fn_1DC1A | S1DC1 | 16 | PORTED | B2 mention engine/port/include/yt2/dialogue.h | impl |
| fn_1DC44 | S1DC4 | 31 | PORTED | B2 mention engine/port/src/combat.c | impl |
| fn_1DC94 | S1DC9 | 98 | PORTED | B2 mention engine/port/src/combat.c | impl |
| sub_1DDE1 | S1DC9 | 27 | PORTED | inlined helper; callers: fn_1DC94 | impl+inspect |
| sub_1DE24 | S1DC9 | 14 | PORTED | inlined helper; callers: fn_1DC94 | impl+inspect |
| sub_1DE43 | S1DC9 | 11 | PORTED | inlined helper; callers: fn_1DC94 | impl+inspect |
| fn_1DE6B | S1DC9 | 18 | IRRELEVANT | dead: unreachable in shipped binary (zero external callers/table refs) | inspect |

## Compared-vs-B1 executable evidence (tracked pointers)

The paired checks below use the executable built from `engine/c/`
(`build/c/yt2game`) or quiescent goldens obtained from it. Each checks
only the inputs and observations named here.

| area | tracked pointer | what running it compares |
|---|---|---|
| Intro/attract behaviour | `engine/port/tests/check_intro.py` | behavioural checker: the caller supplies a B1 reference log and a B2 log (`--artifacts`, `--audio`, `--rows`); the checker docstring lists what is compared and what timing is left floating |
| Combat/chest/cast/pack quiescent actions | `tests/port-combat/run.sh`, `tests/port-cancel/run.sh` | B2 per-action bytes/SFX/palette/masked video vs B1 quiescent goldens (`tests/port-combat/check.py`); prompt cancel vs the B1 `fn_0795E` cancel path |
| Explore/UI screenshots | `tests/sshot/run.sh` (`b1.py`, `b2.py`, `compare.py`) | B1-captured vs B2-live frames: byte-identical indices required in the listed UI regions; the 3D scene is excluded (see `compare.py`) |
| Stairs ending | `engine/port/tests/stairs_compare.py` | B1 and B2 show sequence, selected palette spans, sound effects and exit; see the script for its scope. |
| Music (first track) | `tests/port-music/run.sh` | B1 `build/c/yt2game` first-track ordered tuples vs B2 (`test_music` tuples); no DRO or asm capture participates |

Other regression checks cover save round-tripping, `yt2saveinfo` output,
unit fixtures, historical frame hashes, stream decoding and client replay.
Those checks do not establish equivalence with a running `yt2game`.

## Appendix: manual-classification evidence by segment

Every routine whose PORTED/PLATFORM/IRRELEVANT verdict rests on
manual cluster classification (not a direct B2 mention), grouped
by segment. `impl:` names the B2 file/symbol, `inspect:` records
the B1 asm fact, `vs-B1:` names a tracked gate from the
Compared-vs-B1 section. Absence of `vs-B1:` means no tracked
comparison is claimed for that cluster.

### S0000 (1)
Routines: sub_005C3
Evidence: impl: `tool_play.c` session dispatch handles the main-loop
 key/scan dispatch for this block; inspect: the `sub_005C3` entry
 fragment itself is a no-op.

### S0095 (1)
Routines: fn_00952
Evidence: impl: `tool_play.c` (`help_open`, `PLAY_SCAN_F8`) implements the
 F8 help browser, including the D-menu round-trip in session
 dispatch; unit: `engine/port/tests/test_cluebook.c`.

### S00E6 (1)
Routines: fn_00F3B
Evidence: inspect: `fn_00F3B` is a dead tail fragment (status store +
 `retf`) with zero asm refs; the live setter sits inside
 `fn_00EA6`.

### S0148 (5)
Routines: fn_01488, sub_01639, sub_0164C, sub_016D6, sub_016E1
Evidence: impl: `intro.c` (`yt2_intro_credits`) for the credits cluster,
 wired to the title hit4/R path; unit:
 `engine/port/tests/test_intro.c` credits/titlemenu tests.

### S0171 (10)
Routines: fn_0171C, fn_01A63, sub_01A64, sub_01A72, sub_01AEE, sub_01B28,
 sub_01B45, sub_01B56, sub_01BBA, sub_01BCA
Evidence: impl: logo/attract cluster in `intro.c`/`titlemenu.c`; stairs-show
 cluster (`fn_0171C` and helpers) in `combat.c`
 (`combat_stairs_show`). inspect: `fn_01A63` is a bare `ret`
 fragment with no callers. vs-B1: intro/attract via
 `engine/port/tests/check_intro.py` (see Compared-vs-B1 section);
 stairs: `engine/port/tests/stairs_compare.py` drives the ending on both
 engines. Its checks are limited to the reported scene and palette checkpoints.

### S01BE (6)
Routines: sub_02032, sub_02158, sub_02189, sub_021BA, sub_021FB, sub_0222C
Evidence: inspect: boot scan helpers -- EMS page map + 9093h file-record
 setup in `sub_02064`, slot-record scans in these subs. impl:
 boot/file helpers in `engine/port/src/boot.c`; vs-B1/unit: boot
 scenes and the `yt2p-tests` boot suite in
 `engine/port/tests/run.sh`. Title TAB (`fn_04B70` result 9)
 returns `YT2_INTRO_TRANSITION_CLUEBOOK` and runs the help browser
 in `tool_play.c` (`play_title_cluebook`), ESC/EXIT back to the
 title menu.

### S0289 (9)
Routines: sub_029A4, sub_02A6A, sub_02B67, sub_02BDB, sub_02CBE, sub_02CCF,
 sub_02CFB, sub_02D22, sub_02D4A
Evidence: impl: F8 list-menu engine over the scene suite in `tool_play.c`
 (`play_help_key`/`play_help_click`). The F1-F6 picker/detail
 screens are rendered by `engine/port/tests/run.sh` tools
 (`yt2p-catalog`, `yt2p-mapview`, `yt2p-monsters`, `yt2p-spells`,
 `yt2p-classes`, `yt2p-items`); unit: `test_cluebook.c`,
 `test_mapview.c`, `test_monster_detail.c`, `test_spells.c`,
 `test_items.c` in `engine/port/tests/`.

### S02D6 (27)
Routines: fn_02D6C, fn_02F24, fn_02F86, fn_02FC3, fn_03000, fn_0305C,
 fn_03100, sub_030BD, sub_03132, sub_0319D, sub_03215, sub_0339A,
 sub_033E2, sub_03672, sub_03709, sub_03988, sub_03A66, sub_03A94,
 sub_03ACF, sub_03CE1, sub_03D28, sub_03E08, sub_03E18, sub_03FE4,
 sub_044B7, sub_04621, sub_048A7
Evidence: impl: item/catalog/cluebook page helpers in
 `items.c`/`catalog.c`/`cluebook.c`/`item_detail.c`, monster detail
 in `monster_detail.c`, map grid in `mapview.c`/`tool_play.c`;
 remaining subs are bodies inside those mains. Screens rendered by
 `engine/port/tests/run.sh`; unit: `test_items.c`,
 `test_monster_detail.c`, `test_mapview.c`, `test_cluebook.c` in
 `engine/port/tests/`.

### S0493 (10)
Routines: fn_04932, fn_0495A, fn_049CF, fn_04A1F, fn_04B70, fn_04C46,
 fn_04C9A, fn_04E04, fn_04F2A, fn_04FD9
Evidence: impl: menu/popup helpers inlined in B2 menus (`tool_play.c`,
 `dialogue.c`, `items.c`); inspect: `fn_04932` is the SFX3/text
 fragment at (0x23,0x10) gated as recorded in its table row,
 `fn_04B70` is the F-key/ESC result mapper inlined in the item
 pages. Unit: `test_cluebook.c`, `test_items.c`,
 `test_ingamemenu.c` in `engine/port/tests/`.

### S050C (4)
Routines: fn_052B1, sub_05FC7, sub_05FDA, sub_06064
Evidence: impl: signed sprite compares and fade handling in `intro.c`;
 inspect: `fn_052B1` is a dead fallthrough skipped on both sides
 (see its table row). unit: `engine/port/tests/test_intro.c`
 signed-edge and ESC-pending fade vectors.

### S0617 (4)
Routines: sub_061EA, sub_0621C, sub_0622A, fn_062DD (IRRELEVANT: self-loop
 only)
Evidence: Gate-star: hold/poll order as in the asm; v_50F6 save/restore
 implemented in yt2_intro_gate_star (fn_0617A push/pop),
 unit-pinned in test_intro.

### S06F6 (1)
Routines: fn_06F6A
Evidence: impl: `fn_06F6A` rtrim inlined at typed call sites; inspect:
 shipped-data scan shows no item/monster record has an empty first
 field with a nonempty second, and trailing-empty collapses by
 rtrim in both.

### S0701 (1)
Routines: fn_07010
Evidence: PLATFORM: DOS command-line switches. impl:
 `yt2_boot_switches_scan` in `boot.c` (pinned in `test_boot.c`) parses
 explicit switches when present: /B recorded, /W intro variant
 (canonical default, --no-flag-w reaches the bare form), /NOM /NOS
 mask the sound banks, /P parsed then inert, as in the shipped code
 (start clears the bit before any consumer; --flag-p in tool_intro
 remains the B2 extension). Native B2 runs without DOS switches
 or /B.

### S070C (1)
Routines: fn_070C6
Evidence: impl: `fn_070C6` (append-with-end-return) inlined as bounded
 appends; inspect (shipped data): dialogue price_line[40] fits
 max-u32 BCD pieces (39+NUL), fits fields (<=15 chars) fit [48].

### S070E (4)
Routines: fn_07328, sub_07B45, sub_07BC1, sub_07C1F
Evidence: impl: chest modal helpers in `combat.c`. vs-B1: chest actions in
 `tests/port-combat/run.sh` goldens.

### S085C (5)
Routines: sub_090A0, sub_09157, sub_09175, sub_09206, sub_0932A
Evidence: impl: pack UI helpers in `combat.c`. vs-B1:
 pack-open/pickup/drop/SPACEBAR steps in `tests/sshot/run.sh` (pack
 steps) and `tests/port-combat/run.sh`; unit:
 `engine/port/tests/test_combat.c` pack flow.

### S09AD (7)
Routines: fn_09C04, fn_09D67, fn_09E69, fn_09E95, fn_09EC1, sub_09B79,
 sub_09EDB
Evidence: impl: number-format/party-init helpers inlined in
 `item_detail.c`/`dialogue.c`/`party.c`; formatted numbers appear
 in the F2/F5 screens rendered by `engine/port/tests/run.sh`. unit:
 `test_combat.c`, `test_dialogue.c`, `test_party.c` in
 `engine/port/tests/`.

### S09F1 (4)
Routines: fn_0A14B, sub_0A213, sub_0A25B, sub_0A2F9
Evidence: impl: `fn_0A14B` idle producer as `yt2_combat_idle_effects` in
 `combat.c` (40-call cadence, effect-2/effect-14 legs, survival alt
 leg; consumer `fn_08172` ported); award/learn staging helpers in
 `dialogue.c`/`combat.c`. unit: `engine/port/tests/test_combat.c`,
 `test_dialogue.c`.

### S0A35 (4)
Routines: fn_0A35A, sub_0A3E6, sub_0A412, sub_0A430
Evidence: impl: ground-drop container flush in `combat.c`
 (`pack_flush_member`, drop-confirm path). unit:
 `engine/port/tests/test_combat.c` (both branches).

### S0A4B (2)
Routines: sub_0A58B, sub_0A66C
Evidence: impl: password prompt paint and timer-consume loop in `combat.c`
 (`combat_transfer_apply`). unit:
 `engine/port/tests/test_combat.c`.

### S0AAC (1)
Routines: fn_0AB18
Evidence: fn_0AB18 is a bare ret fragment with zero refs (preceding retf);
 no B2 counterpart needed.

### S0AD4 (1)
Routines: fn_0AD46
Evidence: fn_0AD46 bonus-entry builder: creation no-op (inspect: all 8
 take-list items have adds index 0); in-game equip bonuses apply
 via `combat_item_bonus_apply`; vs-B1: the equip paths in
 `tests/port-combat/run.sh` goldens.

### S0B58 (7)
Routines: fn_0B7C8, fn_0CC8A, sub_0B6A0, sub_0C8CF, sub_0CCF4, sub_0CD36,
 sub_0CD5E
Evidence: impl: dialogue object helpers in `dialogue.c`. unit:
 `engine/port/tests/test_dialogue.c`.

### S0CD8 (1)
Routines: fn_0CD82
Evidence: fn_0CD82 price: yt2_dialogue_sell_price mirrors the asm thresholds
 and discounts (dialogue.c); used by shop take, temple exchange and
 receipts.

### S0CE8 (4)
Routines: sub_0CF31, sub_0CF91, sub_0D016, sub_0D08E
Evidence: impl: held-item lookup helpers (`fn_0CE82` cluster) in
 `dialogue.c`/`combat.c`; M-modal refusal text via `sub_125C7`
 equivalent in `combat.c`. vs-B1: the overhead-map/M steps in
 `tests/sshot/run.sh`.

### S0D0E (1)
Routines: fn_0D0E4
Evidence: impl: `fn_0D0E4` blank-fill helper inlined as memset + opaque draw
 in `ingamemenu.c`/`create.c`.

### S0D20 (1)
Routines: fn_0D20C
Evidence: inspect: `fn_0D20C` unreachable -- zero external asm callers (see
 table row); the live slot-name editor is the separate
 `ingamemenu.c` cluster.

### S0D62 (4)
Routines: sub_0DA9F, sub_0DB94, sub_0DCDB, sub_0DDDB
Evidence: impl: scout/room helpers in `room.c`/`combat.c`
 (`combat_timer_transform` order for `sub_10BE4` is under S10AE).
 unit: `engine/port/tests/test_room.c`, `test_combat.c`.

### S0DE4 (4)
Routines: sub_0E44D, sub_0E4A8, sub_0E63E, sub_0E662
Evidence: impl: cast paint helpers and row-cost formatting in `combat.c`
 (plain-decimal costs for `sub_0E4A8`; empty-slot scan break in
 `sub_0E5AF`; F-key target pick in `sub_0E662`); `sub_0E63E` is
 presentation repaint subsumed by its caller. vs-B1: cast actions
 in `tests/port-combat/run.sh`.

### S0FBA (5)
Routines: fn_0FE63, fn_0FE77, fn_0FF3B, sub_0FF48, sub_0FFD5
Evidence: impl: party-buffer swap and timer/sky tick helpers in `room.c`,
 exercised by the ingamemenu continue path in
 `engine/port/tests/run.sh`; unit: `test_room.c`, `test_savefile.c`
 in `engine/port/tests/`.

### S1029 (21)
Routines: fn_10294, sub_1056F, sub_105D0, sub_10608, sub_1061B, sub_1062A,
 sub_10670, sub_1069F, sub_106CE, sub_10714, sub_10747, sub_10794,
 sub_107E4, sub_1081F, sub_1084A, sub_10876, sub_108C4, sub_10930,
 sub_1097F, sub_10A3B, sub_10AAC
Evidence: inspect: dead cluster in the shipped binary -- `fn_10294` and its
 20 subs have zero external asm callers/table refs (the shipped M
 dispatch calls `fn_1217B`/`fn_123E9` directly; see the S120E
 entry). No B2 counterpart is recorded for this segment;
 gather/vista evidence belongs to `fn_10BF6` (S10BF table row), not
 to this segment.

### S10AE (1)
Routines: sub_10BE4
Evidence: sub_10BE4 resolution ported as combat_timer_transform (fn_0CE82
 order); timer equip/consume rewrite slot ids lit<->unlit in place
 (test_combat).

### S10E4 (2)
Routines: sub_113A3, sub_115F8
Evidence: impl: tile-object facing order (`sub_113A3`) and gather column
 offsets (`sub_115F8`) in `room.c`, matching the asm order/offsets;
 unit: `engine/port/tests/test_room.c`.

### S11B0 (2)
Routines: sub_11CA1, sub_11CBA
Evidence: sub_11CA1 logo-poll discard implemented in the intro bridge peek
 (non-ESC keys/clicks dropped per poll); `sub_11CBA` blit in
 `intro.c`.

### S11D0 (1)
Routines: fn_11D04
Evidence: fn_11D04 receipt body ported (combat_item_receipt): weight/DAMAGE/
 ABSORPTION/value lines with repair gates and the item-47 keyring
 listing; wired into shop take, enhanced examine, and the pack
 sell/enhance/repair press previews (fn_08763 arms) with SPACEBAR
 restage receipts (post-repair restage replicates fn_02262(0)
 stale-record staging: def(new id) price).

### S11FC (3)
Routines: sub_12097, sub_120AE, sub_120C5
Evidence: impl: neighbour probing and visited-bit handling in `room.c` (see
 `sub_120C5` table row); unit: `engine/port/tests/test_room.c`.

### S120E (6)
Routines: fn_120EC, fn_1217B, fn_1244A, fn_125C6, sub_124AA, sub_1255F
Evidence: impl: overhead-map modal and map name lookup in
 `mapview.c`/`tool_play.c` (`fn_1217B` cluster, `sub_125C7` refusal
 text). vs-B1: F1 and M/W steps in `tests/sshot/run.sh`; unit:
 `test_mapview.c` in `engine/port/tests/`.

### S1260 (1)
Routines: fn_126DE
Evidence: fn_12691/fn_126DE snapshot semantics ported as border retention
 (room.c gather clears only on the first gather; the 1px strips
 outside the 318x198 pic at (1,1) then persist across gathers like
 the WorkSeg snapshot).

### S12D7 (6)
Routines: fn_12EFF, fn_12F8F, fn_12FC6, fn_13645, sub_1374C, sub_137BD
Evidence: impl: formal-entry monster-buffer helpers in `combat.c`. vs-B1:
 engagement frames in `tests/port-combat/run.sh` (spider fight
 goldens).

### S13D7 (1)
Routines: fn_13D7A
Evidence: impl: `fn_13D7A` unbounded-copy semantics inlined at typed call
 sites in B2; inspect: shipped fixed-field strings are
 NUL-validated.

### S13D9 (2)
Routines: fn_13DC2, fn_13EBA
Evidence: fn_13DC2 has zero asm callers (dead); `fn_13EBA` rating thresholds
 in `create.c` (POOR/AVERAGE/GOOD/GREAT table taken from
 `SWREG.EXE`).

### S13EC (2)
Routines: sub_153FB, sub_158DD
Evidence: impl: slot scan (`sub_153FB`) and blocking poll split
 (`sub_158DD`) in `create.c`; inspect: the five DS hit tables are
 taken from `SWREG.EXE`. unit: `engine/port/tests/test_create.c`.

### S1591 (1)
Routines: fn_1591E
Evidence: impl: `fn_1591E` sector music as `yt2_room_sector_music` (from the
 `WORLD.DAT` 0x71048 table) at embark/relocate/camp handling; unit:
 `engine/port/tests/test_room.c`.

### S15A4 (1)
Routines: fn_15A42
Evidence: `fn_15A42` zero-pad format in the hourglass path (`combat.c`);
 inspect: its coordinate-overlay callers are a debug readout with
 no B2 counterpart (same family as the unreachable `fn_1859E`).

### S15A5 (2)
Routines: sub_15AD5, sub_15B2E
Evidence: fn_15A56 nested lock implemented for the ground-drop gate
 (combat_carried_locked, depth <= 3); the creation delete sweep's
 flag-1-only check (inspect: take-list flags scanned).

### S15DC (5)
Routines: sub_15DFD, sub_15EAE, sub_15EDD, sub_15F1F, sub_15F71
Evidence: inspect: PLATFORM logo player -- DOS alloc/materialize, PCX decode
 and VBE banking in the asm; impl: B2 `pcx.c` core + intro palette
 `>>2` cover shipped `LOGO.PCX`; historical boot-scene fixtures in
 `engine/port/tests/run.sh`.

### S1653 (3)
Routines: fn_16BB9, sub_16C88, sub_1711E
Evidence: impl: `fn_16BB9` close-all via `pack_flush_member`, `sub_16C88`
 effect icons at the asm positions/orders, `sub_1711E` store flush
 in range, all in `combat.c`/`create.c`. unit:
 `engine/port/tests/test_combat.c`, `test_create.c`.

### S171A (1)
Routines: sub_1720B
Evidence: impl: portrait/overlay paint gates in `room.c`; highlight pic0
 border checked against `PICTURES.VGA` group 7 data. unit:
 `engine/port/tests/test_room.c`.

### S1726 (4)
Routines: fn_17264, fn_17321, fn_173F8, fn_174D3
Evidence: inspect: `fn_17264`, `fn_17321`, `fn_173F8`, `fn_174D3`
 unreachable -- no asm callers/table refs (see their table rows).

### S179C (4)
Routines: sub_17BD5, sub_17C3C, sub_17C7F, sub_17C9D
Evidence: impl: consumption handling in `combat.c` (pool-first consumption,
 picker staging). vs-B1: steps in `tests/sshot/run.sh` and
 `tests/port-combat/run.sh`; unit:
 `engine/port/tests/test_combat.c`.

### S17F3 (5)
Routines: fn_17F30, fn_17F44, fn_17F4E, fn_17F5E, fn_17F76
Evidence: Flag banks: fn_17F30/fn_17F44 dead (zero callers); setters in
 `dialogue.c` (`dialogue_skill_set`, train/create/learn grants);
 `fn_17F76` encoding (inspect: B1 loops ids 1..125 over zero
 records 106-125; B2 caps 105, unreachable with shipped setters).

### S17FF (29)
Routines: fn_17FFC, fn_1801D, fn_1803B, fn_180AF, fn_180D0, fn_180F9,
 fn_18164, fn_18185, fn_181A6, fn_181C4, fn_181E2, fn_182F4,
 fn_18312, fn_1836E, fn_183A4, fn_183BD, fn_183E6, fn_18404,
 fn_18422, fn_18440, fn_1845E, fn_1847C, fn_1849A, fn_184B8,
 fn_184D6, fn_184F0, fn_1854A, fn_1856A, fn_18584
Evidence: PLATFORM file/EMS window helpers: impl: B2 file layer
 (`engine/port/src/file.c`, savefile); unit: `test_savefile.c`
 round-trip; inspect:
 bodies only set file-record window words (9097/9099/909B/
 909D/909F and record +4/+6/+0A/+0C fields in fn_1801D/fn_183A4/
 fn_1854A) with no game logic.

### S1859 (2)
Routines: fn_1859E, sub_186A2
Evidence: inspect: `fn_1859E`/`sub_186A2` are a callerless gated
 debug-overlay paint/format pair -- zero asm callers/table refs
 (see table rows). Sound-driver seam hooks (`fn_PlayMusic`,
 `fn_MusicService`, `fn_PlaySFX`/`fn_SeamPlaySFX` in
 `engine/asm/swreg/src/seam.asm`) are outside this 750-row index;
 impl: SBFMDRV sequencer in `engine/port/src/music.c`, unit:
 `engine/port/tests/test_music.c`, vs-B1: `tests/port-music/run.sh`
 compares B1 `yt2game` first-track tuples with B2's (DRO/asm captures
 are not paired B1 equivalence for B2). The effect-3 PC-speaker fallback pair (presenter AUDIO
 speaker records via `tool_play.c`: gate 1/divisor 662, then
 gate 0) follows the asm values at the `fn_SeamPlaySFX` site.

### S18C6 (1)
Routines: fn_18F17
Evidence: impl: `yt2_error_abort` in `boot.c`; inspect: the 19-entry message
 table and `exit(code)` semantics are taken from `SWREG.EXE` DS
 data for segment S18C6. Wired into tool picture/world/save load
 failures (codes 2/9/11, memory 1). unit:
 `engine/port/tests/test_boot.c`.

### S18FF (1)
Routines: fn_18FF4
Evidence: impl: `fn_18FF4` as a capped scan in B2; inspect: shipped strings
 are <= ~40 chars, so the cap is not reached on shipped data.

### S1922 (2)
Routines: fn_19593, sub_197F3
Evidence: fn_19593 daily transport reset implemented (clock wrap + camp
 rollover, stop-at-first-empty); sub_197F3 grid gate corrected to
 sub_1973D (party map mode 1, cell map mode != 2, descriptor type
 bytes); terrain table extended to 62 rows from the EXE dump (rows
 58-61 are pic 0).

### S19AC (3)
Routines: fn_19AC4, sub_19AF6, sub_19B18
Evidence: impl: password-target helpers in `combat.c` (`fn_19CD2`/`fn_19A3D`
 arms). unit: `engine/port/tests/test_combat.c` quest-bit assert.

### S19E1 (8)
Routines: fn_1A0A0, fn_1AA84, fn_1ACF8, sub_1A696, sub_1A7B1, sub_1AAD6,
 sub_1AC1B, sub_1AC27
Evidence: impl: picture/text blit helpers in
 `dialogue.c`/`combat.c`/`room.c` (inspect: `sub_1AAD6` glyph-tail
 copy in the `fn_19E12` path); `fn_1AA84`/`fn_1ACF8` unreachable
 (see table rows) and excluded from the live-path statement.
 Exercised by the F1-F6, item, lore and M-modal renders in
 `engine/port/tests/run.sh` and `tests/sshot/run.sh`.

### S1AD0 (1)
Routines: fn_1AD00
Evidence: impl: `fn_1AD00` comma-strip via the hourglass substrings
 (`combat_hourglass`, bounded `%02u`/`%04u` fields); inspect:
 debug-overlay callers unreachable.

### S1AEA (3)
Routines: sub_1AF1C, sub_1B2CC, sub_1B36A
Evidence: sub_1AF1C cap implemented in the stat-leg apply (9999 for HP/MP
 offsets, zero-field skip); sub_1B2CC temple exchange implemented
 (Brown Potion); sub_1B36A portrait repaint present at all call
 sites.

### S1B3D (2)
Routines: sub_1B552, sub_1B5C3
Evidence: impl: patience-secrete handling in `combat.c` (quest gate, texts
 matched to asm); consumption follows `fn_179C4` (non-stackable
 clear + carried-weight subtraction). unit:
 `engine/port/tests/test_combat.c`.

### S1BBF (8)
Routines: sub_1BCB7, sub_1BCD3, sub_1BCEF, sub_1BD0B, sub_1BD27, sub_1BE00,
 sub_1BE71, sub_1BEE2
Evidence: impl: lore helpers in `combat.c` with seek tables in
 `lore_tables.c` (see table rows for the `fn_1BBF0` subs); inspect:
 families 2/3 unreachable -- sole caller `fn_19B42`, and no usable
 item record carries the 0x1000/0x0800 word2 bits (record scan).
 unit: `engine/port/tests/test_combat.c`. No tracked vs-B1 gate for
 lore is named here.

### S1C0D (2)
Routines: fn_1C192, fn_1C230
Evidence: inspect: `fn_1C192`/`fn_1C230` unreachable -- zero asm
 callers/table refs (see table rows).

### S1C35 (1)
Routines: sub_1C5F6
Evidence: impl: `sub_1C5F6` roster grid in `create.c`; inspect: B2
 all-opaque paint differs from the asm only for portrait pic >= 37
 or class >= 10, which do not occur in shipped save data.

### S1C73 (7)
Routines: fn_1D7AA, sub_1D7AB, sub_1D7CF, sub_1DA38, sub_1DA62, sub_1DAAA,
 sub_1DAD2
Evidence: impl: cast-picker helpers in `combat.c`. vs-B1: cast actions
 inside `tests/port-combat/run.sh` golden replay (16 actions).

### S1DBB (2)
Routines: fn_1DBB2, fn_1DC08
Evidence: fn_1DBB2 PLATFORM (DOS environment scan; impl:
 `yt2_boot_sound_decide` in `boot.c` applies SBFMDRV's
 {220,240,260,280} validation and base+8 stream port when
 SOUND=/BLASTER= are present; native B2 runs without DOS env vars);
 fn_1DC08 dead (zero callers).

### S1DC9 (4)
Routines: fn_1DE6B, sub_1DDE1, sub_1DE24, sub_1DE43
Evidence: fn_1DE6B dead (zero callers); sub_1DDE1 LEARN grey-out implemented
 (known/status/level marks with the +0x16 req_level field, cleared
 on close); `sub_1DE43` target pick in `combat.c`; item casts
 deduct=0 with no last-spell/caster leak (unit: `test_combat.c`).
