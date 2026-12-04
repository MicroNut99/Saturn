# 12 - our own SH-2 code generator (4 Dec 2026)

The owner: "replace the C-through-gcc step with your own SH-2 code generator". Done: `tools/v33/shgen.py` writes every
V33 subroutine the traces found (530 of 530) straight as SH-2 assembly. gcc now builds only the runtime around it and
23 rare instructions (stubs in C). Every build below is checked the same way: all 12 windows equal to the PC build
(itself equal to MAME) at every interrupt and in memory (`chk.sh`: the registers and flags at each interrupt, the
whole 1 MB but the stack below SP at the end).

## 1. How the code is made

- **Registers in SH-2 registers.** AW CW DW BW SP BP IX = r8-r14, IY = r7. r5 = page E's base (SS), r6 = DS0's
  base, GBR = the state struct (flags, segments, IP). r0-r4 are scratch. A 16-bit value may sit in a register with
  junk above it after an add; it is cleaned (`extu.w`) only where something needs the whole register.
- **Flags only where read.** xlat.py's liveness says which flags are live after each instruction. Only those go to
  the struct (MAME's lazy values). A compare or test followed by the block's Jcc is one SH-2 compare and branch.
- **Calls.** A V33 CALL is an SH-2 call to the subroutine's code. It returns with T = 1 if the program is unwinding,
  and r0 = the popped IP. The caller checks the IP (and PS, only if the callee can change it) and goes on. Anything
  else (a return elsewhere) goes to the same nested dispatcher the C build had.
- **Layout.** Each function's rare paths (odd addresses, interrupts, the checker's stop, segment loads into page E)
  go out of line. They sit after a jump where the code allows, else in an island jumped over (`SHGEN_ISLAND`, 230
  bytes). Without islands the assembler turns each branch to them into a taken branch over a jump. Literal pools go
  in the same places.
- **Indirect calls** look the target up in a hash table (`_gen_ftab`).
- **Interrupts and resumes** work as in the C build: interrupt points at function starts and loop heads. Each block
  also has an entry (`R_<block>`) to resume at, from the dispatcher.

`tools/v33/shgen_build.sh <roms> <trace> <out>` builds it for the checker (`xcheck SHF=<out>`).
`tools/bench/build.sh <jo> <out folder>` builds it into the timing disc. `SH_CFLAGS=-DV33_EPAGE` / `EXTRA=-DV33_EPAGE`
puts page E in RAM-H (section 4).

## 2. Steps

| | window 29,552, SH-2 instructions (sim, count included) | console model, busiest frame |
|---|---|---|
| gcc (docs/11, disc K) | 1,359,170 | 1,048,448 |
| first full shgen build (all functions, hash-table calls) | 1,267,703 | 700,544 |
| + words in place, sign-extended compares | 1,182,634 | 697,344 |
| + byte registers in place, byte reads without restoring the address | 1,163,485 | |
| + cold code in islands | 1,174,801 | 677,632 |
| + flags dead on ways out to code never seen, as at an indirect jump's seen targets | 1,134,047 | 663,808 |
| + page E in RAM-H (V33_EPAGE) | 1,145,329 | **590,720** |

(The islands add instructions but save cycles: an island is jumped over once, while each lengthened branch was taken
every time.)

All 12 windows in the console model, the last build (V33's other memory in the low work RAM):

| window | 29,552 | 37,400 | 61,680 | 49,592 | 6,029 | 43,135 | 53,648 | 24,315 | 33,362 | 16,264 | 3,704 | 15,957 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| busiest frame | 590,720 | 691,456 | 651,136 | 597,760 | 468,608 | 430,080 | 256,000 | 236,288 | 262,144 | 235,904 | 171,520 | 181,632 |

These still include the checker's count (about a fifth of the instructions and ~100 KB of the code). The game build
has none.

## 3. Flags: what the liveness now assumes (`xlat.py`)

- **`--exit-dead`** (shgen_build.sh passes it). Two cases count as flag-dead:
  - a way out to code the traces never ran;
  - an indirect jump: its flags are live only as at the targets the traces saw.
  The Saturn build has no interpreter for unseen code, so such a path cannot run correctly anyway. The interrupt
  points are still chosen with the full rule, so they stay where the checker's build has them.
- **A subroutine entered only by returns** (a pushed address, then a jump: 3000:06E6, 3000:06C1) returns where the
  traces saw it go. Before, its return counted as "anywhere", which made every flag live in every function that
  returns into it (`--ret-unseen` restores that).

## 4. Page E in RAM-H (`V33_EPAGE`)

Measured with the PC build over the 12 windows:
- 87,514 accesses go through a segment register other than SS;
- 30 of them land in page E, all through segment 0xE000;
- no other segment value reaches page E. D400, D800 and DC00 come closest, at most 0x3B7E past their start.

So page E (the stack and the work RAM, 64 KB) gets an array of its own in RAM-H (`v33_e`). The rest of the 1 MB stays
in the low work RAM. SS, and any segment loaded with exactly 0xE000, point at the array. Every other segment points
into the 1 MB block. A segment whose window only overlaps page E (0xD001-0xEFFF) is assumed not to reach it. The
windows above, built this way, are equal to the PC build, which shows the assumption holds there.

The model's split of the busiest frame before this (sg18, 663,808):
- ~376 k the instructions;
- ~165 k code misses in RAM-H;
- ~123 k the V33's data in the low work RAM.

Page E in RAM-H takes off 73 k of the last.

## 5. Next

1. The game build: no count, an interrupt flag set by the Saturn's own interrupts (the interrupt check then costs 3
   instructions), and the frame's cost measured that way.
2. Step 3, the picture, on the slave SH-2.
